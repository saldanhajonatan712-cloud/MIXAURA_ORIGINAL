# MIX AURA licensing foundation

This directory is **server-side scaffolding**, not yet a production licensing service. It is not compiled into the VST3.

## Implemented primitives

- RSA-3072 keypair generation and RSA-PSS/SHA-256 license signatures (`license_core.py`).
- Canonical JSON claims: product, unique license ID, issue/expiry times, optional device binding.
- Public-key signature validation, expiration/product/device checks, malformed/tampered token rejection.
- SQLite revocation registry (`revocations.py`).
- PBKDF2-HMAC-SHA256 admin password hash and verification helpers (`admin_auth.py`). No default password is created.
- Generic HMAC-SHA256 webhook signature verification helper. This is not provider-specific and does not establish that a payment is genuinely settled.
- SMTP adapter boundary fails closed; no email is sent until a real provider/TLS implementation is configured.

## Keys and deployment secrets

Generate a keypair only in a controlled environment and immediately store the private PEM in the deployment secret manager under `MIXAURA_RSA_PRIVATE_KEY_PEM`. The matching public PEM is safe to distribute, but must be configured into the native plugin build separately. Do not put private PEM in GitHub variables, source, Actions artifacts, build logs, or the VST3. `save_generated_key_pair()` uses exclusive file creation and POSIX mode 0600; use a protected temporary directory and securely transfer the private key to the secret manager, then remove the local copy. No production keypair is included in this repository.

Set `MIXAURA_ADMIN_PASSWORD_HASH` to the encoded output of `hash_password()`; never store a raw admin password. Generate the hash locally in a private environment and add it as a secret. The helper is not a web login or hosted admin panel.

`licensing/.env.example` lists expected names only and contains no credentials.

## Tests

From the repository root, install `pip install -r licensing/requirements.txt` and run `python -m unittest discover -s licensing/tests -v`. The test keypair is generated in memory for tests and is not committed.

## Not yet integrated / required before sales

- Native VST3 activation UI and validation: not implemented. The plugin does not yet embed a public key or enforce license state.
- Hosted admin panel/API, session security, TLS, rate limiting, durable production database, audit trail and password-change flow.
- Provider-specific verified-payment webhook, idempotency, purchase/customer mapping, refunds/chargebacks, and license issuance orchestration.
- Real SMTP/Gmail OAuth or app-password integration and delivery/retry tests.
- Offline revocation distribution: currently the store is server-side; the plugin cannot learn a later revocation without a signed refresh protocol and network policy.
- Production keys/secrets, payment/email provider configuration, Windows plugin build and host activation tests.
