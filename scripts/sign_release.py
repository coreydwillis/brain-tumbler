#!/usr/bin/env python3
"""Writes SHA256SUMS for every file in a release folder and signs it.

Usage: PSYCOOP_SIGNING_KEY=<base64 private key> python3 scripts/sign_release.py <folder> <tag>
       python3 scripts/sign_release.py --launcher-key   (prints the launchers' public key)

Writes <folder>/SHA256SUMS ("<hex>  <file name>" lines) and <folder>/SHA256SUMS.sig (base64
Ed25519 signature of "PsyCoopDX release <tag>\n" followed by SHA256SUMS). Signing the tag ties
the list to this release. If the launchers carry a public key, the script checks that all three
carry the same one and that the secret matches it, so a wrong secret or a mistyped key can't
publish a release that some launchers would refuse.
"""

import base64
import hashlib
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# The launcher's own Ed25519 code signs too, so CI installs no package while the secret is set.
sys.path.insert(0, str(ROOT / "launcher"))
from psycoopdx_launcher.release_signature import (  # noqa: E402
    ed25519_public_key, ed25519_sign, ed25519_verify, release_message,
)
SKIP = {"SHA256SUMS", "SHA256SUMS.sig"}
LAUNCHER_KEYS = [
    ("launcher/psycoopdx_launcher/release_signature.py", r'^RELEASE_SIGNING_PUBLIC_KEY = "([^"]*)"'),
    ("platforms/macos/Sources/LauncherCore/Updates.swift", r'public static let signingPublicKey = "([^"]*)"'),
    ("platforms/windows/launcher/PsyCoopCore.cs", r'public const string ReleaseSigningPublicKey = "([^"]*)";'),
]


def launcher_public_keys() -> dict[str, str]:
    """The public key each launcher carries. Raises if one can't be found."""
    keys = {}
    for rel, pattern in LAUNCHER_KEYS:
        m = re.search(pattern, (ROOT / rel).read_text(encoding="utf-8"), re.M)
        if not m:
            raise RuntimeError(f"Couldn't find the signing public key in {rel}.")
        keys[rel] = m.group(1)
    return keys


def main() -> int:
    if sys.argv[1:] == ["--launcher-key"]:
        # Prints the launchers' public key (empty before setup); fails if they disagree.
        keys = set(launcher_public_keys().values())
        if len(keys) != 1:
            print("The launchers carry different signing public keys.", file=sys.stderr)
            return 1
        print(keys.pop())
        return 0
    if len(sys.argv) != 3 or not sys.argv[2].strip():
        print(__doc__, file=sys.stderr)
        return 2
    folder = Path(sys.argv[1])
    tag = sys.argv[2].strip()
    secret = os.environ.get("PSYCOOP_SIGNING_KEY", "").strip()
    if not secret:
        print("PSYCOOP_SIGNING_KEY isn't set.", file=sys.stderr)
        return 1
    try:
        seed = base64.b64decode(secret, validate=True)
        public_raw = ed25519_public_key(seed)
    except ValueError:
        print("PSYCOOP_SIGNING_KEY isn't a base64 32-byte Ed25519 key.", file=sys.stderr)
        return 1
    public = base64.b64encode(public_raw).decode()
    try:
        keys = launcher_public_keys()
    except RuntimeError as exc:
        print(exc, file=sys.stderr)
        return 1
    if len(set(keys.values())) != 1:
        print("The launchers carry different signing public keys: " +
              ", ".join(f"{rel}={k or '(empty)'}" for rel, k in keys.items()), file=sys.stderr)
        return 1
    expected = next(iter(keys.values()))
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
    signature = ed25519_sign(seed, release_message(tag, sums))
    if not ed25519_verify(public_raw, release_message(tag, sums), signature):
        print("The new signature didn't verify.", file=sys.stderr)
        return 1
    (folder / "SHA256SUMS").write_bytes(sums)
    (folder / "SHA256SUMS.sig").write_text(base64.b64encode(signature).decode() + "\n", encoding="ascii")
    print(f"Signed {len(lines)} files for {tag} with key {public}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
