#!/usr/bin/env python3
"""Apply patches/*.patch to chromium/src in order (BUILD-R4).

The order is patches/series.txt (one file name per line, '#' comments allowed).
Already-applied patches are detected (reverse-apply check) and skipped, so this is idempotent.
Stops at the first patch that does not apply.
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "chromium" / "src"
PATCHES = ROOT / "patches"


def series():
    lines = (PATCHES / "series.txt").read_text(encoding="utf-8").splitlines()
    return [l.strip() for l in lines if l.strip() and not l.strip().startswith("#")]


def git_apply(patch, *flags):
    cmd = ["git", "-C", str(SRC), "apply", "--whitespace=nowarn", *flags, str(patch)]
    return subprocess.run(cmd, capture_output=True, text=True)


def main():
    if not (SRC / ".git").exists():
        sys.exit(f"chromium/src not found at {SRC}; run tools/sync.ps1 first")
    names = series()
    for name in names:
        patch = PATCHES / name
        if not patch.exists():
            sys.exit(f"series.txt lists missing patch {name}")
        if git_apply(patch, "--reverse", "--check").returncode == 0:
            print(f"[skip] {name} (already applied)")
            continue
        result = git_apply(patch, "--3way")
        if result.returncode != 0:
            sys.stderr.write(result.stdout + result.stderr)
            sys.exit(f"[FAIL] {name}")
        print(f"[ ok ] {name}")
    print(f"{len(names)} patch(es) in series")


if __name__ == "__main__":
    main()
