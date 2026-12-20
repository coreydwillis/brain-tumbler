"""Clean-room runtime character portrait extractor for psycoopdx.

Reads official in-game character sayline head textures (textures/ui/sayline heads/*.dds)
from the user's own locally installed Psychonauts WorkResource/PCLevelPackFiles/*.ppf
archives and caches decoded PNGs into ~/.cache/psycoopdx/portraits/.

No copyrighted game assets are shipped or stored in the psycoopdx repository.
Uses only the Python standard library (struct, zlib) with zero external dependencies.
"""

from __future__ import annotations

import os
import struct
import zlib
from pathlib import Path

PORTRAIT_CACHE_DIR = Path.home() / ".cache" / "psycoopdx" / "portraits"
PORTRAIT_MARKER = ".portraits_v1"

# Mapping from psycoopdx character id -> (preferred_ppf_filenames, sayline_dds_basename)
# All basenames are matched case-insensitively against TPAK entries ending in "heads/<name>".
CHARACTER_PORTRAIT_SOURCES: dict[str, tuple[tuple[str, ...], str]] = {
    "raz":           (("ASCO.ppf", "CAMA.ppf"), "raz.dds"),
    "lili":          (("ASLB.ppf", "CAMA.ppf"), "lili.dds"),
    "dogen":         (("common.ppf",), "dogen.dds"),
    "sasha":         (("ASLB.ppf", "CASA.ppf"), "sasha_sayline.dds"),
    "milla":         (("ASLB.ppf", "MIFL.ppf"), "milla.dds"),
    "ford":          (("CABH.ppf", "CAJA.ppf"), "fordjanitor_sayline.dds"),
    "oleander":      (("ASCO.ppf", "BBA1.ppf"), "coach.dds"),
    "boyd":          (("ASGR.ppf", "MMI1.ppf"), "boyd.dds"),
    "straitjacket":  (("ASCO.ppf", "CAMA.ppf"), "raz.dds"),
    "bobby":         (("common.ppf",), "bobby.dds"),
    "censor":        (("BVRB.ppf", "SACU.ppf"), "censoricon.dds"),
    "sheegor":       (("ASLB.ppf", "ASUP.ppf"), "sheegor_sayline.dds"),
    "loboto":        (("common.ppf", "ASLB.ppf"), "lobato_sayline.dds"),
    "gman":          (("MMI1.ppf", "MMI2.ppf"), "gman.dds"),
    "gloria":        (("ASGR.ppf", "THMS.ppf"), "gloria.dds"),
    "fred":          (("ASCO.ppf", "WWMA.ppf"), "fred.dds"),
    "chloe":         (("common.ppf",), "chloe.dds"),
    "benny":         (("common.ppf",), "benny.dds"),
    "maloof":        (("common.ppf",), "maloof.dds"),
    "mikhail":       (("common.ppf",), "mikhail.dds"),
    "phoebe":        (("common.ppf",), "phoebe.dds"),
    "quentin":       (("common.ppf",), "quentin.dds"),
    "vernon":        (("common.ppf",), "vernon.dds"),
    "edgar":         (("ASCO.ppf", "BVES.ppf"), "edgar.dds"),
    "matador":       (("BVMA.ppf", "BVRB.ppf"), "matador.dds"),
    "cobra":         (("BVWC.ppf", "BVRB.ppf"), "cobra_sayline.dds"),
    "napoleon":      (("WWMA.ppf",), "napoleon_sayline.dds"),
    "bvraz":         (("BVES.ppf", "BVRB.ppf"), "bvraz.dds"),
    "ninjaford":     (("ASCO.ppf", "CAJA.ppf"), "fordninja_sayline.dds"),
    "chefford":      (("CALI.ppf", "CAMA.ppf"), "fordcook_sayline.dds"),
    "kidcoach":      (("MCBB.ppf", "MCTC.ppf"), "kidcoach.dds"),
    "butcher":       (("MCBB.ppf", "MCTC.ppf"), "butcher.dds"),
    "fredtshirt":    (("WWMA.ppf", "ASCO.ppf"), "fred_ww.dds"),
    "crystal":       (("common.ppf",), "crystal.dds"),
    "elton":         (("common.ppf",), "elton.dds"),
    "nils":          (("common.ppf",), "nils.dds"),
    "jt":            (("common.ppf",), "jt.dds"),
    "kitty":         (("common.ppf",), "kitty.dds"),
    "franke":        (("common.ppf",), "franke.dds"),
    "clem":          (("common.ppf",), "clem.dds"),
    "scoutford":     (("ASGR.ppf", "CABH.ppf"), "fordscout_sayline.dds"),
    "skipperford":   (("CABH.ppf",), "fordskipper_sayline.dds"),
    "tiger":         (("BVWT.ppf", "BVRB.ppf"), "tiger_sayline.dds"),
    "dragon":        (("BVWD.ppf", "BVRB.ppf"), "dragon_sayline.dds"),
    "eagle":         (("BVWE.ppf", "BVRB.ppf"), "eagle_sayline.dds"),
    "crispin":       (("ASCO.ppf", "ASUP.ppf"), "cryspen.dds"),
    "becky":         (("THMS.ppf",), "becky_sayline.dds"),
    "jasper":        (("THFB.ppf", "THMS.ppf"), "jasper_sayline.dds"),
    "phantom":       (("THCW.ppf", "THMS.ppf"), "phantom_sayline.dds"),
    "denmother":     (("MMDM.ppf", "MMI2.ppf"), "denmother.dds"),
    "squirt":        (("MMI1.ppf", "MMI2.ppf"), "rainbowsquirt_sayline.dds"),
    "kochamara":     (("LOCB.ppf", "LOMA.ppf"), "ultracoach.dds"),
    "knifethrower":  (("MCTC.ppf", "MCBB.ppf"), "butchersilhouette.dds"),
    "augustus":      (("MCBB.ppf", "MCTC.ppf"), "evilrazdad.dds"),
    "demonbunny":    (("MIFL.ppf", "THFB.ppf"), "demonchildren.dds"),
    "burlycensor":   (("BVRB.ppf", "SACU.ppf"), "suicidecensoricon.dds"),
    "bulldog":       (("BVES.ppf", "BVRB.ppf"), "streetpainter_bulldog.dds"),
    "knight":        (("WWMA.ppf",), "knight_sayline.dds"),
    "milka":         (("common.ppf",), "milka.dds"),
    "chops":         (("common.ppf",), "chops.dds"),
    "elka": (("common.ppf",), "elka.dds"),
    "bear": (("CAGP.ppf",), "bear.dds"),
    "cougar": (("CAGP.ppf",), "cougar.dds"),
    "elodio": (("BVRB.ppf",), "bv_bull.dds"),
    "linda": (("LLLL.ppf",), "ll_healthbar_lungfish.dds"),
    "megacensor": (("SACU.ppf",), "sa_healthbar_megacensor.dds"),
    "squirrel": (("CAGP.ppf",), "squirrel.dds"),
    "salamander": (("CAGP.ppf",), "salamander.dds"),
}


def _rgb565_to_rgb888(c: int) -> tuple[int, int, int]:
    r = ((c >> 11) & 0x1F) * 255 // 31
    g = ((c >> 5) & 0x3F) * 255 // 63
    b = (c & 0x1F) * 255 // 31
    return r, g, b


def _decode_dxt_rgba(data: bytes, offset: int, w: int, h: int, fmt: int) -> bytearray:
    """Decodes DXT1 (fmt=9), DXT3 (fmt=10), or DXT5 (fmt=11) into top-down RGBA8."""
    out = bytearray(w * h * 4)
    bw = max(1, (w + 3) // 4)
    bh = max(1, (h + 3) // 4)
    pos = offset
    for by in range(bh):
        for bx in range(bw):
            # Decode alpha block if DXT3 or DXT5
            alphas = [255] * 16
            if fmt == 10:  # DXT3: 64-bit explicit 4-bit alphas
                ab = struct.unpack_from("<Q", data, pos)[0]
                pos += 8
                for i in range(16):
                    a4 = (ab >> (i * 4)) & 0xF
                    alphas[i] = (a4 << 4) | a4
            elif fmt == 11:  # DXT5: 2 endpoint bytes + 48-bit 3-bit indices
                a0, a1 = data[pos], data[pos + 1]
                bits = int.from_bytes(data[pos + 2 : pos + 8], "little")
                pos += 8
                lut = [a0, a1, 0, 0, 0, 0, 0, 0]
                if a0 > a1:
                    lut[2] = (6 * a0 + 1 * a1) // 7
                    lut[3] = (5 * a0 + 2 * a1) // 7
                    lut[4] = (4 * a0 + 3 * a1) // 7
                    lut[5] = (3 * a0 + 4 * a1) // 7
                    lut[6] = (2 * a0 + 5 * a1) // 7
                    lut[7] = (1 * a0 + 6 * a1) // 7
                else:
                    lut[2] = (4 * a0 + 1 * a1) // 5
                    lut[3] = (3 * a0 + 2 * a1) // 5
                    lut[4] = (2 * a0 + 3 * a1) // 5
                    lut[5] = (1 * a0 + 4 * a1) // 5
                    lut[6] = 0
                    lut[7] = 255
                for i in range(16):
                    alphas[i] = lut[(bits >> (i * 3)) & 0x7]

            # Color block (64 bits: c0, c1, 32-bit 2-bit indices)
            c0, c1, cidx = struct.unpack_from("<HHI", data, pos)
            pos += 8
            r0, g0, b0 = _rgb565_to_rgb888(c0)
            r1, g1, b1 = _rgb565_to_rgb888(c1)
            if fmt != 9 or c0 > c1:
                cols = (
                    (r0, g0, b0, 255),
                    (r1, g1, b1, 255),
                    ((2 * r0 + r1) // 3, (2 * g0 + g1) // 3, (2 * b0 + b1) // 3, 255),
                    ((r0 + 2 * r1) // 3, (g0 + 2 * g1) // 3, (b0 + 2 * b1) // 3, 255),
                )
            else:
                cols = (
                    (r0, g0, b0, 255),
                    (r1, g1, b1, 255),
                    ((r0 + r1) // 2, (g0 + g1) // 2, (b0 + b1) // 2, 255),
                    (0, 0, 0, 0),
                )

            for py in range(4):
                yy = by * 4 + py
                if yy >= h:
                    break
                row_base = yy * w * 4
                for px in range(4):
                    xx = bx * 4 + px
                    if xx >= w:
                        break
                    i = py * 4 + px
                    ci = (cidx >> (i * 2)) & 0x3
                    r, g, b, ca = cols[ci]
                    a = ca if fmt == 9 else alphas[i]
                    dst = row_base + xx * 4
                    out[dst] = r
                    out[dst + 1] = g
                    out[dst + 2] = b
                    out[dst + 3] = a
    return out


def _decode_raw_rgba(data: bytes, offset: int, w: int, h: int, fmt: int) -> bytearray | None:
    """Decodes uncompressed Psychonauts TPAK formats (0=BGRA8, 1=BGR8, 2=RGB565, 3=ARGB1555, 4=ARGB4444)."""
    n = w * h
    out = bytearray(n * 4)
    if fmt == 0:  # A8R8G8B8 (little-endian B, G, R, A)
        if offset + n * 4 > len(data):
            return None
        for i in range(n):
            s = offset + i * 4
            d = i * 4
            out[d] = data[s + 2]
            out[d + 1] = data[s + 1]
            out[d + 2] = data[s]
            out[d + 3] = data[s + 3]
        return out
    if fmt == 1:  # R8G8B8 (B, G, R)
        if offset + n * 3 > len(data):
            return None
        for i in range(n):
            s = offset + i * 3
            d = i * 4
            out[d] = data[s + 2]
            out[d + 1] = data[s + 1]
            out[d + 2] = data[s]
            out[d + 3] = 255
        return out
    if fmt in (2, 3, 4):
        if offset + n * 2 > len(data):
            return None
        for i in range(n):
            px = struct.unpack_from("<H", data, offset + i * 2)[0]
            d = i * 4
            if fmt == 2:
                r, g, b = _rgb565_to_rgb888(px)
                a = 255
            elif fmt == 3:
                r = ((px >> 10) & 0x1F) * 255 // 31
                g = ((px >> 5) & 0x1F) * 255 // 31
                b = (px & 0x1F) * 255 // 31
                a = 255 if (px & 0x8000) else 0
            else:
                r = ((px >> 8) & 0xF) * 17
                g = ((px >> 4) & 0xF) * 17
                b = (px & 0xF) * 17
                a = ((px >> 12) & 0xF) * 17
            out[d] = r
            out[d + 1] = g
            out[d + 2] = b
            out[d + 3] = a
        return out
    return None


def _encode_png_rgba(w: int, h: int, rgba: bytearray) -> bytes:
    """Minimal stdlib PNG encoder (8-bit RGBA) with zero external dependencies."""
    def chunk(ctype: bytes, payload: bytes) -> bytes:
        crc = zlib.crc32(ctype + payload) & 0xFFFFFFFF
        return struct.pack(">I", len(payload)) + ctype + payload + struct.pack(">I", crc)

    raw_rows = bytearray()
    stride = w * 4
    for y in range(h):
        raw_rows.append(0)  # filter type 0 (None)
        raw_rows.extend(rgba[y * stride : (y + 1) * stride])

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    idat = zlib.compress(bytes(raw_rows), 6)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", idat) + chunk(b"IEND", b"")


def _extract_head_dds_from_ppf(ppf_bytes: bytes, wanted_basenames: set[str]) -> dict[str, bytes]:
    """Scans a .ppf TPAK section for wanted sayline head .dds textures and returns {basename: png_bytes}."""
    results: dict[str, bytes] = {}
    if not wanted_basenames:
        return results
    mpak_idx = ppf_bytes.find(b"MPAK")
    tpak_end = mpak_idx if mpak_idx > 0 else len(ppf_bytes)
    low_buf = ppf_bytes[:tpak_end].lower()

    for base in list(wanted_basenames):
        found = False
        for sep in (b"heads\\" + base.encode("ascii"), b"heads/" + base.encode("ascii")):
            scan_pos = 0
            while scan_pos < tpak_end:
                hit = low_buf.find(sep, scan_pos)
                if hit < 0:
                    break
                scan_pos = hit + 1
                s0 = low_buf.rfind(b"textures\\", max(0, hit - 40), hit)
                if s0 < 0:
                    s0 = low_buf.rfind(b"textures/", max(0, hit - 40), hit)
                if s0 < 2:
                    continue
                slen = struct.unpack_from("<H", ppf_bytes, s0 - 2)[0]
                if slen < 14 or slen > 256 or s0 + slen + 44 > tpak_end:
                    continue
                if ppf_bytes[s0 + slen - 1] != 0:
                    continue
                hdr_off = s0 + slen
                fmt, f1, _f2, w, h, _mips = struct.unpack_from("<6I", ppf_bytes, hdr_off + 4)
                if f1 == 1 or w < 16 or h < 16 or w > 512 or h > 512:
                    continue
                data_off = hdr_off + 44
                if fmt in (9, 10, 11):
                    bsz = 8 if fmt == 9 else 16
                    needed = max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * bsz
                    if data_off + needed > tpak_end:
                        continue
                    rgba = _decode_dxt_rgba(ppf_bytes, data_off, w, h, fmt)
                else:
                    rgba = _decode_raw_rgba(ppf_bytes, data_off, w, h, fmt)
                    if rgba is None:
                        continue
                results[base] = _encode_png_rgba(w, h, rgba)
                found = True
                break
            if found:
                break
    return results


def find_packfiles_dir(game_dir: Path | None) -> Path | None:
    if not game_dir:
        return None
    for cand in (
        game_dir / "WorkResource" / "PCLevelPackFiles",
        game_dir / "game" / "WorkResource" / "PCLevelPackFiles",
        game_dir / "Contents" / "Resources" / "WorkResource" / "PCLevelPackFiles",
        game_dir / "Contents" / "MacOS" / "WorkResource" / "PCLevelPackFiles",
        game_dir.parent / "WorkResource" / "PCLevelPackFiles",
    ):
        if cand.is_dir():
            return cand
    return None


def portrait_path_for(char_id: str, cache_dir: Path = PORTRAIT_CACHE_DIR) -> Path | None:
    p = cache_dir / f"{char_id}.png"
    return p if p.is_file() else None


def extract_character_portraits(
    game_dir: Path | None,
    cache_dir: Path = PORTRAIT_CACHE_DIR,
    force: bool = False,
) -> dict[str, Path]:
    """Extracts local character portraits from the user's own Psychonauts .ppf packfiles into cache_dir."""
    out: dict[str, Path] = {}
    marker = cache_dir / PORTRAIT_MARKER
    if not force and marker.is_file():
        for cid in CHARACTER_PORTRAIT_SOURCES:
            p = cache_dir / f"{cid}.png"
            if p.is_file():
                out[cid] = p
        if len(out) >= 50:
            return out

    pack_dir = find_packfiles_dir(game_dir)
    if pack_dir is None:
        return out

    try:
        cache_dir.mkdir(parents=True, exist_ok=True)
    except OSError:
        return out

    # Build a case-insensitive map of available .ppf files
    ppf_map: dict[str, Path] = {}
    try:
        for entry in pack_dir.iterdir():
            if entry.is_file() and entry.suffix.lower() == ".ppf":
                ppf_map[entry.name.lower()] = entry
    except OSError:
        return out

    # Group needed basenames by preferred .ppf so each .ppf is read at most once
    ppf_to_bases: dict[str, set[str]] = {}
    base_to_cids: dict[str, list[str]] = {}
    for cid, (pref_ppfs, dds_base) in CHARACTER_PORTRAIT_SOURCES.items():
        base_low = dds_base.lower()
        target = cache_dir / f"{cid}.png"
        if not force and target.is_file():
            out[cid] = target
            continue
        base_to_cids.setdefault(base_low, []).append(cid)
        chosen = None
        for ppf_name in pref_ppfs:
            if ppf_name.lower() in ppf_map:
                chosen = ppf_name.lower()
                break
        if chosen:
            ppf_to_bases.setdefault(chosen, set()).add(base_low)

    extracted_pngs: dict[str, bytes] = {}
    for ppf_low, bases in ppf_to_bases.items():
        pending = {b for b in bases if b not in extracted_pngs}
        if not pending:
            continue
        try:
            raw = ppf_map[ppf_low].read_bytes()
        except OSError:
            continue
        found = _extract_head_dds_from_ppf(raw, pending)
        extracted_pngs.update(found)

    # Write decoded PNGs atomically
    for base_low, png_bytes in extracted_pngs.items():
        for cid in base_to_cids.get(base_low, []):
            dst = cache_dir / f"{cid}.png"
            tmp = cache_dir / f".{cid}.png.tmp"
            try:
                tmp.write_bytes(png_bytes)
                os.replace(tmp, dst)
                out[cid] = dst
            except OSError:
                try:
                    tmp.unlink(missing_ok=True)
                except OSError:
                    pass

    if len(out) >= 40:
        try:
            marker.write_text(f"extracted={len(out)}\n", encoding="utf-8")
        except OSError:
            pass
    return out
