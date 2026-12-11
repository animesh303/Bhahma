#!/usr/bin/env python3
"""Generate Bhahma's placeholder logo set (COMPAT-T1, COMPAT-R4).

The mark is a rounded square with a teal-to-indigo gradient and a white "B".
It is a placeholder until real artwork exists: replace the files under
src/bhahma/app/theme/overlay/ (same names and sizes) and keep this script for
reference.

No third-party packages: PNGs are written with zlib, and ICOs embed PNGs
(supported since Windows Vista). Shapes are drawn with signed-distance
functions and analytic antialiasing, so every size is rendered natively.

Usage:
  python tools/gen_placeholder_logo.py [--chromium-src chromium/src] [--out DIR]

For each upstream Chromium asset listed in ASSETS, the script reads its size
from chromium/src and writes a Bhahma version of the same size to
DIR/<same relative path>. tools/apply_branding.py copies DIR over chromium/src.
"""
import argparse
import math
import pathlib
import struct
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent

# Upstream files replaced by the overlay, relative to chromium/src.
PNG_ASSETS = {
    # Square product logos.
    "chrome/app/theme/chromium/product_logo_16.png": "mark",
    "chrome/app/theme/chromium/product_logo_24.png": "mark",
    "chrome/app/theme/chromium/product_logo_48.png": "mark",
    "chrome/app/theme/chromium/product_logo_64.png": "mark",
    "chrome/app/theme/chromium/product_logo_128.png": "mark",
    "chrome/app/theme/chromium/product_logo_256.png": "mark",
    "chrome/app/theme/chromium/product_logo_22_mono.png": "mono",
    "chrome/app/theme/default_100_percent/chromium/product_logo_16.png": "mark",
    "chrome/app/theme/default_100_percent/chromium/product_logo_32.png": "mark",
    "chrome/app/theme/default_200_percent/chromium/product_logo_16.png": "mark",
    "chrome/app/theme/default_200_percent/chromium/product_logo_32.png": "mark",
    # Logo plus product name.
    "chrome/app/theme/default_100_percent/chromium/product_logo_name_22.png": "name_dark",
    "chrome/app/theme/default_100_percent/chromium/product_logo_name_22_white.png": "name_white",
    "chrome/app/theme/default_200_percent/chromium/product_logo_name_22.png": "name_dark",
    "chrome/app/theme/default_200_percent/chromium/product_logo_name_22_white.png": "name_white",
    # Windows Start tiles.
    "chrome/app/theme/chromium/win/tiles/Logo.png": "tile",
    "chrome/app/theme/chromium/win/tiles/SmallLogo.png": "tile",
}
ICO_ASSETS = [
    "chrome/app/theme/chromium/win/chromium.ico",
    "chrome/app/theme/chromium/win/chromium_doc.ico",
    "chrome/app/theme/chromium/win/chromium_pdf.ico",
    "chrome/app/theme/chromium/win/app_list.ico",
]

TEAL = (13, 148, 136)
INDIGO = (79, 70, 229)
WHITE = (255, 255, 255)
DARK_TEXT = (32, 33, 36)


# ---------------------------------------------------------------- geometry

def sd_round_box(px, py, cx, cy, half, radius):
    qx = abs(px - cx) - (half - radius)
    qy = abs(py - cy) - (half - radius)
    outside = math.hypot(max(qx, 0.0), max(qy, 0.0))
    return outside + min(max(qx, qy), 0.0) - radius


def sd_segment(px, py, ax, ay, bx, by):
    pax, pay = px - ax, py - ay
    bax, bay = bx - ax, by - ay
    h = max(0.0, min(1.0, (pax * bax + pay * bay) / (bax * bax + bay * bay)))
    return math.hypot(pax - bax * h, pay - bay * h)


def sd_right_arc(px, py, cx, cy, r):
    """Distance to the right half of a circle of radius r centred at (cx, cy)."""
    if px >= cx:
        return abs(math.hypot(px - cx, py - cy) - r)
    return min(math.hypot(px - cx, py - cy + r), math.hypot(px - cx, py - cy - r))


# Strokes of the "B", in unit coordinates (0..1 across the mark).
B_SEGMENTS = [
    (0.36, 0.25, 0.36, 0.75),   # stem
    (0.36, 0.25, 0.52, 0.25),   # top
    (0.36, 0.49, 0.53, 0.49),   # middle
    (0.36, 0.75, 0.55, 0.75),   # bottom
]
B_ARCS = [
    (0.52, 0.37, 0.12),         # upper bowl
    (0.55, 0.62, 0.13),         # lower bowl
]
B_STROKE = 0.085


def sd_b(u, v):
    d = min(sd_segment(u, v, *s) for s in B_SEGMENTS)
    d = min(d, min(sd_right_arc(u, v, *a) for a in B_ARCS))
    return d - B_STROKE / 2


def coverage(d, pixel):
    """Antialiased coverage for signed distance d (unit space) at pixel size."""
    return max(0.0, min(1.0, 0.5 - d / pixel))


def blend(dst, src, a):
    return tuple(int(round(d * (1 - a) + s * a)) for d, s in zip(dst, src))


# ------------------------------------------------------------------ images

def render_mark(size, inset=0.0, mono=False):
    """RGBA rows for the square mark. `inset` is the transparent margin (0..0.5)."""
    pixel = 1.0 / size
    half = 0.5 - inset
    radius = half * 0.44
    rows = []
    for y in range(size):
        row = bytearray()
        v = (y + 0.5) / size
        for x in range(size):
            u = (x + 0.5) / size
            box = coverage(sd_round_box(u, v, 0.5, 0.5, half, radius), pixel)
            if box <= 0:
                row += b"\0\0\0\0"
                continue
            # The B is laid out on the box, not the full canvas.
            bu = (u - 0.5) / (2 * half) + 0.5
            bv = (v - 0.5) / (2 * half) + 0.5
            letter = coverage(sd_b(bu, bv), pixel / (2 * half))
            if mono:
                # Solid light-grey square with the B knocked out.
                alpha = box * (1 - letter)
                row += bytes((240, 240, 240, int(round(alpha * 255))))
                continue
            t = max(0.0, min(1.0, (u + v) / 2))
            base = tuple(int(round(a + (b - a) * t)) for a, b in zip(TEAL, INDIGO))
            rgb = blend(base, WHITE, letter)
            row += bytes((*rgb, int(round(box * 255))))
        rows.append(bytes(row))
    return rows


# A tiny stroke font for the wordmark, in a box 0..1 wide, 0..1 tall
# (y down; baseline at 1.0, x-height at 0.45).
GLYPHS = {
    "B": ([(0.1, 0.0, 0.1, 1.0), (0.1, 0.0, 0.55, 0.0), (0.1, 0.48, 0.6, 0.48),
           (0.1, 1.0, 0.6, 1.0)], [(0.55, 0.24, 0.24), (0.6, 0.74, 0.26)], 0.82),
    "h": ([(0.1, 0.0, 0.1, 1.0), (0.75, 0.68, 0.75, 1.0)],
          [(0.425, 0.68, 0.325, "top")], 0.85),
    "a": ([(0.78, 0.45, 0.78, 1.0)], [(0.45, 0.725, 0.31, "full")], 0.9),
    "m": ([(0.1, 0.45, 0.1, 1.0), (0.55, 0.66, 0.55, 1.0), (1.0, 0.66, 1.0, 1.0)],
          [(0.325, 0.66, 0.225, "top"), (0.775, 0.66, 0.225, "top")], 1.12),
}


def sd_arc_kind(px, py, cx, cy, r, kind="right"):
    if kind == "full":
        return abs(math.hypot(px - cx, py - cy) - r)
    if kind == "top":
        if py <= cy:
            return abs(math.hypot(px - cx, py - cy) - r)
        return min(math.hypot(px - cx + r, py - cy), math.hypot(px - cx - r, py - cy))
    return sd_right_arc(px, py, cx, cy, r)


def render_name(width, height, text_rgb):
    """Mark on the left, then "Bhahma" in a stroke font."""
    mark = render_mark(height)
    pixel = 1.0 / height
    text = "Bhahma"
    cap = 0.5            # cap height relative to image height
    top = (1 - cap) / 2
    stroke = 0.11        # in glyph units (relative to cap height)
    x0 = 1.18            # in units of image height
    rows = []
    for y in range(height):
        row = bytearray(mark[y])
        v = (y + 0.5) / height
        gv = (v - top) / cap
        for x in range(height, width):
            u = (x + 0.5) / height
            best = 9.0
            pen = x0
            for ch in text:
                segs, arcs, adv = GLYPHS[ch]
                gu = (u - pen) / cap
                if -0.3 < gu < adv + 0.3:
                    for s in segs:
                        best = min(best, sd_segment(gu, gv, *s))
                    for a in arcs:
                        best = min(best, sd_arc_kind(gu, gv, *a))
                pen += (adv + 0.12) * cap
            a = coverage(best - stroke / 2, pixel / cap)
            row += bytes((*text_rgb, int(round(a * 255))))
        rows.append(bytes(row))
    return rows


# ---------------------------------------------------------------- encoders

def png_bytes(rows, width, height):
    raw = b"".join(b"\0" + r for r in rows)

    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data +
                struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) +
            chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def ico_bytes(sizes):
    images = [png_bytes(render_mark(s), s, s) for s in sizes]
    header = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries, blobs = b"", b""
    for s, data in zip(sizes, images):
        dim = 0 if s >= 256 else s
        entries += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(data), offset)
        blobs += data
        offset += len(data)
    return header + entries + blobs


def png_size(path):
    data = path.read_bytes()[:24]
    return struct.unpack(">II", data[16:24])


def ico_sizes(path):
    data = path.read_bytes()
    count = struct.unpack("<H", data[4:6])[0]
    sizes = set()
    for i in range(count):
        w = data[6 + 16 * i]
        sizes.add(256 if w == 0 else w)
    return sorted(sizes)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--chromium-src", default=str(ROOT / "chromium" / "src"))
    ap.add_argument("--out", default=str(ROOT / "src" / "bhahma" / "app" / "theme" / "overlay"))
    args = ap.parse_args()
    src = pathlib.Path(args.chromium_src)
    out = pathlib.Path(args.out)

    for rel, kind in PNG_ASSETS.items():
        w, h = png_size(src / rel)
        if kind == "mark":
            rows = render_mark(w)
        elif kind == "mono":
            rows = render_mark(w, mono=True)
        elif kind == "tile":
            rows = render_mark(w, inset=0.17)
        elif kind == "name_dark":
            rows = render_name(w, h, DARK_TEXT)
        else:
            rows = render_name(w, h, WHITE)
        dest = out / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(png_bytes(rows, w, h))
        print(f"png {w}x{h} {rel}")

    for rel in ICO_ASSETS:
        sizes = ico_sizes(src / rel)
        dest = out / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_bytes(ico_bytes(sizes))
        print(f"ico {sizes} {rel}")


if __name__ == "__main__":
    main()
