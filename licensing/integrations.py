"""Payment and email adapter boundaries. No provider is configured by default."""
import hashlib
import hmac
import os


def verify_payment_webhook(raw_body: bytes, signature_header: str, *, timestamp: str | None = None) -> bool:
    """Verify a generic HMAC-SHA256 webhook; configure provider-specific canonicalization."""
    secret = os.environ.get("MIXAURA_PAYMENT_WEBHOOK_SECRET")
    if not secret or not signature_header:
        return False
    message = (timestamp.encode() + b"." if timestamp else b"") + raw_body
    expected = hmac.new(secret.encode(), message, hashlib.sha256).hexdigest()
    supplied = signature_header.removeprefix("sha256=")
    return hmac.compare_digest(expected, supplied)


def send_license_email(to_address: str, token: str) -> None:
    """SMTP delivery adapter; intentionally refuses to operate without explicit config."""
    required = ("MIXAURA_SMTP_HOST", "MIXAURA_SMTP_USERNAME", "MIXAURA_SMTP_PASSWORD", "MIXAURA_SMTP_FROM")
    missing = [name for name in required if not os.environ.get(name)]
    if missing:
        raise RuntimeError("SMTP is not configured: " + ", ".join(missing))
    raise NotImplementedError("Choose and configure a production SMTP/TLS provider before enabling delivery")
