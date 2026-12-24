#!/usr/bin/env python3
"""Builds the update source for the Linux app: a signed Flatpak repository and the files that add it.

    python3 scripts/flatpak_repo.py <out> --releases               # from this repository's releases
    python3 scripts/flatpak_repo.py <out> --stable a.flatpak --test b.flatpak

The website serves <out> as /flatpak. Flatpak, Bazaar and other app stores update from it, and so does
Update Now in the app. It has two branches: stable is the newest official release, and beta is the newest
release of any kind. It's built again from the releases each time, and the same release always gives the
same commit, so nobody is offered an update to what they already have.

Needs flatpak, ostree, gpg, and the private key in FLATPAK_GPG_KEY. --releases needs gh.
"""

from __future__ import annotations

import argparse
import base64
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APP = "psychonauts-launcher/psychonauts_launcher"
SITE = "https://coreydwillis.github.io/brain-tumbler"
FLATHUB = "https://dl.flathub.org/repo/flathub.flatpakrepo"
REMOTE = "brain-tumbler"

sys.path.insert(0, str(ROOT / APP / ".."))
from psychonauts_launcher import APP_ID, APP_NAME  # noqa: E402
from psychonauts_launcher.core.updater import parse_semver_tuple  # noqa: E402


def run(*args: str, **kwargs) -> str:
    return subprocess.run(args, check=True, stdout=subprocess.PIPE, text=True, **kwargs).stdout


def pick_releases(releases: list[dict]) -> dict[str, dict]:
    """The Flatpak of the newest official release, and of the newest release of any kind."""
    picked: dict[str, dict] = {}
    for rel in sorted(releases, key=lambda r: parse_semver_tuple(r["tag_name"])):
        files = [a for a in rel["assets"] if re.fullmatch(r"Brain_Tumbler_.+_Linux\.flatpak", a["name"])]
        if rel["draft"] or not files:
            continue
        found = {"version": rel["tag_name"].lstrip("v"), "url": files[0]["browser_download_url"], "digest": files[0]["digest"]}
        picked["beta"] = found
        if not rel["prerelease"]:
            picked["stable"] = found
    return picked


def download(found: dict, folder: Path) -> Path:
    path = folder / f"{found['version']}.flatpak"
    if not path.exists():
        subprocess.run(["curl", "-fsSL", "--retry", "3", "-o", str(path), found["url"]], check=True)
    if found["digest"] != "sha256:" + hashlib.sha256(path.read_bytes()).hexdigest():
        raise SystemExit(f"{found['url']} doesn't match GitHub's checksum")
    return path


def import_key(armored: str) -> str:
    run("gpg", "--batch", "--quiet", "--import", input=armored)
    keys = [line.split(":")[9] for line in run("gpg", "--batch", "--list-secret-keys", "--with-colons").splitlines() if line.startswith("fpr:")]
    if not keys:
        raise SystemExit("FLATPAK_GPG_KEY has no private key in it")
    return keys[0]


def build(out: Path, bundles: dict[str, Path], site: str, deltas: bool = True) -> list[str]:
    """Returns the branches that were made. A bundle with an app ID from before a rename is left out."""
    key = import_key(os.environ["FLATPAK_GPG_KEY"])
    public = subprocess.run(["gpg", "--batch", "--export", key], check=True, stdout=subprocess.PIPE).stdout
    encoded = base64.b64encode(public).decode()
    repo = out / "repo"
    made = []
    with tempfile.TemporaryDirectory() as tmp:
        for branch, bundle in bundles.items():
            source = Path(tmp) / branch
            for path in (source, repo):
                if not path.exists():
                    path.mkdir(parents=True)
                    run("ostree", "init", "--mode=archive-z2", f"--repo={path}")
            run("flatpak", "build-import-bundle", "--no-update-summary", str(source), str(bundle))
            ref = f"app/{APP_ID}/x86_64/stable"
            if ref not in run("ostree", "refs", f"--repo={source}").split():
                print(f"Leaving out {bundle.name}: it isn't {ref}")
                continue
            # The file from the releases page and the stable branch are the same commit, so installing either
            # one gives the other's updates. beta has to be a commit of its own, named after its branch.
            if branch == "stable":
                run("ostree", f"--repo={repo}", "pull-local", str(source), ref)
                run("ostree", f"--repo={repo}", "gpg-sign", ref, key)
            else:
                run("flatpak", "build-commit-from", "--no-update-summary", f"--gpg-sign={key}", f"--src-repo={source}",
                    f"--src-ref={ref}", str(repo), f"app/{APP_ID}/x86_64/{branch}")
            made.append(branch)
    if not made:
        return made
    run("flatpak", "build-update-repo", f"--gpg-sign={key}", f"--title={APP_NAME}", f"--homepage={site}/",
        "--default-branch=stable", *(["--generate-static-deltas"] if deltas else []), str(repo))
    common = f"Url={site}/flatpak/repo/\nHomepage={site}/\nGPGKey={encoded}\n"
    for branch in made:
        name = REMOTE if branch == "stable" else f"{REMOTE}-test"
        title = APP_NAME if branch == "stable" else f"{APP_NAME} (test versions)"
        (out / f"{name}.flatpakref").write_text(
            f"[Flatpak Ref]\nName={APP_ID}\nBranch={branch}\nTitle={title}\nIsRuntime=false\n"
            f"SuggestRemoteName={REMOTE}\nRuntimeRepo={FLATHUB}\n{common}", encoding="utf-8")
    (out / f"{REMOTE}.flatpakrepo").write_text(
        f"[Flatpak Repo]\nTitle={APP_NAME}\nComment=Launcher and multiplayer for Psychonauts\nDefaultBranch=stable\n"
        f"Icon={site}/assets/icon-256.png\n{common}", encoding="utf-8")
    return made


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("out", type=Path)
    parser.add_argument("--releases", action="store_true")
    parser.add_argument("--stable", type=Path)
    parser.add_argument("--test", type=Path)
    parser.add_argument("--site", default=SITE)
    parser.add_argument("--no-deltas", action="store_true", help="skip the single-download copies, which are slow to make")
    parser.add_argument("--data", type=Path, help="write the versions here, for the website")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp, tempfile.TemporaryDirectory() as keyring:
        os.environ["GNUPGHOME"] = keyring  # Only the given key is in it, so no other key can sign
        versions: dict[str, str] = {}
        bundles = {k: v for k, v in (("stable", args.stable), ("beta", args.test)) if v}
        if args.releases:
            repo = os.environ.get("GITHUB_REPOSITORY", "coreydwillis/brain-tumbler")
            picked = pick_releases(json.loads(run("gh", "api", f"repos/{repo}/releases?per_page=100")))
            versions = {branch: found["version"] for branch, found in picked.items()}
            bundles = {branch: download(found, Path(tmp)) for branch, found in picked.items()}
        made = build(args.out, bundles, args.site, not args.no_deltas)
    print("Branches:", ", ".join(f"{b} {versions.get(b, '')}".strip() for b in made) or "none")
    if args.data:
        args.data.parent.mkdir(parents=True, exist_ok=True)
        args.data.write_text(json.dumps({b: versions.get(b, "") for b in made}), encoding="utf-8")


if __name__ == "__main__":
    main()
