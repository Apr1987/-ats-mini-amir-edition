import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from catalog_keys import KEY_BITS, KeyToolError, generate_keypair, sign_catalog, verify_catalog


@unittest.skipUnless(shutil.which(os.environ.get("OPENSSL", "openssl")), "OpenSSL is required")
class CatalogKeyToolTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory(prefix="amir-catalog-keys-")
        cls.root = Path(cls.temporary.name)
        cls.key_dir = cls.root / "keys"
        cls.passphrase = "correct horse battery staple 2026"
        cls.private_key, cls.public_key, cls.fingerprint = generate_keypair(cls.key_dir, cls.passphrase)

    @classmethod
    def tearDownClass(cls):
        cls.temporary.cleanup()

    def test_generated_key_is_encrypted_rsa_3072_and_has_fingerprint(self):
        details = subprocess.run(
            [os.environ.get("OPENSSL", "openssl"), "pkey", "-pubin", "-in",
             str(self.public_key), "-text", "-noout"],
            check=True, capture_output=True, text=True,
        ).stdout
        self.assertIn(f"Public-Key: ({KEY_BITS} bit)", details)
        self.assertTrue(self.private_key.read_bytes().startswith(b"-----BEGIN ENCRYPTED PRIVATE KEY-----"))
        self.assertEqual(len(self.fingerprint), 64)
        self.assertTrue((self.key_dir / "catalog-public.sha256").is_file())

    def test_generation_refuses_to_overwrite_existing_keys(self):
        with self.assertRaisesRegex(KeyToolError, "Refusing to overwrite"):
            generate_keypair(self.key_dir, self.passphrase)

    def test_sign_and_verify_exact_catalog_bytes(self):
        catalog = self.root / "catalog.json"
        signature = self.root / "catalog.json.sig"
        catalog.write_bytes(b'{"schema":2,"sequence":"1","projects":[]}\n')
        sign_catalog(self.private_key, catalog, signature, self.passphrase)
        self.assertEqual(signature.stat().st_size, KEY_BITS // 8)
        self.assertTrue(verify_catalog(self.public_key, catalog, signature))

    def test_signature_fails_after_catalog_byte_changes(self):
        catalog = self.root / "tampered.json"
        signature = self.root / "tampered.json.sig"
        catalog.write_bytes(b'{"schema":2,"sequence":"2","projects":[]}\n')
        sign_catalog(self.private_key, catalog, signature, self.passphrase)
        catalog.write_bytes(catalog.read_bytes() + b" ")
        self.assertFalse(verify_catalog(self.public_key, catalog, signature))

    def test_wrong_passphrase_does_not_create_signature(self):
        catalog = self.root / "wrong-pass.json"
        signature = self.root / "wrong-pass.json.sig"
        catalog.write_bytes(b'{"schema":2}\n')
        with self.assertRaises(KeyToolError):
            sign_catalog(self.private_key, catalog, signature, "wrong passphrase value")
        self.assertFalse(signature.exists())


if __name__ == "__main__":
    unittest.main()
