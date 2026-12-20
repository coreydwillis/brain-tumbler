#!/usr/bin/env python3
"""Writes SHA256SUMS for every file in a release folder and signs it.

Usage: PSYCOOP_SIGNING_KEY=<base64 private key> python3 scripts/sign_release.py <folder>

Writes <folder>/SHA256SUMS ("<hex>  <file name>" lines) and <folder>/SHA256SUMS.sig (base64
Ed25519 signature of SHA256SUMS). If the launchers already carry a public key, the script
checks that the secret matches it, so a wrong secret can't publish a release that every
launcher would refuse.
"""

import base64
import hashlib
import os
import re
import sys
from pathlib import Path

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

ROOT = Path(__file__).resolve().parent.parent
SKIP = {"SHA256SUMS", "SHA256SUMS.sig"}


def launcher_public_key() -> str:
    text = (ROOT / "launcher" / "psycoopdx_launcher" / "release_signature.py").read_text(encoding="utf-8")
    m = re.search(r'^RELEASE_SIGNING_PUBLIC_KEY = "([^"]*)"', text, re.M)
    return m.group(1) if m else ""


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    folder = Path(sys.argv[1])
    secret = os.environ.get("PSYCOOP_SIGNING_KEY", "").strip()
    if not secret:
        print("PSYCOOP_SIGNING_KEY isn't set.", file=sys.stderr)
        return 1
    key = Ed25519PrivateKey.from_private_bytes(base64.b64decode(secret, validate=True))
    public = base64.b64encode(key.public_key().public_bytes(serialization.Encoding.Raw,
                                                            serialization.PublicFormat.Raw)).decode()
    expected = launcher_public_key()
    if expected and expected != public:
        print("PSYCOOP_SIGNING_KEY doesn't match the public key in the launchers.", file=sys.stderr)
        return 1

    lines = []
    for path in sorted(p for p in folder.iterdir() if p.is_file() and p.name not in SKIP):
        if any(c.isspace() for c in path.name):
            print(f"Refusing to list {path.name!r}: file names can't contain spaces.", file=sys.stderr)
            return 1
        digest = hashlib.sha256()
        with open(path, "rb") as fh:
            for chunk in iter(lambda: fh.read(1 << 20), b""):
                digest.update(chunk)
        lines.append(f"{digest.hexdigest()}  {path.name}\n")
    if not lines:
        print("No release files to sign.", file=sys.stderr)
        return 1
    sums = "".join(lines).encode("utf-8")
    (folder / "SHA256SUMS").write_bytes(sums)
    (folder / "SHA256SUMS.sig").write_text(base64.b64encode(key.sign(sums)).decode() + "\n", encoding="ascii")
    print(f"Signed {len(lines)} files with key {public}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
