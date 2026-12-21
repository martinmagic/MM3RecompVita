#!/usr/bin/env python3
"""Ensure required git submodules (nesrecomp and recomp-ui) are present.

Handles three cases:
1. Submodules are already populated -> exits immediately (no network/git calls).
2. Inside a git clone missing submodules -> runs `git submodule update --init --recursive`.
3. Inside an extracted GitHub source archive (no .git directory) -> clones the
   pinned commits of nesrecomp (with its nested submodules) and recomp-ui.
"""
from pathlib import Path
import shutil
import subprocess
import sys

REPO_ROOT = Path(__file__).resolve().parent.parent

# Pinned commits matching the gitlinks recorded in this repository.
PINNED_SUBMODULES = (
    (
        "nesrecomp",
        "https://github.com/mstan/nesrecomp.git",
        "3bf283f01dbe0de40785bea89d59ab568af5386d",
        True,  # has nested submodules (external/shared-cores/*, lib/*)
    ),
    (
        "recomp-ui",
        "https://github.com/RetroPortingToolKit/recomp-ui.git",
        "a7b95711da86ff1c35b69d47356d27308f1415c5",
        False,
    ),
)

SENTINELS = (
    "nesrecomp/tools/verify_usa_rom.py",
    "nesrecomp/runner/cyc/project.cmake",
    "nesrecomp/external/shared-cores/recomp-audio-core/CMakeLists.txt",
    "nesrecomp/external/shared-cores/recomp-diagnostics-core/CMakeLists.txt",
    "nesrecomp/external/shared-cores/recomp-mod-core/CMakeLists.txt",
    "nesrecomp/external/shared-cores/recomp-persistence-core/CMakeLists.txt",
    "nesrecomp/external/shared-cores/recomp-presentation-core/CMakeLists.txt",
    "recomp-ui/recomp_ui.cmake",
)


def missing_sentinels() -> list[str]:
    return [rel for rel in SENTINELS if not (REPO_ROOT / rel).exists()]


def run_git(args: list[str], cwd: Path | None = None, check: bool = True) -> subprocess.CompletedProcess:
    cmd = ["git", *args]
    return subprocess.run(cmd, cwd=str(cwd) if cwd else None, check=check)


def fetch_pinned_repo(rel_path: str, url: str, commit: str, recursive: bool) -> None:
    target = REPO_ROOT / rel_path
    git_marker = target / ".git"

    if not git_marker.exists():
        # GitHub source archives create empty directories for submodules.
        if target.exists():
            if any(target.iterdir()):
                # Non-empty directory without .git; do not overwrite user files.
                return
        else:
            target.mkdir(parents=True, exist_ok=True)

        run_git(["init", "-q"], cwd=target)
        run_git(["remote", "add", "origin", url], cwd=target)

    has_head = subprocess.run(
        ["git", "rev-parse", "--verify", "--quiet", "HEAD"],
        cwd=str(target),
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    ).returncode == 0

    if not has_head:
        print(f"Fetching {rel_path} ({commit[:10]}) from {url}...", flush=True)
        if subprocess.run(
            ["git", "remote", "set-url", "origin", url],
            cwd=str(target),
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        ).returncode != 0:
            run_git(["remote", "add", "origin", url], cwd=target)
        shallow = run_git(["fetch", "--depth", "1", "origin", commit], cwd=target, check=False)
        if shallow.returncode != 0:
            run_git(["fetch", "origin"], cwd=target)
        run_git(["checkout", "-q", "--detach", commit], cwd=target)

    if recursive:
        print(f"Updating nested submodules in {rel_path}...", flush=True)
        run_git(["submodule", "update", "--init", "--recursive"], cwd=target)


def main() -> int:
    if not missing_sentinels():
        return 0

    if shutil.which("git") is None:
        print(
            "Error: git is required to fetch missing submodules (nesrecomp, recomp-ui).\n"
            "Install git and re-run, or clone with:\n"
            "  git clone --recursive https://github.com/martinmagic/MM3RecompVita.git",
            file=sys.stderr,
        )
        return 1

    try:
        if (REPO_ROOT / ".git").exists():
            print("Initializing missing git submodules...", flush=True)
            run_git(["submodule", "update", "--init", "--recursive"], cwd=REPO_ROOT)
        else:
            print(
                "Detected source archive without .git metadata; fetching pinned submodules...",
                flush=True,
            )
            for rel_path, url, commit, recursive in PINNED_SUBMODULES:
                fetch_pinned_repo(rel_path, url, commit, recursive)
    except subprocess.CalledProcessError as exc:
        print(
            f"Error: failed to fetch submodules (git exited with code {exc.returncode}).\n"
            "Check your internet connection or clone the repository recursively:\n"
            "  git clone --recursive https://github.com/martinmagic/MM3RecompVita.git",
            file=sys.stderr,
        )
        return exc.returncode or 1

    still_missing = missing_sentinels()
    if still_missing:
        print(
            "Error: required submodule files are still missing after fetch:\n  "
            + "\n  ".join(still_missing)
            + "\nClone recursively with:\n"
            "  git clone --recursive https://github.com/martinmagic/MM3RecompVita.git",
            file=sys.stderr,
        )
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
