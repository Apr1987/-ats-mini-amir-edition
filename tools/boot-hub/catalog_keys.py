from __future__ import annotations

import argparse
import getpass
import hashlib
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

KEY_BITS = 3072
PRIVATE_NAME = "catalog-private.pem"
PUBLIC_NAME = "catalog-public.pem"
FINGERPRINT_NAME = "catalog-public.sha256"


class KeyToolError(RuntimeError):
    pass


def _openssl() -> str:
    executable = os.environ.get("OPENSSL", "openssl")
    try:
        result = subprocess.run([executable, "version"], check=False, capture_output=True, text=True)
    except OSError as exc:
        raise KeyToolError("OpenSSL was not found. Install OpenSSL 3.x and add it to PATH.") from exc
    if result.returncode != 0:
        raise KeyToolError("OpenSSL could not be started.")
    return executable


def _run(openssl: str, arguments: list[str], passphrase: str | None = None) -> bytes:
    input_bytes = None if passphrase is None else (passphrase + "\n").encode("utf-8")
    result = subprocess.run([openssl, *arguments], input=input_bytes, check=False, capture_output=True)
    if result.returncode != 0:
        detail = result.stderr.decode("utf-8", errors="replace").strip()
        raise KeyToolError(detail or "OpenSSL operation failed.")
    return result.stdout


def _require_passphrase(passphrase: str) -> None:
    if len(passphrase) < 12:
        raise KeyToolError("Use a private-key passphrase with at least 12 characters.")


def _public_key_bits(openssl: str, public_key: Path) -> int:
    text = _run(openssl, ["pkey", "-pubin", "-in", str(public_key), "-text", "-noout"])
    match = re.search(rb"Public-Key:\s*\((\d+)\s+bit\)", text)
    if match is None:
        raise KeyToolError("The public key is not a supported PEM RSA public key.")
    bits = int(match.group(1))
    if bits < KEY_BITS:
        raise KeyToolError(f"RSA key is too short ({bits} bits); BOOT HUB requires at least {KEY_BITS} bits.")
    return bits


def _fingerprint(openssl: str, public_key: Path) -> str:
    der = _run(openssl, ["pkey", "-pubin", "-in", str(public_key), "-outform", "DER"])
    return hashlib.sha256(der).hexdigest()


def generate_keypair(output_dir: Path, passphrase: str) -> tuple[Path, Path, str]:
    _require_passphrase(passphrase)
    openssl = _openssl()
    output_dir = output_dir.expanduser().resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    private_key = output_dir / PRIVATE_NAME
    public_key = output_dir / PUBLIC_NAME
    fingerprint_file = output_dir / FINGERPRINT_NAME
    if any(path.exists() for path in (private_key, public_key, fingerprint_file)):
        raise KeyToolError("A catalog key file already exists. Refusing to overwrite any key material.")

    with tempfile.TemporaryDirectory(prefix=".amir-catalog-key-", dir=output_dir) as temporary:
        temporary_dir = Path(temporary)
        staged_private = temporary_dir / PRIVATE_NAME
        staged_public = temporary_dir / PUBLIC_NAME
        _run(openssl, [
            "genpkey", "-algorithm", "RSA", "-pkeyopt", f"rsa_keygen_bits:{KEY_BITS}",
            "-aes-256-cbc", "-passout", "stdin", "-out", str(staged_private),
        ], passphrase)
        _run(openssl, [
            "pkey", "-in", str(staged_private), "-passin", "stdin",
            "-pubout", "-out", str(staged_public),
        ], passphrase)
        _public_key_bits(openssl, staged_public)
        fingerprint = _fingerprint(openssl, staged_public)
        os.chmod(staged_private, 0o600)
        os.replace(staged_public, public_key)
        try:
            os.replace(staged_private, private_key)
            fingerprint_file.write_text(f"{fingerprint}  {PUBLIC_NAME}\n", encoding="ascii")
        except Exception:
            public_key.unlink(missing_ok=True)
            private_key.unlink(missing_ok=True)
            fingerprint_file.unlink(missing_ok=True)
            raise
    return private_key, public_key, fingerprint


def sign_catalog(private_key: Path, catalog: Path, signature: Path, passphrase: str) -> Path:
    _require_passphrase(passphrase)
    openssl = _openssl()
    private_key = private_key.expanduser().resolve()
    catalog = catalog.expanduser().resolve()
    signature = signature.expanduser().resolve()
    if not private_key.is_file() or not catalog.is_file():
        raise KeyToolError("The private key and catalog document must both exist.")
    if signature.exists():
        raise KeyToolError("The signature output already exists. Refusing to overwrite it.")
    if catalog.stat().st_size == 0:
        raise KeyToolError("The catalog document is empty.")

    with tempfile.TemporaryDirectory(prefix=".amir-catalog-sign-") as temporary:
        public_key = Path(temporary) / PUBLIC_NAME
        _run(openssl, [
            "pkey", "-in", str(private_key), "-passin", "stdin",
            "-pubout", "-out", str(public_key),
        ], passphrase)
        _public_key_bits(openssl, public_key)
        signature.parent.mkdir(parents=True, exist_ok=True)
        staged_signature = Path(temporary) / "catalog.json.sig"
        _run(openssl, [
            "dgst", "-sha256", "-sign", str(private_key), "-passin", "stdin",
            "-out", str(staged_signature), str(catalog),
        ], passphrase)
        if staged_signature.stat().st_size != KEY_BITS // 8:
            raise KeyToolError("OpenSSL produced a signature with an unexpected RSA size.")
        with signature.open("xb") as destination, staged_signature.open("rb") as source:
            destination.write(source.read())
    return signature


def verify_catalog(public_key: Path, catalog: Path, signature: Path) -> bool:
    openssl = _openssl()
    public_key = public_key.expanduser().resolve()
    catalog = catalog.expanduser().resolve()
    signature = signature.expanduser().resolve()
    if not all(path.is_file() for path in (public_key, catalog, signature)):
        raise KeyToolError("The public key, catalog document and signature must all exist.")
    _public_key_bits(openssl, public_key)
    result = subprocess.run([
        openssl, "dgst", "-sha256", "-verify", str(public_key),
        "-signature", str(signature), str(catalog),
    ], check=False, capture_output=True, text=True)
    return result.returncode == 0 and "Verified OK" in result.stdout


def _prompt_passphrase(confirm: bool = False) -> str:
    first = getpass.getpass("Private-key passphrase: ")
    if confirm and getpass.getpass("Repeat passphrase: ") != first:
        raise KeyToolError("The passphrases do not match.")
    return first


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Create and use the AMIR BOOT HUB RSA-3072 catalog signing key.")
    subparsers = parser.add_subparsers(dest="command", required=True)
    generate = subparsers.add_parser("generate", help="Generate a new encrypted RSA-3072 key pair.")
    generate.add_argument("--output-dir", type=Path, required=True)
    sign = subparsers.add_parser("sign", help="Sign the exact catalog bytes with SHA-256/RSA.")
    sign.add_argument("--private-key", type=Path, required=True)
    sign.add_argument("--catalog", type=Path, required=True)
    sign.add_argument("--signature", type=Path, required=True)
    verify = subparsers.add_parser("verify", help="Verify a catalog signature.")
    verify.add_argument("--public-key", type=Path, required=True)
    verify.add_argument("--catalog", type=Path, required=True)
    verify.add_argument("--signature", type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        if args.command == "generate":
            private_key, public_key, fingerprint = generate_keypair(args.output_dir, _prompt_passphrase(confirm=True))
            print(f"Private key: {private_key}")
            print(f"Public key:  {public_key}")
            print(f"SHA-256 fingerprint: {fingerprint}")
            print("Keep the private key offline. Only the public key may enter firmware.")
        elif args.command == "sign":
            output = sign_catalog(args.private_key, args.catalog, args.signature, _prompt_passphrase())
            print(f"Signature written: {output}")
        else:
            if verify_catalog(args.public_key, args.catalog, args.signature):
                print("Signature verified.")
                return 0
            print("Signature verification failed.", file=sys.stderr)
            return 2
    except (KeyToolError, OSError, subprocess.SubprocessError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
