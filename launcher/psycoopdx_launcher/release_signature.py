"""Checks release downloads against a signed list of SHA-256 hashes.

Each release carries SHA256SUMS (lines of "<hex>  <file name>") and SHA256SUMS.sig, the
base64 Ed25519 signature of SHA256SUMS. The release workflow signs with a key kept as a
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


def signed_sha256(sums_bytes: bytes, signature_text: str, asset_name: str, public_key_b64: str) -> str:
    """Returns the asset's SHA-256 from a signed SHA256SUMS, or raises ValueError."""
    try:
        public_key = base64.b64decode(public_key_b64.strip(), validate=True)
        signature = base64.b64decode(signature_text.strip(), validate=True)
    except (ValueError, base64.binascii.Error) as exc:
        raise ValueError("The release signature isn't readable.") from exc
    if not ed25519_verify(public_key, sums_bytes, signature):
        raise ValueError("The release's file list isn't signed by PsyCoopDX.")
    digest = parse_sums(sums_bytes.decode("utf-8", "replace")).get(asset_name, "")
    if not digest:
        raise ValueError(f"{asset_name} isn't in the release's signed file list.")
    return digest
