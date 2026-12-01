"""Minimal revocation persistence; deploy with a durable, access-controlled DB path."""
import sqlite3
from pathlib import Path


class RevocationStore:
    def __init__(self, path: str):
        self.path = path
        Path(path).parent.mkdir(parents=True, exist_ok=True)
        with self._connect() as db:
            db.execute("CREATE TABLE IF NOT EXISTS revoked (license_id TEXT PRIMARY KEY, revoked_at INTEGER NOT NULL, reason TEXT NOT NULL DEFAULT '')")

    def _connect(self):
        return sqlite3.connect(self.path, timeout=10)

    def revoke(self, license_id: str, revoked_at: int, reason: str = "") -> None:
        if not license_id.strip():
            raise ValueError("license_id is required")
        with self._connect() as db:
            db.execute("INSERT OR IGNORE INTO revoked(license_id, revoked_at, reason) VALUES (?, ?, ?)",
                       (license_id, revoked_at, reason[:500]))

    def is_revoked(self, license_id: str) -> bool:
        with self._connect() as db:
            return db.execute("SELECT 1 FROM revoked WHERE license_id = ?", (license_id,)).fetchone() is not None

    def ids(self) -> set[str]:
        with self._connect() as db:
            return {row[0] for row in db.execute("SELECT license_id FROM revoked")}
