#!/usr/bin/env python3
"""
Checks each psychonauts-decomp repo in upstream/decomp.lock.json for new commits,
filters changes relevant to multiplayer (engine structs, Lua VM glue, entity/animation/level systems),
and generates a categorized Markdown report for review.

Note: This script only inspects metadata/commit summaries and file paths from
GitHub's API; it never copies GPLv3 source code into multiplayer.
"""

from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import re
import sys
import urllib.error
import urllib.request
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parent.parent
LOCK_PATH = REPO_ROOT / "upstream" / "decomp.lock.json"
MANIFEST_PATH = REPO_ROOT / "upstream" / "sync_manifest.json"
COMPARE_FILE_LIMIT = 300  # GitHub leaves out changed files past this many
SHA_RE = re.compile(r"^[0-9a-f]{40}$")

# Launcher files that pin the coreydwillis/psychonauts-decomp recomp revision.
RECOMP_PIN_TARGETS: tuple[tuple[str, re.Pattern[str]], ...] = (
    (
        "brain-tumbler/brain_tumbler/core/recomp.py",
        re.compile(r'(PINNED_DECOMP_COMMIT\s*=\s*")([0-9a-f]{40})(")'),
    ),
    (
        "brain-tumbler/platforms/macos/Sources/RecompEngine.swift",
        re.compile(r'(static let pinnedDecompCommit\s*=\s*")([0-9a-f]{40})(")'),
    ),
    (
        "platforms/macos/Sources/LauncherCore/RecompEngine.swift",
        re.compile(r'(public static let pinnedDecompCommit\s*=\s*")([0-9a-f]{40})(")'),
    ),
)


def read_recomp_pins(root: Path = REPO_ROOT) -> dict[str, str]:
    """Reads the pinned psychonauts-decomp commit from every launcher target."""
    pins: dict[str, str] = {}
    for rel_path, pattern in RECOMP_PIN_TARGETS:
        text = (root / rel_path).read_text(encoding="utf-8")
        matches = pattern.findall(text)
        if len(matches) != 1:
            raise ValueError(f"Expected 1 pinned decomp commit in {rel_path}, found {len(matches)}")
        pins[rel_path] = matches[0][1]
    return pins


def update_recomp_pins(new_sha: str, root: Path = REPO_ROOT) -> list[str]:
    """Updates all launcher recomp pin constants to new_sha and returns modified paths."""
    if not SHA_RE.match(new_sha):
        raise ValueError(f"Invalid 40-char commit SHA: {new_sha!r}")
    pending: list[tuple[str, Path, str]] = []
    for rel_path, pattern in RECOMP_PIN_TARGETS:
        path = root / rel_path
        text = path.read_text(encoding="utf-8")
        updated, count = pattern.subn(rf"\g<1>{new_sha}\g<3>", text)
        if count != 1:
            raise ValueError(f"Expected 1 pinned decomp commit in {rel_path}, found {count}")
        if updated != text:
            pending.append((rel_path, path, updated))
    for _, path, updated in pending:
        path.write_text(updated, encoding="utf-8")
    return [rel_path for rel_path, _, _ in pending]


def check_recomp_pins(root: Path = REPO_ROOT) -> tuple[bool, str]:
    """Verifies all launcher recomp pins exist and agree on the same commit."""
    pins = read_recomp_pins(root)
    unique = set(pins.values())
    if len(unique) != 1:
        details = ", ".join(f"{path}={sha[:10]}" for path, sha in pins.items())
        return False, f"Launcher recomp pins disagree: {details}"
    sha = next(iter(unique))
    return True, f"All {len(pins)} launcher recomp pins match ({sha[:10]})."


def github_get(url: str) -> Any:
    headers = {
        "Accept": "application/vnd.github+json",
        "User-Agent": "brain-tumbler-multiplayer-decomp-watcher",
    }
    token = os.environ.get("GITHUB_TOKEN")
    if token:
        headers["Authorization"] = f"Bearer {token}"

    req = urllib.request.Request(url, headers=headers)
    with urllib.request.urlopen(req, timeout=20) as resp:
        return json.loads(resp.read().decode("utf-8"))


def changed_files(repo: str, old_sha: str, new_sha: str) -> list[dict[str, Any]]:
    """Lists every file that differs between two commits, without line counts."""
    old, new = (
        {
            item["path"]: item["sha"]
            for item in github_get(f"https://api.github.com/repos/{repo}/git/trees/{sha}?recursive=1")["tree"]
            if item["type"] == "blob"
        }
        for sha in (old_sha, new_sha)
    )
    return [
        {"filename": path, "status": "added" if path not in old else "removed" if path not in new else "modified"}
        for path in sorted(old.keys() | new.keys())
        if old.get(path) != new.get(path)
    ]


def load_json(path: Path) -> dict[str, Any]:
    with path.open("r", encoding="utf-8") as f:
        return json.load(f)


def save_json(path: Path, data: dict[str, Any]) -> None:
    with path.open("w", encoding="utf-8") as f:
        json.dump(data, f, indent=2)
        f.write("\n")


def matches_watch_paths(filename: str, watch_paths: list[str]) -> bool:
    return any(filename.startswith(prefix) or filename == prefix for prefix in watch_paths)


def matching_keywords(text: str, keywords: list[str]) -> list[str]:
    lower = text.lower()
    return [kw for kw in keywords if kw.lower() in lower]


def check_repo(
    entry: dict[str, Any], watch_paths: list[str], keywords: list[str], now_utc: str, seen: set[str]
) -> tuple[str, list[str], bool]:
    """Returns a repo's latest commit, report lines (empty if unchanged), and whether `recomp/` changed.

    Commits in `seen` were reported for another repo earlier in this run, so they aren't repeated.
    """
    repo = entry["repo"]
    branch = entry.get("branch", "main")
    pinned_sha = entry.get("pinned_sha", "")

    branch_info = github_get(f"https://api.github.com/repos/{repo}/branches/{branch}")
    latest_sha: str = branch_info["commit"]["sha"]

    if pinned_sha == latest_sha and pinned_sha != "":
        print(f"Up to date with {repo}@{latest_sha[:10]}.")
        return latest_sha, [], False

    lines: list[str] = [
        f"# Upstream Decomp Sync Report (`{repo}`)",
        "",
        f"- **Previous SHA:** `{pinned_sha[:10] if pinned_sha else 'none (initial sync)'}`",
        f"- **Latest SHA:** `{latest_sha[:10]}` (`{branch}`)",
        f"- **Checked (UTC):** `{now_utc}`",
        "",
        "> **Reminder (MIT Clean-Room Policy):** Do not copy-paste GPLv3 C++ source files from `psychonauts-decomp`.",
        "> Record factual compatibility findings (offsets, signatures, Lua API names) and implement adapters cleanly in `src/adapter/`.",
        "",
    ]

    relevant_commits: list[str] = []
    relevant_files: list[str] = []
    wishlist_hits: dict[str, set[str]] = {}
    recomp_changed = False

    if pinned_sha:
        compare_url = f"https://api.github.com/repos/{repo}/compare/{pinned_sha}...{latest_sha}?per_page=100"
        compare_data = github_get(compare_url)
        commits = compare_data.get("commits", [])
        # GitHub lists the changed files only on the first page
        page = 1
        while len(commits) < compare_data.get("total_commits", 0):
            page += 1
            more = github_get(f"{compare_url}&page={page}").get("commits", [])
            if not more:
                break
            commits.extend(more)
        files = compare_data.get("files", [])
        if len(files) >= COMPARE_FILE_LIMIT:
            listed = {f["filename"] for f in files}
            files += [f for f in changed_files(repo, pinned_sha, latest_sha) if f["filename"] not in listed]

        for c in commits:
            if c["sha"] in seen:
                continue
            seen.add(c["sha"])
            sha_short = c["sha"][:8]
            msg = c["commit"]["message"].splitlines()[0]
            relevant_commits.append(f"- [`{sha_short}`]({c['html_url']}) {msg}")
            for kw in matching_keywords(msg, keywords):
                wishlist_hits.setdefault(kw, set()).add(f"commit `{sha_short}`")

        for f in files:
            fname = f["filename"]
            if fname.startswith("recomp/"):
                recomp_changed = True
            if matches_watch_paths(fname, watch_paths):
                status = f.get("status", "modified")
                counts = f", +{f['additions']}/-{f['deletions']}" if "additions" in f else ""
                relevant_files.append(f"- `{fname}` ({status}{counts})")
                for kw in matching_keywords(fname, keywords):
                    wishlist_hits.setdefault(kw, set()).add(f"`{fname}`")
    else:
        commits = github_get(f"https://api.github.com/repos/{repo}/commits?sha={branch}&per_page=15")
        for c in commits:
            if c["sha"] in seen:
                continue
            seen.add(c["sha"])
            sha_short = c["sha"][:8]
            msg = c["commit"]["message"].splitlines()[0]
            relevant_commits.append(f"- [`{sha_short}`]({c['html_url']}) {msg}")
            for kw in matching_keywords(msg, keywords):
                wishlist_hits.setdefault(kw, set()).add(f"commit `{sha_short}`")

    lines.append("## Wishlist Keyword Matches")
    if wishlist_hits:
        for kw in sorted(wishlist_hits):
            refs = ", ".join(sorted(wishlist_hits[kw])[:8])
            lines.append(f"- **{kw}**: {refs}")
    else:
        lines.append("- None in this range.")
    lines.append("")

    lines.append("## Relevant Watched Files")
    if relevant_files:
        lines.extend(relevant_files[:60])
        if len(relevant_files) > 60:
            lines.append(f"- ...and {len(relevant_files) - 60} more files.")
    else:
        lines.append("- Initial sync or no watched paths modified.")
    lines.append("")

    lines.append("## Recent Commits")
    lines.extend(relevant_commits[-40:] if relevant_commits else ["- No commits found."])
    lines.append("")
    return latest_sha, lines, recomp_changed


def main() -> int:
    parser = argparse.ArgumentParser(description="Check the psychonauts-decomp repos for updates.")
    parser.add_argument("--check", action="store_true", help="Check for updates and print report.")
    parser.add_argument("--update-lock", action="store_true", help="Update upstream/decomp.lock.json to latest HEAD.")
    parser.add_argument(
        "--update-recomp-pins",
        action="store_true",
        help="Bump launcher recomp pins when a sync_recomp_pins repo updates files under recomp/.",
    )
    parser.add_argument(
        "--check-recomp-pins",
        action="store_true",
        help="Verify all launcher recomp pin constants match each other.",
    )
    parser.add_argument("--report-out", type=Path, help="Optional path to write Markdown report.")
    args = parser.parse_args()

    if args.check_recomp_pins:
        ok, message = check_recomp_pins()
        print(message, file=sys.stdout if ok else sys.stderr)
        return 0 if ok else 1

    lock = load_json(LOCK_PATH)
    manifest = load_json(MANIFEST_PATH)
    watch_paths: list[str] = manifest.get("watch_paths", [])
    keywords: list[str] = manifest.get("wishlist_keywords", [])
    now_utc = dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")

    lines: list[str] = []
    seen: set[str] = set()
    pin_bump_sha: str | None = None
    for entry in lock["repos"]:
        try:
            latest_sha, report_lines, recomp_changed = check_repo(entry, watch_paths, keywords, now_utc, seen)
        except urllib.error.URLError as exc:
            print(f"Error querying GitHub API for {entry['repo']}: {exc}", file=sys.stderr)
            return 1
        if report_lines:
            lines.extend(report_lines)
            entry["pinned_sha"] = latest_sha
            entry["last_checked_utc"] = now_utc
            if entry.get("sync_recomp_pins") and recomp_changed:
                pin_bump_sha = latest_sha

    if not lines:
        return 0

    if args.update_lock and pin_bump_sha and not args.update_recomp_pins:
        print(
            "Cannot update lock after recomp/ changes without --update-recomp-pins.",
            file=sys.stderr,
        )
        return 1

    if args.update_recomp_pins and pin_bump_sha:
        bumped = update_recomp_pins(pin_bump_sha)
        if bumped:
            lines.append("## Launcher Recomp Pin Updates")
            lines.append(f"Bumped pinned `recomp` commit to `{pin_bump_sha}` (files under `recomp/` changed):")
            for path in bumped:
                lines.append(f"- `{path}`")
            lines.append("")

    report = "\n".join(lines)
    print(report)

    if args.report_out:
        args.report_out.parent.mkdir(parents=True, exist_ok=True)
        args.report_out.write_text(report, encoding="utf-8")

    if args.update_lock:
        save_json(LOCK_PATH, lock)
        print(f"Updated {LOCK_PATH}.")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
