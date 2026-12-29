import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from sign_catalog import SigningError, generate_keypair, sign_catalog, verify_catalog


class SigningToolTests(unittest.TestCase):
    def test_key_generation_refuses_weak_rsa_key(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            with self.assertRaisesRegex(SigningError, "3072"):
                generate_keypair(root / "private.pem", root / "public.pem", 2048)

    def test_key_generation_refuses_overwrite(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            private, public = root / "private.pem", root / "public.pem"
            private.write_text("existing")
            with self.assertRaisesRegex(SigningError, "overwrite"):
                generate_keypair(private, public)
            with self.assertRaisesRegex(SigningError, "different"):
                generate_keypair(root / "same.pem", root / "same.pem")

    def test_signing_requires_existing_inputs(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            with self.assertRaisesRegex(SigningError, "existing files"):
                sign_catalog(root / "missing.pem", root / "catalog.json",
                             root / "catalog.sig")

    def test_signing_refuses_signature_overwrite(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            private, catalog, signature = root / "key.pem", root / "catalog.json", root / "catalog.sig"
            private.write_text("private")
            catalog.write_text("{}")
            signature.write_text("old")
            with self.assertRaisesRegex(SigningError, "overwrite"):
                sign_catalog(private, catalog, signature)

    def test_signing_rejects_duplicate_catalog_keys(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            private, catalog, signature = root / "key.pem", root / "catalog.json", root / "catalog.sig"
            private.write_text("private")
            catalog.write_text('{"schema_version":2,"schema_version":2,"catalog_sequence":"1"}')
            with self.assertRaisesRegex(SigningError, "UTF-8 JSON"):
                sign_catalog(private, catalog, signature)

    def test_signing_rejects_missing_or_zero_catalog_sequence(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            private, catalog, signature = root / "key.pem", root / "catalog.json", root / "catalog.sig"
            private.write_text("private")
            catalog.write_text('{"schema_version":1}')
            with self.assertRaisesRegex(SigningError, "schema-v2"):
                sign_catalog(private, catalog, signature)
            catalog.write_text('{"schema_version":2,"catalog_sequence":"0"}')
            with self.assertRaisesRegex(SigningError, "positive uint64"):
                sign_catalog(private, catalog, signature)

    @patch("sign_catalog.subprocess.run")
    def test_sign_rejects_rsa_keys_below_firmware_minimum(self, run):
        run.return_value.returncode = 0
        run.return_value.stdout = "Private-Key: (2048 bit, 2 primes)"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            private, catalog, signature = root / "key.pem", root / "catalog.json", root / "catalog.sig"
            private.write_text("private")
            catalog.write_text('{"schema_version":2,"catalog_sequence":"1"}')
            with self.assertRaisesRegex(SigningError, "at least 3072"):
                sign_catalog(private, catalog, signature)

    @patch("sign_catalog.subprocess.run")
    def test_verify_rejects_rsa_keys_below_firmware_minimum(self, run):
        run.return_value.returncode = 0
        run.return_value.stdout = "Public-Key: (2048 bit)"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            public, catalog, signature = root / "key.pem", root / "catalog.json", root / "catalog.sig"
            public.write_text("public")
            catalog.write_text('{"schema_version":2,"catalog_sequence":"1"}')
            signature.write_bytes(b"signature")
            with self.assertRaisesRegex(SigningError, "at least 3072"):
                verify_catalog(public, catalog, signature)

    @patch("sign_catalog.subprocess.run")
    def test_sign_uses_sha256_detached_signature(self, run):
        run.return_value.returncode = 0
        run.return_value.stdout = "Private-Key: (3072 bit, 2 primes)"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            private, catalog, signature = root / "key.pem", root / "catalog.json", root / "catalog.sig"
            private.write_text("private")
            catalog.write_text('{"schema_version":2,"catalog_sequence":"1"}')
            sign_catalog(private, catalog, signature)
            args = run.call_args_list[-1].args[0]
            self.assertEqual(args[:3], ["openssl", "dgst", "-sha256"])
            self.assertIn("-sign", args)
            self.assertIn("-out", args)


if __name__ == "__main__":
    unittest.main()
