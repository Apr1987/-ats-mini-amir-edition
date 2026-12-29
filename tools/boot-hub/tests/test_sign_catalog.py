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

    @patch("sign_catalog.subprocess.run")
    def test_sign_uses_sha256_detached_signature(self, run):
        run.return_value.returncode = 0
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            private, catalog, signature = root / "key.pem", root / "catalog.json", root / "catalog.sig"
            private.write_text("private")
            catalog.write_text("{}")
            sign_catalog(private, catalog, signature)
            args = run.call_args.args[0]
            self.assertEqual(args[:3], ["openssl", "dgst", "-sha256"])
            self.assertIn("-sign", args)
            self.assertIn("-out", args)


if __name__ == "__main__":
    unittest.main()
