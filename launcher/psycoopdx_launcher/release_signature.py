"""Checks release downloads against a signed list of SHA-256 hashes.

Each release carries SHA256SUMS (lines of "<hex>  <file name>") and SHA256SUMS.sig, the
base64 Ed25519 signature of release_message(tag, SHA256SUMS): the release's tag on one line,
then the list. Signing the tag ties the list to its release, so an older release's list and
files can't be passed off as a newer one. The release workflow signs with a key kept as a
GitHub secret; the public half is RELEASE_SIGNING_PUBLIC_KEY below. A download is used only
if its hash is in a list that this key signed.

The verifier is a plain-Python Ed25519 check (RFC 8032), so the launcher needs no extra
packages. It runs once per update, so speed doesn't matter.
"""

from __future__ import annotations

import base64
import hashlib
import re

# Base64 of the 32-byte Ed25519 public key. Empty until the signing key is set up; while it's
# empty, updates are checked only against the hash GitHub reports, as before.
RELEASE_SIGNING_PUBLIC_KEY = ""

_P = 2**255 - 19
_L = 2**252 + 27742317777372353535851937790883648493
_D = (-121665 * pow(121666, _P - 2, _P)) % _P
_SQRT_M1 = pow(2, (_P - 1) // 4, _P)


def _edwards_add(a, b):
    x1, y1, z1, t1 = a
    x2, y2, z2, t2 = b
    k = (y1 - x1) * (y2 - x2) % _P
    l_ = (y1 + x1) * (y2 + x2) % _P
    c = 2 * t1 * t2 * _D % _P
    d = 2 * z1 * z2 % _P
    e, f, g, h = l_ - k, d - c, d + c, l_ + k
    return (e * f % _P, g * h % _P, f * g % _P, e * h % _P)


def _scalar_mult(s, point):
    result = (0, 1, 1, 0)
    while s > 0:
        if s & 1:
            result = _edwards_add(result, point)
        point = _edwards_add(point, point)
        s >>= 1
    return result


def _recover_x(y, sign):
    if y >= _P:
        return None
    x2 = (y * y - 1) * pow(_D * y * y + 1, _P - 2, _P) % _P
    if x2 == 0:
        return None if sign else 0
    x = pow(x2, (_P + 3) // 8, _P)
    if (x * x - x2) % _P != 0:
        x = x * _SQRT_M1 % _P
    if (x * x - x2) % _P != 0:
        return None
    if (x & 1) != sign:
        x = _P - x
    return x


def _decompress(data: bytes):
    if len(data) != 32:
        return None
    y = int.from_bytes(data, "little")
    sign = y >> 255
    y &= (1 << 255) - 1
    x = _recover_x(y, sign)
    if x is None:
        return None
    return (x, y, 1, x * y % _P)


def _equal(a, b) -> bool:
    x1, y1, z1, _ = a
    x2, y2, z2, _ = b
    return (x1 * z2 - x2 * z1) % _P == 0 and (y1 * z2 - y2 * z1) % _P == 0


_G_Y = 4 * pow(5, _P - 2, _P) % _P
_G = (_recover_x(_G_Y, 0), _G_Y, 1, _recover_x(_G_Y, 0) * _G_Y % _P)


def _compress(point) -> bytes:
    x, y, z, _ = point
    zinv = pow(z, _P - 2, _P)
    x, y = x * zinv % _P, y * zinv % _P
    return (y | ((x & 1) << 255)).to_bytes(32, "little")


def _secret_scalar(seed: bytes) -> tuple[int, bytes]:
    h = hashlib.sha512(seed).digest()
    a = int.from_bytes(h[:32], "little")
    a &= (1 << 254) - 8
    a |= 1 << 254
    return a, h[32:]


def ed25519_public_key(seed: bytes) -> bytes:
    """The public key for a 32-byte Ed25519 seed (RFC 8032)."""
    if len(seed) != 32:
        raise ValueError("An Ed25519 seed is 32 bytes.")
    a, _ = _secret_scalar(seed)
    return _compress(_scalar_mult(a, _G))


def ed25519_sign(seed: bytes, message: bytes) -> bytes:
    """Signs message with a 32-byte Ed25519 seed (RFC 8032). Used by the release scripts, so
    signing needs no third-party package; it isn't constant-time, so run it only in CI or on
    your own computer."""
    if len(seed) != 32:
        raise ValueError("An Ed25519 seed is 32 bytes.")
    a, prefix = _secret_scalar(seed)
    public_key = _compress(_scalar_mult(a, _G))
    r = int.from_bytes(hashlib.sha512(prefix + message).digest(), "little") % _L
    r_enc = _compress(_scalar_mult(r, _G))
    h = int.from_bytes(hashlib.sha512(r_enc + public_key + message).digest(), "little") % _L
    s_val = (r + h * a) % _L
    return r_enc + s_val.to_bytes(32, "little")


def ed25519_verify(public_key: bytes, message: bytes, signature: bytes) -> bool:
    """Returns True only for a valid Ed25519 signature of message by public_key."""
    if len(public_key) != 32 or len(signature) != 64:
        return False
    a = _decompress(public_key)
    r = _decompress(signature[:32])
    if a is None or r is None:
        return False
    s = int.from_bytes(signature[32:], "little")
    if s >= _L:
        return False
    h = int.from_bytes(hashlib.sha512(signature[:32] + public_key + message).digest(), "little") % _L
    return _equal(_scalar_mult(s, _G), _edwards_add(r, _scalar_mult(h, a)))


_SUM_LINE = re.compile(r"^([0-9a-fA-F]{64}) [ *]?(\S.*)$")


def parse_sums(text: str) -> dict[str, str]:
    sums: dict[str, str] = {}
    for line in text.splitlines():
        m = _SUM_LINE.match(line.strip())
        if m:
            sums[m.group(2).strip()] = m.group(1).lower()
    return sums


def release_message(tag: str, sums_bytes: bytes) -> bytes:
    """What the release workflow signs: the tag, then SHA256SUMS."""
    return b"PsyCoopDX release " + tag.encode("utf-8") + b"\n" + sums_bytes


def signed_sha256(sums_bytes: bytes, signature_text: str, asset_name: str, public_key_b64: str, tag: str) -> str:
    """Returns the asset's SHA-256 from SHA256SUMS signed for this release tag, or raises ValueError."""
    try:
        public_key = base64.b64decode(public_key_b64.strip(), validate=True)
        signature = base64.b64decode(signature_text.strip(), validate=True)
    except (ValueError, base64.binascii.Error) as exc:
        raise ValueError("The release signature isn't readable.") from exc
    if not ed25519_verify(public_key, release_message(tag, sums_bytes), signature):
        raise ValueError(f"The file list isn't signed by PsyCoopDX for {tag}.")
    digest = parse_sums(sums_bytes.decode("utf-8", "replace")).get(asset_name, "")
    if not digest:
        raise ValueError(f"{asset_name} isn't in the release's signed file list.")
    return digest


def _main(argv: list[str]) -> int:
    """python3 -m psycoopdx_launcher.release_signature SHA256SUMS SHA256SUMS.sig TAG [PUBLIC_KEY]"""
    import sys
    if len(argv) not in (3, 4):
        print(_main.__doc__, file=sys.stderr)
        return 2
    sums_path, sig_path, tag = argv[:3]
    key = argv[3] if len(argv) == 4 else RELEASE_SIGNING_PUBLIC_KEY
    if not key:
        print("Give the public key; the launcher doesn't carry one yet.", file=sys.stderr)
        return 2
    with open(sums_path, "rb") as fh:
        sums = fh.read()
    with open(sig_path, "r", encoding="ascii") as fh:
        sig = fh.read()
    try:
        public_key = base64.b64decode(key.strip(), validate=True)
        signature = base64.b64decode(sig.strip(), validate=True)
    except (ValueError, base64.binascii.Error):
        print("The key or signature isn't readable.", file=sys.stderr)
        return 1
    if not ed25519_verify(public_key, release_message(tag, sums), signature):
        print(f"NOT signed for {tag}.", file=sys.stderr)
        return 1
    print(f"SHA256SUMS is signed for {tag}.")
    return 0


if __name__ == "__main__":
    import sys
    sys.exit(_main(sys.argv[1:]))
