#!/usr/bin/env python3
"""Offline detached-signature tooling for AMIR BOOT HUB catalogs.

The private key must remain on an offline release-signing workstation. This
script never generates, stores, uploads, or embeds private keys in firmware.
The signature format is the ASN.1/DER SHA-256 signature consumed by
MbedTlsCatalogSignatureVerifier.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import tempfile
from pathlib import Path


class SigningError(RuntimeError):
    pass


def _run(args: list[str]) -> None:
    try:
        completed = subprocess.run(
            args, check=False, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            text=True,
        )
    except FileNotFoundError as exc:
        raise SigningError("OpenSSL executable was not found.") from exc
    if completed.returncode != 0:
        message = completed.stderr.strip() or "OpenSSL command failed."
        raise SigningError(message)


def _require_rsa_key(path: Path, *, private: bool) -> None:
    command = ["openssl", "rsa"]
    if not private:
        command.append("-pubin")
    command.extend(["-in", str(path), "-text", "-noout"])
    try:
        completed = subprocess.run(
            command, check=False, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            text=True,
        )
    except FileNotFoundError as exc:
        raise SigningError("OpenSSL executable was not found.") from exc
    if completed.returncode != 0:
        raise SigningError("Signing key must be a readable RSA key.")
    match = re.search(r"(?:Private-Key|Public-Key): \((\d+) bit", completed.stdout)
    if match is None or int(match.group(1)) < 3072:
        raise SigningError("Firmware catalog trust requires an RSA key of at least 3072 bits.")


def generate_keypair(private_key: Path, public_key: Path, bits: int = 3072) -> None:
    if bits < 3072 or bits > 8192 or bits % 256:
        raise SigningError("RSA key size must be 3072..8192 bits in 256-bit steps.")
    if private_key.resolve() == public_key.resolve():
        raise SigningError("Private and public key paths must be different.")
    if private_key.exists() or public_key.exists():
        raise SigningError("Refusing to overwrite an existing signing key.")
    private_key.parent.mkdir(parents=True, exist_ok=True)
    public_key.parent.mkdir(parents=True, exist_ok=True)
    private_fd, private_temp_name = tempfile.mkstemp(
        prefix=".amir-catalog-private-", dir=private_key.parent
    )
    public_fd, public_temp_name = tempfile.mkstemp(
        prefix=".amir-catalog-public-", dir=public_key.parent
    )
    os.close(private_fd)
    os.close(public_fd)
    private_temp = Path(private_temp_name)
    public_temp = Path(public_temp_name)
    private_published = False
    try:
        _run(["openssl", "genpkey", "-algorithm", "RSA", "-pkeyopt",
              f"rsa_keygen_bits:{bits}", "-aes-256-cbc", "-out", str(private_temp)])
        if os.name != "nt":
            os.chmod(private_temp, 0o600)
        _run(["openssl", "pkey", "-in", str(private_temp), "-pubout",
              "-out", str(public_temp)])
        # Publish each key without replacing an existing path. If publication
        # of the public half fails, roll back only the private path created here.
        os.link(private_temp, private_key)
        private_published = True
        os.link(public_temp, public_key)
    except OSError as exc:
        if private_published:
            try:
                private_key.unlink()
            except FileNotFoundError:
                pass
        raise SigningError(f"Unable to publish signing key pair safely: {exc}") from exc
    except SigningError:
        if private_published:
            try:
                private_key.unlink()
            except FileNotFoundError:
                pass
        raise
    finally:
        for temporary_path in (private_temp, public_temp):
            try:
                temporary_path.unlink()
            except FileNotFoundError:
                pass


def _require_positive_sequence(catalog: Path) -> None:
    def unique_object(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError("duplicate JSON key")
            result[key] = value
        return result

    try:
        document = json.loads(
            catalog.read_text(encoding="utf-8"), object_pairs_hook=unique_object
        )
    except (OSError, UnicodeDecodeError, json.JSONDecodeError, ValueError) as exc:
        raise SigningError("Catalog must be readable UTF-8 JSON.") from exc
    sequence = document.get("catalog_sequence") if isinstance(document, dict) else None
    if (
        not isinstance(document, dict)
        or type(document.get("schema_version")) is not int
        or document["schema_version"] != 2
        or not isinstance(sequence, str)
        or not sequence.isascii()
        or not sequence.isdigit()
        or sequence == "0"
        or sequence.startswith("0")
        or len(sequence) > 20
        or int(sequence) > (1 << 64) - 1
    ):
        raise SigningError("Only schema-v2 catalogs with a positive uint64 catalog_sequence can be signed.")


def sign_catalog(private_key: Path, catalog: Path, signature: Path) -> None:
    if not private_key.is_file() or not catalog.is_file():
        raise SigningError("Private key and catalog must be existing files.")
    if signature.exists():
        raise SigningError("Refusing to overwrite an existing signature.")
    _require_positive_sequence(catalog)
    _require_rsa_key(private_key, private=True)
    signature.parent.mkdir(parents=True, exist_ok=True)
    _run(["openssl", "dgst", "-sha256", "-sign", str(private_key),
          "-out", str(signature), str(catalog)])


def verify_catalog(public_key: Path, catalog: Path, signature: Path) -> None:
    if not all(path.is_file() for path in (public_key, catalog, signature)):
        raise SigningError("Public key, catalog, and signature must exist.")
    _require_positive_sequence(catalog)
    _require_rsa_key(public_key, private=False)
    _run(["openssl", "dgst", "-sha256", "-verify", str(public_key),
          "-signature", str(signature), str(catalog)])


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    key = commands.add_parser("keygen")
    key.add_argument("--private-key", type=Path, required=True)
    key.add_argument("--public-key", type=Path, required=True)
    key.add_argument("--bits", type=int, default=3072)
    sign = commands.add_parser("sign")
    sign.add_argument("--private-key", type=Path, required=True)
    sign.add_argument("--catalog", type=Path, required=True)
    sign.add_argument("--signature", type=Path, required=True)
    verify = commands.add_parser("verify")
    verify.add_argument("--public-key", type=Path, required=True)
    verify.add_argument("--catalog", type=Path, required=True)
    verify.add_argument("--signature", type=Path, required=True)
    args = parser.parse_args()
    try:
        if args.command == "keygen":
            generate_keypair(args.private_key, args.public_key, args.bits)
        elif args.command == "sign":
            sign_catalog(args.private_key, args.catalog, args.signature)
        else:
            verify_catalog(args.public_key, args.catalog, args.signature)
    except SigningError as exc:
        parser.exit(2, f"error: {exc}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
