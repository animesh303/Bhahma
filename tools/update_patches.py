#!/usr/bin/env python3
"""Regenerate patches/*.patch from the working tree of chromium/src (BUILD-R4).

Each patch file starts with a header block listing the upstream paths it owns:

    # Bhahma hook patch
    # Serves: LEAN-T2, LEAN-R1
    # Files:
    #   chrome/browser/prefs/browser_prefs.cc

The diff for exactly those paths (against HEAD, i.e. the pinned tag) replaces the body.
Output is deterministic, so running it with no source changes produces no git diff.
"""
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "chromium" / "src"
PATCHES = ROOT / "patches"


def parse_header(text):
    header, files, in_files = [], [], False
    for line in text.splitlines():
        if not line.startswith("#"):
            break
        header.append(line)
        if line.strip() == "# Files:":
            in_files = True
        elif in_files and line.startswith("#   "):
            files.append(line[4:].strip())
    return header, files


def main():
    order = [l.strip() for l in (PATCHES / "series.txt").read_text(encoding="utf-8").splitlines()
             if l.strip() and not l.strip().startswith("#")]
    for name in order:
        path = PATCHES / name
        header, files = parse_header(path.read_text(encoding="utf-8"))
        if not files:
            sys.exit(f"{name}: header has no '# Files:' list")
        diff = subprocess.run(
            ["git", "-C", str(SRC), "diff", "--no-color", "--no-ext-diff", "--full-index", "HEAD", "--", *files],
            capture_output=True, text=True, encoding="utf-8", check=True).stdout
        if not diff:
            print(f"[warn] {name}: no changes in its files (patch not applied?)")
            continue
        new = "\n".join(header) + "\n" + diff
        if path.read_text(encoding="utf-8") != new:
            path.write_text(new, encoding="utf-8", newline="\n")
            print(f"[upd ] {name}")
        else:
            print(f"[same] {name}")


if __name__ == "__main__":
    main()
