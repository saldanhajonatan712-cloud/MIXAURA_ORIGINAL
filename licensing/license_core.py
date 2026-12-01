"""RSA-PSS signed MIX AURA license primitives.

Private signing keys are read only from MIXAURA_RSA_PRIVATE_KEY_PEM at runtime.
This module is server-side only; do not compile it into the plugin.
"""
from __future__ import annotations

import base64
import binascii
import json
import os
import time
import uuid
from dataclasses import dataclass
from typing import Any

from cryptography.exceptions import InvalidSignature
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import padding, rsa

PRODUCT = "com.mixaura.dragon"
MAX_TOKEN_LENGTH = 16_384
PSS_SALT_LENGTH = hashes.SHA256().digest_size


def _b64(data: bytes) -> str:
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode("ascii")


def _unb64(text: str) -> bytes:
    if not text or any(ch.isspace() for ch in text):
        raise ValueError("invalid base64url")
    try:
        return base64.b64decode(text + "=" * (-len(text) % 4), altchars=b"-_", validate=True)
    except (binascii.Error, ValueError) as exc:
        raise ValueError("invalid base64url") from exc


def canonical_json(value: dict[str, Any]) -> bytes:
    return json.dumps(value, sort_keys=True, separators=(",", ":"), ensure_ascii=True).encode("ascii")


def generate_key_pair() -> tuple[bytes, bytes]:
    """Return PKCS8 private PEM and SubjectPublicKeyInfo public PEM (RSA 3072)."""
    key = rsa.generate_private_key(public_exponent=65537, key_size=3072)
    private_pem = key.private_bytes(serialization.Encoding.PEM,
        serialization.PrivateFormat.PKCS8, serialization.NoEncryption())
    public_pem = key.public_key().public_bytes(serialization.Encoding.PEM,
        serialization.PublicFormat.SubjectPublicKeyInfo)
    return private_pem, public_pem


def _private_key() -> rsa.RSAPrivateKey:
    value = os.environ.get("MIXAURA_RSA_PRIVATE_KEY_PEM")
    if not value:
        raise RuntimeError("MIXAURA_RSA_PRIVATE_KEY_PEM is not configured")
    key = serialization.load_pem_private_key(value.replace("\\n", "\n").encode(), password=None)
    if not isinstance(key, rsa.RSAPrivateKey) or key.key_size < 3072:
        raise ValueError("Signing key must be RSA with at least 3072 bits")
    return key


def issue_license(*, expires_at: int, machine_id: str | None = None,
                  license_id: str | None = None, now: int | None = None) -> str:
    issued = int(time.time() if now is None else now)
    if isinstance(expires_at, bool) or not isinstance(expires_at, int) or expires_at <= issued:
        raise ValueError("expires_at must be a future integer timestamp")
    if machine_id is not None and (not isinstance(machine_id, str) or not machine_id):
        raise ValueError("machine_id must be null or a non-empty string")
    if license_id is not None and (not isinstance(license_id, str) or not license_id):
        raise ValueError("license_id must be null or a non-empty string")
    claims = {"v": 1, "product": PRODUCT, "license_id": license_id or str(uuid.uuid4()),
              "issued_at": issued, "expires_at": expires_at, "machine_id": machine_id}
    payload = canonical_json(claims)
    signature = _private_key().sign(payload, padding.PSS(mgf=padding.MGF1(hashes.SHA256()),
        salt_length=PSS_SALT_LENGTH), hashes.SHA256())
    return _b64(payload) + "." + _b64(signature)


@dataclass(frozen=True)
class Validation:
    valid: bool
    reason: str
    claims: dict[str, Any] | None = None


def validate_license(token: str, public_pem: bytes, *, now: int | None = None,
                      machine_id: str | None = None,
                      revoked_ids: set[str] | None = None) -> Validation:
    if not isinstance(token, str) or len(token) > MAX_TOKEN_LENGTH or token.count(".") != 1:
        return Validation(False, "malformed")
    if now is not None and (type(now) is not int or now < 0):
        return Validation(False, "invalid_clock")
    try:
        payload_part, signature_part = token.split(".")
        payload, signature = _unb64(payload_part), _unb64(signature_part)
        claims = json.loads(payload.decode("ascii"))
        if not isinstance(claims, dict) or canonical_json(claims) != payload:
            return Validation(False, "non_canonical_payload")
        key = serialization.load_pem_public_key(public_pem)
        if not isinstance(key, rsa.RSAPublicKey) or key.key_size < 3072:
            return Validation(False, "invalid_public_key")
        try:
            key.verify(signature, payload, padding.PSS(mgf=padding.MGF1(hashes.SHA256()),
                salt_length=PSS_SALT_LENGTH), hashes.SHA256())
        except InvalidSignature:
            return Validation(False, "invalid_signature")
        current = int(time.time() if now is None else now)
        if type(claims.get("v")) is not int or claims["v"] != 1 or claims.get("product") != PRODUCT:
            return Validation(False, "wrong_product_or_version", claims)
        if not isinstance(claims.get("license_id"), str) or not claims["license_id"]:
            return Validation(False, "missing_license_id", claims)
        if (type(claims.get("issued_at")) is not int or type(claims.get("expires_at")) is not int
                or claims["issued_at"] < 0 or claims["expires_at"] <= claims["issued_at"]):
            return Validation(False, "invalid_dates", claims)
        if claims["issued_at"] > current + 300:
            return Validation(False, "issued_in_future", claims)
        if current >= claims["expires_at"]:
            return Validation(False, "expired", claims)
        bound_machine = claims.get("machine_id")
        if bound_machine is not None and (not isinstance(bound_machine, str) or not bound_machine):
            return Validation(False, "invalid_machine_id", claims)
        if bound_machine and bound_machine != machine_id:
            return Validation(False, "machine_mismatch", claims)
        if claims["license_id"] in (revoked_ids or set()):
            return Validation(False, "revoked", claims)
        return Validation(True, "valid", claims)
    except (ValueError, TypeError, UnicodeError, json.JSONDecodeError):
        return Validation(False, "malformed")
    except Exception:
        # Do not expose key material or parser details to a caller.
        return Validation(False, "invalid_signature")


def save_generated_key_pair(private_path: str, public_path: str) -> None:
    """Explicit key-generation helper. Protect private file permissions on POSIX."""
    private, public = generate_key_pair()
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL
    fd = os.open(private_path, flags, 0o600)
    with os.fdopen(fd, "wb") as stream:
        stream.write(private)
    try:
        with open(public_path, "xb") as stream:
            stream.write(public)
    except Exception:
        # Avoid leaving an orphaned private file if public output cannot be created.
        os.unlink(private_path)
        raise
