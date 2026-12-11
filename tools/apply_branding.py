#!/usr/bin/env python3
"""Apply Bhahma branding to chromium/src (COMPAT-T1, COMPAT-R4).

Branding touches too many upstream lines to keep as a hook patch (the product
name appears about 900 times in the string resources, plus 80+ translation
files), so it is a deterministic transform instead. tools/sync.ps1 runs it
after tools/apply_patches.py. It is idempotent: every file it owns is first
restored from the pinned tag, then rewritten.

What it does:
  1. Copies src/bhahma/app/theme/overlay/** over chromium/src (logos, icons).
  2. In the string sources of a Windows build (TOP_GRDS and their <part>s)
     replaces the product name with "Bhahma" in message text: "Chromium"
     (keeping attribution such as "the Chromium open source project") and the
     "Google Chrome" that upstream hard-codes in a few prompts.
  3. Grit identifies translations by a fingerprint of the English text, so
     changing the text changes the message IDs. The script parses each .grd
     with grit before and after the edit, pairs up the IDs in message order,
     and rewrites the IDs (and the product name) in every .xtb file, so all
     translations keep working.

The BRANDING file and the install_static constants (product name, data dir,
ProgIDs, CLSIDs) are small and live in hook patch 0007 instead.

Usage: python tools/apply_branding.py [--check]
  --check  report whether the tree is branded, change nothing (exit 1 if not).
"""
import argparse
import os
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "chromium" / "src"
OVERLAY = ROOT / "src" / "bhahma" / "app" / "theme" / "overlay"

OLD_NAME = "Chromium"
NEW_NAME = "Bhahma"

# The .grd files of a Windows build whose message text can carry the product
# name, directly or through their <part> files. Only files whose messages
# actually mention the product are edited; files for Google Chrome builds are
# skipped (they are never built here).
TOP_GRDS = [
    "chrome/app/chromium_strings.grd",
    "chrome/app/generated_resources.grd",
    "components/components_chromium_strings.grd",
    "components/components_strings.grd",
    "components/privacy_sandbox_strings.grd",
    "extensions/strings/extensions_strings.grd",
]

# "Chromium" as the product name: not in chromium.org-style hosts, and not in
# attribution ("the Chromium open source project", "Chromium project") or
# "Chromium OS".
NAME_RE = re.compile(
    r"\bChromium\b(?![.\w-]*\.(?:org|com)\b)(?! (?:open[- ]source|project|OS)\b)")
# Upstream hard-codes "Google Chrome" in some prompts shown by unbranded builds
# (Windows Hello re-auth, the settings help link).
GOOGLE_CHROME_RE = re.compile(r"\bGoogle Chrome\b(?! (?:for Testing|Web Store|OS)\b)")
MESSAGE_RE = re.compile(r"(<message\b[^>]*>)(.*?)(</message>)", re.S)
TRANSLATION_RE = re.compile(r'(<translation id=")(\d+)(">)(.*?)(</translation>)', re.S)
TAG_SPLIT_RE = re.compile(r"(<[^>]+>)")
DEDUPE_RE = re.compile(r'<translation id="(\d+)">.*?</translation>\n?', re.S)
PART_RE = re.compile(r'<part file="([^"]+)"')


def rename(text):
    return GOOGLE_CHROME_RE.sub(NEW_NAME, NAME_RE.sub(NEW_NAME, text))


def rename_outside_tags(text):
    parts = TAG_SPLIT_RE.split(text)
    return "".join(p if p.startswith("<") else rename(p) for p in parts)


def mentions_product(text):
    return any(rename_outside_tags(m.group(2)) != m.group(2) for m in MESSAGE_RE.finditer(text))


def grd_parts(grd):
    """The .grd and every <part> it includes, recursively."""
    out, todo = [], [grd]
    while todo:
        f = todo.pop()
        out.append(f)
        text = f.read_text(encoding="utf-8")
        todo += [f.parent / p for p in PART_RE.findall(text)]
    return out


def rebrand_messages(text):
    return MESSAGE_RE.sub(lambda m: m.group(1) + rename_outside_tags(m.group(2)) + m.group(3), text)


def git(*args, capture=True):
    return subprocess.run(["git", "-C", str(SRC), *args], check=True,
                          capture_output=capture, text=True).stdout


def message_ids(grd_path):
    """Message IDs of every <message> in the .grd (all branches of <if>), in order."""
    sys.path.insert(0, str(SRC / "tools" / "grit"))
    from grit import grd_reader
    from grit.node import message
    # The defines of an unbranded build; grit evaluates <if> while parsing.
    # (Matches tools/grit/grit_args.gni for a Windows, unbranded build.)
    defines = {"_chromium": True, "_google_chrome": False,
               "_is_chrome_for_testing_branded": False, "reven": False,
               "toolkit_views": True, "use_aura": True, "use_ozone": False,
               "use_titlecase": False, "is_desktop_android": False,
               "scale_factors": "2x"}
    root = grd_reader.Parse(str(grd_path), debug=False, defines=defines,
                            skip_validation_checks=True,
                            target_platform="win32")
    return [node.GetCliques()[0].GetMessage().GetId()
            for node in root.Preorder() if isinstance(node, message.MessageNode)]


def xtb_files(grd_path):
    text = grd_path.read_text(encoding="utf-8")
    base = grd_path.parent
    return [base / p for p in re.findall(r'<file path="([^"]+\.xtb)"', text)]


def restore(paths):
    rels = [str(p.relative_to(SRC)).replace("\\", "/") for p in paths]
    git("checkout", "HEAD", "--", *rels)


def apply_overlay(check):
    changed = 0
    for f in sorted(OVERLAY.rglob("*")):
        if not f.is_file():
            continue
        dest = SRC / f.relative_to(OVERLAY)
        if dest.exists() and dest.read_bytes() == f.read_bytes():
            continue
        changed += 1
        if not check:
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(f, dest)
    return changed


def brand_strings(grd_rel, check):
    grd = SRC / grd_rel
    candidates = [p for p in grd_parts(grd) if "google_chrome" not in p.name]
    xtbs = xtb_files(grd)
    if check:
        return sum(1 for p in candidates if mentions_product(p.read_text(encoding="utf-8")))

    restore(candidates + xtbs)
    edited = [p for p in candidates if mentions_product(p.read_text(encoding="utf-8"))]
    if not edited:
        return 0
    old_ids = message_ids(grd)
    for p in edited:
        p.write_bytes(rebrand_messages(p.read_text(encoding="utf-8")).encode("utf-8"))
    new_ids = message_ids(grd)
    if len(old_ids) != len(new_ids):
        raise SystemExit(f"{grd_rel}: message count changed ({len(old_ids)} -> {len(new_ids)})")
    id_map = {o: n for o, n in zip(old_ids, new_ids) if o != n}

    def fix(m):
        # Rename in every translation, not only remapped ones: some translators
        # wrote the product name into strings whose English source omits it.
        old = m.group(2)
        return (m.group(1) + id_map.get(old, old) + m.group(3)
                + rename_outside_tags(m.group(4)) + m.group(5))

    for x in xtbs:
        text = TRANSLATION_RE.sub(fix, x.read_text(encoding="utf-8"))
        # Messages that differed only by product name ("Chromium ..." and
        # "Google Chrome ...") now share one ID; grit allows one translation per
        # ID, so keep the first.
        seen = set()

        def keep_first(m):
            if m.group(1) in seen:
                return ""
            seen.add(m.group(1))
            return m.group(0)

        text = DEDUPE_RE.sub(keep_first, text)
        x.write_bytes(text.encode("utf-8"))
    names = ", ".join(str(p.relative_to(SRC)).replace("\\", "/") for p in edited)
    print(f"[brand] {grd_rel}: {len(id_map)} message IDs remapped across {len(xtbs)} "
          f"translation files (edited: {names})")
    return 0


def main():
    os.environ.setdefault("CHROMIUM_BUILD", "chromium")  # read by some grit nodes
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()

    pending = apply_overlay(args.check)
    print(f"[brand] overlay: {pending} file(s) {'differ' if args.check else 'copied'}")
    for grd_rel in TOP_GRDS:
        pending += brand_strings(grd_rel, args.check) or 0
    if args.check:
        print("[brand] branded" if pending == 0 else f"[brand] NOT branded ({pending} item(s) pending)")
        return 1 if pending else 0
    return 0


if __name__ == "__main__":
    sys.exit(main())
