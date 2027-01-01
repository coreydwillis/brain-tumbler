"""Print an emote review sheet using a locally installed game.

Usage: python scripts/audit_emotes.py --game "path/to/Psychonauts" [--character dogen]
The TSV includes local English subtitle text for review. Keep the output private.
Animation and voice selections mirror CharacterRegistry; playback still needs a game check.
"""
import argparse
import csv
from pathlib import Path
import re
import struct
import sys

from game_files import Game

ROOT = Path(__file__).resolve().parents[1]
EMOTES = ("Wave", "Cheer", "Dance", "Taunt", "Laugh", "Help", "Follow", "GG")
QUOTED = r'"([^"]*)"'


def table(source, name):
    section = source.split("inline constexpr " + name, 1)[1].split("\n};", 1)[0]
    return [(key, re.findall(QUOTED, slots)) for key, slots in
            re.findall(r'\{"([^"]+)", \{([^}]*)\}\}', section)]


def registry(source):
    result = []
    for entry in re.split(r"\{CharacterId::\w+,", source)[1:]:
        head = re.match(r'((?:\s*"[^"]*",){12})\s*(true|false)\s*,', entry)
        if not head:
            continue
        fields = re.findall(QUOTED, head.group(1))
        rest = re.match(r'\s*[^,]+,[^,]+,[^,]+,(.*)', entry[head.end():], re.S)
        sounds = re.findall(QUOTED, rest.group(1))[:9]
        result.append((fields[0], fields[5], fields[10], head.group(2) == "true", sounds[7]))
    return result


def localized_lines(folder):
    lines = {}
    for path in folder.glob("*.lub"):
        data = path.read_bytes()
        for match in re.finditer(rb"([A-Z]{4}\d{3}[A-Z]{2})\x00", data):
            pos = match.end()
            if pos + 4 > len(data):
                continue
            size = struct.unpack_from("<I", data, pos)[0]
            if 0 < size <= 500 and pos + 4 + size <= len(data) and data[pos + 3 + size] == 0:
                value = data[pos + 4:pos + 3 + size].decode("latin1")
                # Some entries alias another cue instead of containing subtitle text.
                if not re.fullmatch(r"[A-Z]{4}\d{3}[A-Z]{2}", value):
                    lines[match.group(1).decode()] = value
    return lines


def native_lengths(tables, package):
    """Compare explicit native timeout overrides with the installed animation headers."""
    section = tables.split("// Native .jan lengths", 1)[1].split("// End native length overrides.", 1)[0]
    failures = []
    for path, expected in re.findall(r'if \(anim == "([^"]+)"\) return (\d+);', section):
        if path not in package.files:
            failures.append((path, "missing from package"))
            continue
        data = package.read(path)
        if len(data) < 18 or data[:4] != b"XAJP" or struct.unpack_from("<I", data, 4)[0] != 201:
            failures.append((path, "unsupported header"))
        elif struct.unpack_from("<H", data, 10)[0] != int(expected):
            failures.append((path, "frame count differs"))
    return failures


def selections(registry_source, tables):
    anim = table(tables, "EmoteAnimRow kEmoteAnimRows")
    cues_section = tables.split("inline constexpr EmoteCueRow kEmoteCueRows", 1)[1].split("\n};", 1)[0]
    cues = {key: re.findall(QUOTED, slots) for key, slots in
            re.findall(r'\{"(\w\w)", \{([^}]*)\}\}', cues_section)}
    sounds_section = tables.split("inline constexpr EmoteSoundRow kEmoteSoundRows", 1)[1].split("\n};", 1)[0]
    sounds = {key: (bank, re.findall(QUOTED, slots)) for key, bank, slots in
              re.findall(r'\{"(\w+)", "([\w|]*)", \{([^}]*)\}\}', sounds_section)}
    shared = re.findall(QUOTED, re.search(r"kSharedEmoteSounds\[8\] = \{([^}]*)\}", tables).group(1))
    for name, move, emote, raz, first_sound in registry(registry_source):
        for slot, label in enumerate(EMOTES):
            rig = "anims/dartnew/" if raz else move
            if slot == 2 and emote.startswith("anims/campkids/dance"):
                animation = emote
            else:
                animation = next((values[slot] for start in (emote, rig)
                                  for prefix, values in anim if start.startswith(prefix) and values[slot]),
                                 emote or "")
            cue, origin = "", "shared sound"
            if name in sounds and sounds[name][1][slot]:
                bank, values = sounds[name]
                cue = values[slot] + ("@" + bank if bank else "")
                origin = "character sound"
            else:
                speaker = first_sound.split("|")[0]
                if re.fullmatch(r"[A-Z]{4}\d{3}[A-Z]{2}", speaker):
                    values = cues.get(speaker[-2:], [""] * 8)
                    cue = values[slot] or (values[1] if slot == 7 else "")
                    if cue:
                        origin = "speaker cue"
            cue = cue or shared[slot]
            yield name, label, animation, cue, origin


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--game", required=True, type=Path)
    parser.add_argument("--character", help="Character's short name")
    parser.add_argument("--check", action="store_true", help="Check bank membership without printing dialogue")
    parser.add_argument("--check-lengths", action="store_true", help="Check native emote timeout overrides against the local package")
    args = parser.parse_args()
    game = Game(args.game)
    if args.check_lengths:
        tables = (ROOT / "src/mods/emote_tables.h").read_text(encoding="utf-8")
        failures = native_lengths(tables, game.package())
        for path, reason in failures:
            print(f"{path}: {reason}")
        print(f"{len(failures)} native timeout mismatches")
        return int(bool(failures))
    folder = game.resources / "Localization/English"
    if not folder.is_dir():
        parser.error("the game must contain WorkResource/Localization/English")
    lines = localized_lines(folder)
    banks = game.cues()
    mods = ROOT / "src/mods"
    cache = (mods / "character_asset_cache.h").read_text(encoding="utf-8")
    donors = {out: motion for _, _, motion, out in
              re.findall(r'\{"(anims/[^"]+)",\s*"(anims/[^"]+)",\s*"(anims/[^"]+)",\s*"(anims/[^"]+)"\}', cache)}
    rows = list(selections((mods / "character_registry.h").read_text(encoding="utf-8"),
                           (mods / "emote_tables.h").read_text(encoding="utf-8")))
    if args.character:
        rows = [r for r in rows if r[0] == args.character.lower()]
        if not rows:
            parser.error("unknown character")
    out = csv.writer(sys.stdout, dialect="excel-tab", lineterminator="\n")
    if not args.check:
        out.writerow(("character", "emote", "animation", "cue", "bank", "selection",
                      "bank_verified", "english_text", "borrowed_from", "checked_in_game"))
    failures = 0
    for name, label, animation, selection, origin in rows:
        cue, _, bank = selection.partition("@")
        candidates = set(bank.split("|")) if bank else {"commonfx"}
        if bank.startswith("commonmental"):
            candidates = {"commonfx"}
        verified = any(cue in banks.get(candidate, ()) for candidate in candidates)
        failures += not verified
        if not args.check:
            out.writerow((name, label, animation, cue, bank, origin, verified, lines.get(cue, ""),
                          donors.get(animation, ""), ""))
    if args.check:
        print(f"{len(rows)} selections checked, {failures} missing bank entries")
        return int(failures != 0)
    return 0


if __name__ == "__main__":
    # Keep TSV output usable on Windows consoles and redirected files.
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
