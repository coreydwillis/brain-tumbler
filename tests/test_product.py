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

    def test_the_mark_is_never_committed(self) -> None:
        self.assertIn("/src/official_build.h", (ROOT / ".gitignore").read_text(encoding="utf-8").splitlines())
        release = (ROOT / ".github/workflows/release.yml").read_text(encoding="utf-8")
        self.assertEqual(release.count("scripts/mark_official.py"), 3)  # Linux, Windows and Mac
        for workflow in (ROOT / ".github/workflows").glob("*.yml"):
            if workflow.name != "release.yml":
                self.assertNotIn("mark_official", workflow.read_text(encoding="utf-8"), workflow.name)


if __name__ == "__main__":
    unittest.main()
