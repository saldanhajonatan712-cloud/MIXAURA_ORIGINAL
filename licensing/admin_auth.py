"""Admin credential verification: PBKDF2 hash only; never store the raw password."""
import base64
import hashlib
import hmac
import os


def hash_password(password: str, *, iterations: int = 600_000) -> str:
    if len(password) < 14:
        raise ValueError("Admin password must contain at least 14 characters")
    salt = os.urandom(16)
    digest = hashlib.pbkdf2_hmac("sha256", password.encode(), salt, iterations)
    return "pbkdf2_sha256${}${}${}".format(iterations,
        base64.urlsafe_b64encode(salt).decode(), base64.urlsafe_b64encode(digest).decode())


def verify_password(password: str, encoded: str | None = None) -> bool:
    encoded = encoded or os.environ.get("MIXAURA_ADMIN_PASSWORD_HASH", "")
    try:
        scheme, iterations, salt_text, digest_text = encoded.split("$")
        if scheme != "pbkdf2_sha256":
            return False
        salt = base64.urlsafe_b64decode(salt_text)
        expected = base64.urlsafe_b64decode(digest_text)
        actual = hashlib.pbkdf2_hmac("sha256", password.encode(), salt, int(iterations))
        return hmac.compare_digest(actual, expected)
    except (ValueError, TypeError):
        return False
