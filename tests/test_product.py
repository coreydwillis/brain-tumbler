"""One file makes this Brain Tumbler ours, and only our Release workflow makes official builds."""
from __future__ import annotations

import json
import re
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))

import mark_official  # noqa: E402
import sync_product  # noqa: E402


class ProductTests(unittest.TestCase):
    def test_every_file_has_the_values(self) -> None:
        self.assertEqual(sync_product.sync(ROOT, check=True), [])

    def test_a_copy_changes_one_file(self) -> None:
        with tempfile.TemporaryDirectory() as folder:
            copy = Path(folder)
            for name in {place[0] for place in sync_product.PLACES} | {sync_product.PRODUCT}:
                (copy / name).parent.mkdir(parents=True, exist_ok=True)
                shutil.copy(ROOT / name, copy / name)
            product = copy / sync_product.PRODUCT
            data = json.loads(product.read_text(encoding="utf-8"))
            ours = sync_product.read_product(copy)
            data |= {"game": "sync-test", "server": "sync-test.example.org:27999",
                     "repository": "https://github.com/sync-test/sync-test", "discordApp": "99999999999999999"}
            product.write_text(json.dumps(data), encoding="utf-8")
            names = {place[0] for place in sync_product.PLACES}
            self.assertEqual(set(sync_product.sync(copy, check=True)), names)
            self.assertEqual(set(sync_product.sync(copy)), names)
            self.assertEqual(sync_product.sync(copy, check=True), [])
            for name in names:
                text = (copy / name).read_text(encoding="utf-8")
                for key in ("server", "discordApp"):
                    self.assertNotIn(ours[key], text, name)
                self.assertNotIn(f"githubusercontent.com/{ours['repository']}/main/deploy", text, name)

    def test_mistakes_are_refused(self) -> None:
        good = json.loads((ROOT / sync_product.PRODUCT).read_text(encoding="utf-8"))
        with tempfile.TemporaryDirectory() as folder:
            product = Path(folder) / sync_product.PRODUCT
            product.parent.mkdir(parents=True)
            for key, value in (("game", "My Game"), ("game", None), ("server", "play.example.org"),
                               ("repository", "https://example.org/a/b"), ("discordApp", "")):
                product.write_text(json.dumps(good | {key: value}), encoding="utf-8")
                with self.assertRaises(SystemExit):
                    sync_product.read_product(Path(folder))

    def test_the_port_is_a_real_one(self) -> None:
        good = json.loads((ROOT / sync_product.PRODUCT).read_text(encoding="utf-8"))
        with tempfile.TemporaryDirectory() as folder:
            product = Path(folder) / sync_product.PRODUCT
            product.parent.mkdir(parents=True)
            for server in ("host:1", "host:65535"):
                product.write_text(json.dumps(good | {"server": server}), encoding="utf-8")
                self.assertEqual(sync_product.read_product(Path(folder))["server"], server)
            for server in ("host:0", "host:65536", "host:99999"):
                product.write_text(json.dumps(good | {"server": server}), encoding="utf-8")
                with self.assertRaisesRegex(SystemExit, "1 to 65535"):
                    sync_product.read_product(Path(folder))

    def test_our_list_is_the_one_that_is_kept(self) -> None:
        values = sync_product.read_product(ROOT)
        if values["repository"] != mark_official.HOME:
            self.skipTest("a copy of Brain Tumbler")
        text = (ROOT / "src/net/public_listing.h").read_text(encoding="utf-8")
        found = dict(re.findall(r"home_(game|server|port) = \"?([^\";]+)\"?;", text))
        self.assertEqual(found, {"game": values["game"], "server": values["server"].split(":")[0],
                                 "port": values["server"].split(":")[1]})

    def test_only_our_release_tags_are_official(self) -> None:
        home = mark_official.HOME
        self.assertTrue(mark_official.is_official(home, "refs/tags/v2.2.0"))
        for repository, ref in ((home, "refs/heads/main"), (home, "refs/pull/1/merge"), (home, ""),
                                ("someone/brain-tumbler", "refs/tags/v2.2.0"), ("", "refs/tags/v2.2.0")):
            self.assertFalse(mark_official.is_official(repository, ref), (repository, ref))

    def test_a_release_runs_on_its_own_tag(self) -> None:
        mark_official.check_tag("refs/tags/v2.2.0", "v2.2.0")
        mark_official.check_tag("refs/heads/main", "")  # not the Release workflow
        for ref in ("refs/heads/main", "refs/tags/v2.1.0", "refs/heads/v2.2.0", ""):
            with self.assertRaises(SystemExit):
                mark_official.check_tag(ref, "v2.2.0")
        release = (ROOT / ".github/workflows/release.yml").read_text(encoding="utf-8")
        self.assertEqual(release.count("RELEASE_TAG: ${{ github.event.inputs.tag || github.ref_name }}"), 3)

    def test_the_mark_is_never_committed(self) -> None:
        self.assertIn("/src/official_build.h", (ROOT / ".gitignore").read_text(encoding="utf-8").splitlines())
        release = (ROOT / ".github/workflows/release.yml").read_text(encoding="utf-8")
        # Linux, Windows and Mac: once before the build and once after it. Only the first gets the secret.
        self.assertEqual(release.count("scripts/mark_official.py\n"), 3)
        self.assertEqual(release.count("scripts/mark_official.py --done"), 3)
        self.assertEqual(release.count("PSYNET_RELEASE_KEY"), 2 * 3)
        self.assertNotIn("actions/cache", release)  # a cache of a release build could be read by a pull request
        for workflow in (ROOT / ".github/workflows").glob("*.yml"):
            if workflow.name != "release.yml":
                text = workflow.read_text(encoding="utf-8")
                self.assertNotIn("mark_official", text, workflow.name)
                self.assertNotIn("PSYNET_RELEASE_KEY", text, workflow.name)

    def test_the_header_of_a_release(self) -> None:
        key = "1:" + "ab" * 32  # made up
        tag = "refs/tags/v2.2.0"
        ours = mark_official.header(mark_official.HOME, tag, key)
        self.assertIn("BRAIN_TUMBLER_OFFICIAL 1", ours)
        self.assertIn(f'"{key}"', ours)
        self.assertNotIn("RELEASE_KEY", mark_official.header(mark_official.HOME, tag, ""))  # before the secret exists
        copy = mark_official.header("someone/game", tag, key)
        self.assertIn("RELEASE_KEY", copy)  # its own key, for its own game
        self.assertNotIn("OFFICIAL", copy)
        self.assertEqual(mark_official.header("someone/game", tag, ""), "")
        self.assertEqual(mark_official.header(mark_official.HOME, "refs/heads/main", key), "")
        for bad in ("ab" * 32, "0:" + "ab" * 32, "1:" + "AB" * 32, key + "0", "1: " + "ab" * 32):
            with self.assertRaises(SystemExit) as error:
                mark_official.header(mark_official.HOME, tag, bad)
            self.assertNotIn("abab", str(error.exception).lower())

    def test_the_key_stays_where_it_belongs(self) -> None:
        made_up = "cd" * 32
        with tempfile.TemporaryDirectory() as name:
            folder = Path(name)
            mark, library, other = folder / "official_build.h", folder / "library", folder / "symbols"

            def finish(in_library: bytes, in_other: bytes) -> None:
                mark.write_text(mark_official.header(mark_official.HOME, "refs/tags/v2.2.0", "1:" + made_up), encoding="ascii")
                library.write_bytes(b"code" + in_library)
                other.write_bytes(b"symbols" + in_other)
                try:
                    mark_official.finish(mark, [library], [other])
                finally:
                    self.assertFalse(mark.exists())

            finish(b"1:" + made_up.encode(), b"")
            with self.assertRaises(SystemExit):
                finish(b"", b"")
            for leak in (made_up.encode(), bytes.fromhex(made_up), made_up.encode("utf-16-le")):
                with self.assertRaises(SystemExit):
                    finish(made_up.encode(), leak)
            mark_official.finish(mark, [folder / "missing"], [])  # a build without a key has nothing to check


if __name__ == "__main__":
    unittest.main()
