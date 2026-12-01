import os
import tempfile
import unittest
from pathlib import Path

from cryptography.hazmat.primitives import serialization
from licensing import license_core
from licensing.admin_auth import hash_password, verify_password
from licensing.integrations import verify_payment_webhook
from licensing.revocations import RevocationStore


class LicensingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.private, cls.public = license_core.generate_key_pair()

    def issue(self, *, exp=2000, machine=None):
        old = os.environ.get("MIXAURA_RSA_PRIVATE_KEY_PEM")
        os.environ["MIXAURA_RSA_PRIVATE_KEY_PEM"] = self.private.decode()
        try:
            return license_core.issue_license(expires_at=exp, machine_id=machine, now=1000)
        finally:
            if old is None:
                os.environ.pop("MIXAURA_RSA_PRIVATE_KEY_PEM", None)
            else:
                os.environ["MIXAURA_RSA_PRIVATE_KEY_PEM"] = old

    def test_valid_signature_and_claims(self):
        result = license_core.validate_license(self.issue(), self.public, now=1001)
        self.assertTrue(result.valid, result.reason)
        self.assertEqual(result.claims["product"], license_core.PRODUCT)

    def test_modified_token_rejected(self):
        token = self.issue()
        payload, sig = token.split(".")
        altered = license_core._b64(b'{"v":1}') + "." + sig
        self.assertFalse(license_core.validate_license(altered, self.public, now=1001).valid)

    def test_malformed_tokens_rejected(self):
        for token in ("", "a", "a.b.c", "!!.!!!!", "a. b", "a." + "A" * 17000):
            with self.subTest(token=token[:20]):
                self.assertFalse(license_core.validate_license(token, self.public, now=1001).valid)

    def test_expired_license_rejected(self):
        self.assertEqual(license_core.validate_license(self.issue(exp=1000), self.public, now=1000).reason, "expired")

    def test_invalid_expiry_rejected_at_issue(self):
        with self.assertRaises(ValueError):
            self.issue(exp=999)
        with self.assertRaises(ValueError):
            self.issue(exp=True)

    def test_invalid_clock_rejected(self):
        for now in (True, -1, "1000"):
            with self.subTest(now=now):
                self.assertEqual(license_core.validate_license(self.issue(), self.public, now=now).reason,
                                 "invalid_clock")

    def test_machine_binding(self):
        self.assertEqual(license_core.validate_license(self.issue(machine="device-a"), self.public,
            now=1001, machine_id="device-b").reason, "machine_mismatch")

    def test_revocation(self):
        token = self.issue()
        valid = license_core.validate_license(token, self.public, now=1001)
        self.assertTrue(valid.valid)
        self.assertEqual(license_core.validate_license(token, self.public, now=1001,
            revoked_ids={valid.claims["license_id"]}).reason, "revoked")

    def test_wrong_public_key_rejected(self):
        _, other_public = license_core.generate_key_pair()
        self.assertEqual(license_core.validate_license(self.issue(), other_public, now=1001).reason,
                         "invalid_signature")

    def test_password_hash_and_verification(self):
        encoded = hash_password("a-long-test-password-not-a-secret")
        self.assertTrue(verify_password("a-long-test-password-not-a-secret", encoded))
        self.assertFalse(verify_password("wrong-password", encoded))
        self.assertNotIn("a-long-test-password", encoded)

    def test_revocation_store(self):
        with tempfile.TemporaryDirectory() as temp:
            store = RevocationStore(str(Path(temp) / "licenses.sqlite"))
            self.assertFalse(store.is_revoked("id-1"))
            store.revoke("id-1", 123, "chargeback")
            self.assertTrue(store.is_revoked("id-1"))

    def test_webhook_hmac(self):
        os.environ["MIXAURA_PAYMENT_WEBHOOK_SECRET"] = "test-only"
        try:
            import hmac, hashlib
            body = b'{"event":"paid"}'
            signature = hmac.new(b"test-only", body, hashlib.sha256).hexdigest()
            self.assertTrue(verify_payment_webhook(body, signature))
            self.assertFalse(verify_payment_webhook(body, "0" * 64))
        finally:
            os.environ.pop("MIXAURA_PAYMENT_WEBHOOK_SECRET", None)


if __name__ == "__main__":
    unittest.main()
