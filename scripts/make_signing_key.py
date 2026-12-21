#!/usr/bin/env python3
"""Makes the Ed25519 key that signs PsyCoopDX releases. Run it once, on your own computer.

It prints two lines:
  - the private key: save it as PSYCOOP_SIGNING_KEY, a secret of the protected "release"
    environment (Settings > Environments > release), not as a repository secret. See
    docs/release-signing.md. Keep a copy somewhere safe.
    Anyone who has it can sign updates that every launcher will install.
  - the public key: not secret. It goes into the three launchers (see docs/release-signing.md).

Needs only Python 3.
"""

import base64
import secrets
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "launcher"))
from psycoopdx_launcher.release_signature import ed25519_public_key  # noqa: E402


def main() -> None:
    private_raw = secrets.token_bytes(32)
    public_raw = ed25519_public_key(private_raw)
    print("PSYCOOP_SIGNING_KEY (secret):", base64.b64encode(private_raw).decode())
    print("Public key (goes in the launchers):", base64.b64encode(public_raw).decode())


if __name__ == "__main__":
    main()
