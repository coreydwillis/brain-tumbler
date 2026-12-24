import importlib.util
import unittest
from pathlib import Path

spec = importlib.util.spec_from_file_location("flatpak_repo", Path(__file__).parents[1] / "scripts/flatpak_repo.py")
flatpak_repo = importlib.util.module_from_spec(spec)
spec.loader.exec_module(flatpak_repo)


def release(version: str, *, test: bool = False, draft: bool = False, name: str = "Brain_Tumbler_{}_Linux.flatpak") -> dict:
    files = [{"name": n, "browser_download_url": n, "digest": "sha256:0"} for n in ("notes.txt", name.format(version))]
    return {"tag_name": f"v{version}", "prerelease": test, "draft": draft, "assets": files}


class TestFlatpakRepo(unittest.TestCase):
    def pick(self, *releases: dict) -> dict[str, str]:
        return {branch: found["version"] for branch, found in flatpak_repo.pick_releases(list(releases)).items()}

    def test_a_test_version_never_reaches_the_official_branch(self) -> None:
        self.assertEqual(self.pick(release("2.0.10", test=True), release("2.0.9"), release("2.0.4")), {"stable": "2.0.9", "beta": "2.0.10"})
        self.assertEqual(self.pick(release("2.1.0-rc.1", test=True)), {"beta": "2.1.0-rc.1"})

    def test_testers_get_the_official_version_when_its_newer(self) -> None:
        self.assertEqual(self.pick(release("2.1.0"), release("2.1.0-rc.1", test=True)), {"stable": "2.1.0", "beta": "2.1.0"})

    def test_drafts_and_other_apps_are_left_out(self) -> None:
        other = release("9.0.0", name="BrainTumblerMultiplayer_{}_Linux.flatpak")
        self.assertEqual(self.pick(release("3.0.0", draft=True), other, release("2.0.4")), {"stable": "2.0.4", "beta": "2.0.4"})


if __name__ == "__main__":
    unittest.main()
