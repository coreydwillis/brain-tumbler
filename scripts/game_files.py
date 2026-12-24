"""Look inside your own installed copy of Psychonauts. Reads only; never changes the game.

  python scripts/game_files.py list dartnew/dance    Files whose path contains this text
  python scripts/game_files.py extract PATH FOLDER   Copy one packed file out (don't commit it)
  python scripts/game_files.py scripts Dart          Script classes, their methods and levels
  python scripts/game_files.py names Dart            Every name and text a script uses
  python scripts/game_files.py functions LoadAnim    Functions the Windows game gives its scripts
  python scripts/game_files.py reference             Rebuild docs/game-reference

Set the game folder with --game, or PSYCHONAUTS_DIR. File formats: docs/game-files.md
"""
import argparse
import collections
import hashlib
import os
from pathlib import Path
import re
import struct
import sys

DEFAULT_FOLDERS = (
    "C:/Program Files (x86)/GOG Galaxy/Games/Psychonauts",
    "C:/Program Files (x86)/Steam/steamapps/common/Psychonauts",
    "~/GOG Games/Psychonauts/game",
    "~/.local/share/Steam/steamapps/common/Psychonauts",
)


def text_at(data, offset):
    return data[offset : data.index(b"\0", offset)].decode("latin1")


class Package:
    """Psychonautsdata2.pkg: the loose files, such as animations, textures and shaders."""

    def __init__(self, path):
        self.path = path
        with open(path, "rb") as f:
            _, _, end, count, _, folders, names_at, ext_at = struct.unpack("<8I", f.read(512)[:32])
            records = f.read(count * 16)
            nodes = f.read(folders * 12)
            names = f.read(ext_at - names_at)
            extensions = f.read(end - ext_at)
        files = []
        for i in range(count):
            _, ext, _, name, offset, size = struct.unpack_from("<BHBIII", records, i * 16)
            files.append((text_at(names, name) + "." + text_at(extensions, ext), offset, size))
        # Folders are a search tree of letters: less, greater, next letter, first file, end file
        tree = [struct.unpack_from("<BxHHHHH", nodes, i * 12) for i in range(folders)]
        linked = {x for n in tree for x in n[1:3]} | {n[3] for n in tree if n[4] == n[5]}
        self.files = {}
        todo, seen = [(0, "")], set()
        while todo:
            i, prefix = todo.pop()
            if i in seen or i >= folders:
                continue
            seen.add(i)
            letter, less, greater, after, first, stop = tree[i]
            todo += [(x, prefix) for x in (less, greater) if x]
            folder = prefix + chr(letter)
            if after and (first == stop or after not in linked):
                todo.append((after, folder))
            for k in range(first, stop):
                self.files[(folder.rstrip("/") + "/" + files[k][0]).lower()] = files[k][1:]

    def read(self, name):
        offset, size = self.files[name]
        with open(self.path, "rb") as f:
            f.seek(offset)
            return f.read(size)


def joint_key(name):
    """A joint's name the way skeletons are compared: 'Hip|ROOTJ_1' becomes 'rootj'."""
    return re.sub(r"_\d*$", "", name.rsplit("|", 1)[-1].lower())


def animation_skeleton(jan):
    """Every joint name of a .jan file in order, or None. Layout: docs/game-files.md."""
    version = struct.unpack_from("<I", jan, 4)[0] if jan[:4] == b"XAJP" else 0
    if version not in (200, 201):
        return None
    old = version == 200
    names = []

    def joint(at):
        size = struct.unpack_from("<I", jan, at)[0]
        names.append(jan[at + 4 : at + 4 + size].rstrip(b"\0").decode("ascii"))
        at += 4 + size
        tracks = struct.unpack_from("<H", jan, at)[0]
        at += 2
        for _ in range(tracks):
            kind, keys = struct.unpack_from("<HH", jan, at)
            value = {0: 12, 1: 16, 2: 12, 3: 8 if old else 6}[kind]
            at += 4 + (value if old and not keys else keys * (value + (4 if old else 2)))
        children = struct.unpack_from("<H", jan, at)[0]
        at += 2
        for _ in range(children):
            at = joint(at)
        return at

    try:
        joint(0x50 if old else 18)
    except (KeyError, UnicodeDecodeError, struct.error):
        return None
    return tuple(map(joint_key, names))


def model_skeleton(plb):
    """Every joint name of the first skeleton in a .plb model in order, or None."""

    def joint(at, names, count):
        """Reads one joint and its children into names, and returns where they end."""
        size = struct.unpack_from("<I", plb, at + 2)[0]
        name = plb[at + 6 : at + 6 + size]
        if not 1 < size <= 64 or not re.fullmatch(rb"[\x20-\x7e]+\0", name):
            raise ValueError
        at += 6 + size + 26
        children = struct.unpack_from("<I", plb, at)[0]
        names.append(name[:-1].decode("latin1"))
        if len(names) + children > count:
            raise ValueError
        at += 4
        for _ in range(children):
            at = joint(at, names, count)
        return at

    for m in re.finditer(rb"(?=([\x01-\x40])\0\0\0([A-Za-z][\x20-\x7e]{2,60})\0)", plb):
        size = m.group(1)[0]
        if size != len(m.group(2)) + 1:
            continue
        at = m.start() + 4 + size
        try:
            count = struct.unpack_from("<I", plb, at)[0]
            names = []
            if 1 <= count <= 400:
                joint(at + 4, names, count)
        except (ValueError, struct.error):
            continue
        if names and len(names) == count:
            return tuple(map(joint_key, names))
    return None


class LuaChunk:
    """A compiled Lua 4.0 script: its names, and the functions it defines."""

    PUSHSTRING, GETGLOBAL, SETGLOBAL, SETTABLE, CLOSURE = 7, 12, 19, 20, 48

    def __init__(self, data, start):
        self.data, self.at = data, start + 17  # after the header and its test number
        self.names = set()
        self.functions = {}
        self.main = self._function()

    def _int(self):
        self.at += 4
        return struct.unpack_from("<I", self.data, self.at - 4)[0]

    def _text(self):
        size = self._int()
        self.at += size
        return self.data[self.at - size : self.at - 1].decode("latin1") if size else ""

    def _skip_numbers(self):
        count = self._int()
        self.at += 4 * count

    def _function(self):
        self._text(), self._int()
        arguments = self._int()
        self.at += 1
        self._int()
        for _ in range(self._int()):
            self._text(), self._int(), self._int()
        self._skip_numbers()
        strings = [self._text() for _ in range(self._int())]
        self.names.update(strings)
        self._skip_numbers()
        nested = [self._function() for _ in range(self._int())]
        size = self._int()
        code = struct.unpack_from(f"<{size}H", self.data, self.at)  # 6 bits of opcode, 10 of argument
        self.at += 2 * size
        for i, word in enumerate(code[:-1]):
            if word & 63 != self.CLOSURE:
                continue
            count = nested[word >> 11]
            after = code[i + 1]
            if after & 63 == self.SETGLOBAL:
                self.functions[strings[after >> 6]] = count
            elif after & 63 == self.SETTABLE and code[i - 1] & 63 == self.PUSHSTRING:
                self.functions[":" + strings[code[i - 1] >> 6]] = count
        return arguments


class Game:
    def __init__(self, folder):
        self.folder = Path(folder)
        self.resources = self.folder / "WorkResource"

    def package(self):
        return Package(next(self.folder.glob("[Pp]sychonautsdata2.pkg")))

    def packs(self, ending):
        return sorted(p for p in (self.resources / "PCLevelPackFiles").iterdir() if p.suffix.lower() == ending)

    def scripts(self):
        """Yields (class name, pack, LuaChunk) for every script in common.lpf and the level packs."""
        common = self.resources / "Scripts/packfile/common.lpf"
        for pack in [common, *self.packs(".ppf")]:
            data = pack.read_bytes()
            for m in re.finditer(rb"\x1bLua@", data):
                # u16 length, name, NUL, u32 size, then the script
                end = m.start() - 5
                begin = end
                while begin > 2 and 32 < data[begin - 1] < 127:
                    begin -= 1
                yield data[begin:end].decode("latin1"), pack.stem.upper(), LuaChunk(data, m.start())

    def packed_paths(self, pack_ending, file_ending):
        """Maps each path found inside the level packs to the levels that have it."""
        found = collections.defaultdict(set)
        for pack in self.packs(pack_ending):
            data = pack.read_bytes()
            for m in re.finditer(re.escape(file_ending.encode()), data, re.I):
                path = re.search(rb"[\w][\w .\-\\/]*$", data[max(0, m.start() - 160) : m.start()])
                if path and re.search(rb"[\\/]", path.group()):
                    name = re.sub(r"[\\/]+", "/", path.group().decode("latin1").lower())
                    found[name.removeprefix("workresource/") + file_ending].add(pack.stem.upper())
        return found

    def character_models(self):
        """Yields (path, contents) of every model in the characters folder."""
        seen = set()
        for pack in self.packs(".ppf"):
            data = pack.read_bytes()
            for m in re.finditer(rb"(?i)(characters[\\/][\w.\-\\/ ]+\.plb)\0..(....)CYSP", data, re.S):
                path = re.sub(r"[\\/]+", "/", m.group(1).decode("latin1").lower())
                if path not in seen:
                    seen.add(path)
                    yield path, data[m.end() - 4 : m.end() - 4 + struct.unpack("<I", m.group(2))[0]]

    def cues(self):
        """Maps each sound cue file to the cue names in it."""
        result = {}
        for f in sorted((self.resources / "Sounds").glob("*.icb")):
            names = re.findall(rb"(?:[\x21-\x7e]\0){3,}", f.read_bytes())
            result[f.stem.lower()] = sorted({n.decode("utf-16-le") for n in names if b"." not in n} - {"XACT"})
        return result


# Shared helpers in the Windows game, by address, and what each reads from or returns to a script.
ARGUMENTS = {0x5B0230: "number", 0x5B02B0: "string", 0x5B01B0: "entity", 0x5B01E0: "entity", 0x5AF950: "entity",
             0x5AFFF0: "entity", 0x5B0330: "color", 0x597D60: "sound", 0x5B06A0: "texture", 0x6AF3D0: "handle"}
RESULTS = {0x6AF600: "number", 0x6AF650: "number", 0x6AF6A0: "number", 0x6AF7B0: "string", 0x6AF700: "handle",
           0x6AF5C0: "nil", 0x5B04E0: "x, y, z", 0x5B05F0: "entity", 0x6AFB00: "table"}


def game_functions(exe):
    """Maps each function the game registers for scripts to (min, max, argument types, results)."""
    data = exe.read_bytes()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    sections, optional = struct.unpack_from("<H12xH", data, pe + 6)
    base = struct.unpack_from("<I", data, pe + 52)[0]
    layout = [struct.unpack_from("<4I", data, pe + 24 + optional + 40 * i + 8) for i in range(sections)]

    def offset(address):
        for size, start, raw_size, raw in layout:
            if start <= address - base < start + min(size, raw_size):
                return raw + address - base - start
        return None

    def address(at):
        for _, start, raw_size, raw in layout:
            if raw <= at < raw + raw_size:
                return base + start + at - raw

    def body(function):
        at = offset(function)
        end = data.find(b"\xcc\xcc\xcc", at)
        return at, data[at : min(end, at + 6000)]

    def calls(function):
        at, code = body(function)
        for m in re.finditer(rb"\xe8(....)", code, re.S):
            yield m.start(), (address(at + m.end()) + struct.unpack("<i", m.group(1))[0]) & 0xFFFFFFFF

    functions = {}
    for m in re.finditer(rb"\x55\x8b\xec\x68(....)\x68(....)\xb9....\xe8", data, re.S):
        name_at, function = (struct.unpack("<I", x)[0] for x in m.groups())
        name_at = offset(name_at)
        if name_at is None or offset(function) is None:
            continue
        name = data[name_at : data.find(b"\0", name_at)].decode("latin1")
        if not re.fullmatch(r"[A-Za-z_]\w*", name):
            continue
        inner = list(calls(function))
        if len(inner) == 1 and offset(inner[0][1]):  # a wrapper that only switches stacks
            function = inner[0][1]
            inner = list(calls(function))
        _, code = body(function)
        low = high = None
        types = {}
        results = []
        for at, target in inner:
            # Arguments are pushed last to first, ending with the script pointer
            push = re.search(rb"((?:\x6a.)+)\x8b[\x45\x4d\x55]\x08[\x50-\x52]$", code[max(0, at - 14) : at], re.S)
            pushed = list(push.group(1)[1::2]) if push else []
            if target == 0x5AF750 and len(pushed) == 2:  # checks how many arguments were given
                if low is not None:
                    break  # ran on into the next function
                high, low = pushed
            elif target in ARGUMENTS and pushed:
                types.setdefault(pushed[-1], ARGUMENTS[target])
            elif target in RESULTS and RESULTS[target] not in results:
                results.append(RESULTS[target])
        functions[name] = (low, high, types, results)
    return functions


def signature(name, info):
    low, high, types, results = info
    if low is None:
        line = f"{name}(...)"
    else:
        shown = [types.get(i, "value") for i in range(1, min(high, 16) + 1)]
        line = f"{name}({', '.join(t if i < low else f'[{t}]' for i, t in enumerate(shown))}{', ...' if high > 16 else ''})"
    return line + (f" -> {' | '.join(results)}" if results else "")


def levels_text(levels, total):
    if "COMMON" in levels:
        return "always"
    return "every level" if len(levels) >= total else " ".join(sorted(levels))


def write_reference(game, out):
    out.mkdir(parents=True, exist_ok=True)
    total = len([p for p in game.packs(".ppf") if p.stem.lower() != "common"])
    note = "Built by `python scripts/game_files.py reference` from an installed game. Names only, no game content.\n\n"

    def save(name, title, intro, lines):
        (out / name).write_text(f"# {title}\n\n{intro}\n\n{note}" + "\n".join(lines) + "\n", encoding="utf8", newline="\n")
        print(name, len(lines), "lines")

    functions = game_functions(game.folder / "Psychonauts.exe")
    save("functions.md", "Functions the Game Gives Its Scripts",
         f"All {len(functions)} functions registered by the Windows GOG game. Arguments in `[]` are optional. Types come from the "
         "checks in the game's code: `value` means the type wasn't clear, and `(...)` means no argument check was found. "
         "Results list what a function can return. Being listed doesn't mean it has been tried: "
         "[Game Internals](../game-internals.md) lists the ones multiplayer relies on.",
         ["```text", *(signature(n, i) for n, i in sorted(functions.items(), key=lambda x: x[0].lower())), "```"])

    classes = {}
    for name, pack, chunk in game.scripts():
        entry = classes.setdefault(name.lower(), [name, set(), {}])
        entry[1].add(pack)
        entry[2].update(chunk.functions)
    lines = []
    for name, packs, methods in sorted(classes.values(), key=lambda x: x[0].lower()):
        listed = ", ".join(f"{m.lstrip(':')}/{n}" for m, n in sorted(methods.items(), key=lambda x: x[0].lower()))
        lines.append(f"- **{name}** ({levels_text(packs, total)}): {listed}")
    save("scripts.md", "Game Script Classes",
         f"All {len(classes)} script classes, where each one is loaded, and the functions it defines. `name/2` takes two arguments, "
         "and the first is usually the object itself.", lines)

    for file, title, ending, pattern in (
        ("animations.md", "Animations", ".apf", ".jan"),
        ("models.md", "Models", ".ppf", ".plb"),
    ):
        folders = collections.defaultdict(list)
        for path, packs in sorted(game.packed_paths(ending, pattern).items()):
            folder, _, leaf = path.rpartition("/")
            folders[folder].append((leaf.rsplit(".", 1)[0], levels_text(packs, total)))
        lines = []
        for folder, files in folders.items():
            by_level = collections.defaultdict(list)
            for leaf, where in files:
                by_level[where].append(leaf)
            lines.append(f"\n## `{folder}/`\n")
            lines += [f"- {where}: {', '.join(leaves)}" for where, leaves in sorted(by_level.items())]
        save(file, title, f"What each level's `{ending}` pack contains. A file that isn't in the current level's pack, "
             "or marked `always`, can't be loaded there unless multiplayer has put it on disk first."
             + (" A path can also be listed because a script in the pack mentions it, so check for `LoadMesh` returning nil." if ending == ".ppf" else ""), lines)

    package = game.package()
    skeletons = collections.defaultdict(lambda: ([], collections.defaultdict(list)))
    for path, plb in game.character_models():
        if fit := model_skeleton(plb):
            skeletons[fit][0].append(path)
    for path in package.files:
        if path.startswith("anims/") and path.endswith(".jan") and (fit := animation_skeleton(package.read(path))):
            folder, _, leaf = path.rpartition("/")
            skeletons[fit][1][folder].append(leaf[:-4])
    lines = []
    for joints, (models, folders) in sorted(skeletons.items(), key=lambda s: (len(s[0]), s[0][0], s[0][-1], s[0])):
        order = hashlib.sha256("\n".join(joints).encode()).hexdigest()[:8]
        lines.append(f"\n## {len(joints)} from `{joints[0]}` to `{joints[-1]}`, order `{order}`\n")
        lines += [f"- Model `{m}`" for m in sorted(models)]
        lines += [f"- `{folder}/`: {', '.join(sorted(leaves))}" for folder, leaves in sorted(folders.items())]
    save("skeletons.md", "Which Animations Fit Which Models",
         "A character can only play an animation made for its own skeleton: the same joints in the same order. "
         "Each heading is one skeleton, as its joint count, first joint and last joint, and a code for the names and order of all of them, with the character models and animations that have it. "
         "Animations listed without a model are usually for part of a body, or for a prop.", lines)

    cues = game.cues()
    voice = re.compile(r"[A-Z]{4}\d{3}[A-Z0-9]{2}\w?(-\w+)?$", re.I)
    save("sounds.md", "Sound Cues",
         "Cue names by `.icb` file, for `PlaySound`. A few entries are wave banks or groups, not cues. Spoken lines are counted, not listed: their names follow "
         "`AAAA000XX`, where `XX` is who speaks.",
         [f"- **{f}** ({sum(bool(voice.match(n)) for n in names)} spoken lines): "
          + ", ".join(n for n in names if not voice.match(n) and not re.search("[-:]", n)) for f, names in cues.items()])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("list", "extract", "scripts", "names", "functions", "reference"))
    parser.add_argument("text", nargs="?", default="")
    parser.add_argument("folder", nargs="?")
    parser.add_argument("--game", default=os.environ.get("PSYCHONAUTS_DIR"))
    args = parser.parse_args()
    found = [p for p in ([args.game] if args.game else DEFAULT_FOLDERS) if (Path(p).expanduser() / "WorkResource").is_dir()]
    if not found:
        sys.exit("Psychonauts wasn't found. Use --game with the folder that has WorkResource in it.")
    game = Game(Path(found[0]).expanduser())
    wanted = args.text.lower().replace("\\", "/")

    if args.command == "list":
        package = game.package()
        for path in sorted(p for p in package.files if wanted in p):
            print(package.files[path][1], path)
        for pack, ending in ((".apf", ".jan"), (".ppf", ".plb")):
            for path, packs in sorted(game.packed_paths(pack, ending).items()):
                if wanted in path:
                    print(path, "in", " ".join(sorted(packs)))
    elif args.command == "extract":
        if not args.folder:
            sys.exit("Give the folder to copy into.")
        target = Path(args.folder) / Path(wanted).name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(game.package().read(wanted))
        print(target)
    elif args.command in ("scripts", "names"):
        seen = set()
        for name, pack, chunk in game.scripts():
            if args.command == "scripts" and wanted in name.lower():
                print(f"{pack}: {name}:", ", ".join(f"{m}/{n}" for m, n in sorted(chunk.functions.items())))
            elif args.command == "names" and wanted == name.lower() and name not in seen:
                seen.add(name)
                print("\n".join(sorted(chunk.names)))
    elif args.command == "functions":
        for name, info in sorted(game_functions(game.folder / "Psychonauts.exe").items()):
            if wanted in name.lower():
                print(signature(name, info))
    else:
        write_reference(game, Path(__file__).resolve().parents[1] / "docs/game-reference")


if __name__ == "__main__":
    main()
