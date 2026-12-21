#!/usr/bin/env python3
"""Makes the Ed25519 key that signs PsyCoopDX releases. Run it once, on your own computer.

It prints two lines:
  - the private key: save it as the repository secret PSYCOOP_SIGNING_KEY
    (Settings > Secrets and variables > Actions), and keep a copy somewhere safe.
    Anyone who has it can sign updates that every launcher will install.
  - the public key: not secret. It goes into the three launchers (see docs/release-signing.md).

Needs the "cryptography" package (pip install cryptography).
"""

import base64

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey


def main() -> None:
    key = Ed25519PrivateKey.generate()
    private_raw = key.private_bytes(serialization.Encoding.Raw, serialization.PrivateFormat.Raw,
                                    serialization.NoEncryption())
    public_raw = key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
    print("PSYCOOP_SIGNING_KEY (secret):", base64.b64encode(private_raw).decode())
    print("Public key (goes in the launchers):", base64.b64encode(public_raw).decode())


if __name__ == "__main__":
    main()
