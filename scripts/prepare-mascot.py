#!/usr/bin/env python3
"""Prepare the 3D firefly mascot for the web UI.

Removes the near-black backdrop, writes an unlit body image, and extracts a
neutral luminance mask for the glowing abdomen and antenna tips so the page
can recolor those lights to the active LED RGB.
"""

from __future__ import annotations

import math
from pathlib import Path

from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
SRC_CANDIDATES = [
    ROOT / "src" / "assets" / "firefly_mascot_3d.png",
    Path("/home/ubuntu/.cursor/projects/agent-repos-firefly/uploads/firefly_mascot_3d_1b6b.png"),
]
OUT_DIR = ROOT / "public" / "mascot"
SIZE = 640


def find_source() -> Path:
    for path in SRC_CANDIDATES:
        if path.exists():
            return path
    raise FileNotFoundError("firefly mascot source PNG not found")


def luminance(r: float, g: float, b: float) -> float:
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def smoothstep(edge0: float, edge1: float, x: float) -> float:
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def ellipse_weight(x: float, y: float, cx: float, cy: float, rx: float, ry: float, feather: float) -> float:
    nx = (x - cx) / rx
    ny = (y - cy) / ry
    d = math.sqrt(nx * nx + ny * ny)
    return 1.0 - smoothstep(1.0, 1.0 + feather, d)


def main() -> None:
    src = Image.open(find_source()).convert("RGB")
    width, height = src.size
    pixels = src.load()

    # Source-space glow anchors measured from the 1254px mascot render.
    glow_regions = [
        (220.0, 289.0, 42.0, 40.0, 0.55),  # left antenna tip
        (513.0, 222.0, 58.0, 52.0, 0.55),  # right antenna tip
        (808.0, 848.0, 148.0, 138.0, 0.78),  # abdomen + halo spill
    ]

    body = Image.new("RGBA", (width, height))
    glow = Image.new("RGBA", (width, height))
    body_px = body.load()
    glow_px = glow.load()

    for y in range(height):
        for x in range(width):
            r, g, b = pixels[x, y]
            lum = luminance(r, g, b)
            peak = max(r, g, b)
            alpha = smoothstep(7.0, 26.0, peak)

            glow_w = 0.0
            for cx, cy, rx, ry, feather in glow_regions:
                glow_w = max(glow_w, ellipse_weight(x, y, cx, cy, rx, ry, feather))

            warm = r > 70 and g > 60 and r + g > b * 2.1 and g > b + 6
            glow_strength = 0.0
            if glow_w > 0.02 and warm:
                # Keep the original lantern luminance so segments stay readable.
                glow_strength = glow_w * (smoothstep(14.0, 230.0, lum) ** 0.82)
                if lum < 42:
                    glow_strength *= lum / 42.0

            wing_like = abs(r - b) < 28 and abs(g - b) < 28 and lum > 70
            halo_only = warm and lum < 118 and glow_w > 0.03 and not wing_like

            if glow_w > 0.10 and warm:
                # Neutral unlit lantern / antenna so later RGB tinting stays clean.
                shade = 26 + lum * 0.20
                br = int(max(18, min(88, shade * 0.92)))
                bg = int(max(20, min(94, shade * 0.98)))
                bb = int(max(28, min(116, shade * 1.18)))
                body_alpha = 0.0 if halo_only else alpha
                body_px[x, y] = (br, bg, bb, int(body_alpha * 255))
            else:
                # Keep the plush body, but cool leftover warm spill on wings.
                if warm and lum < 130 and y > 500:
                    cool = int(lum * 0.92)
                    r = int(r * 0.45 + cool * 0.55)
                    g = int(g * 0.55 + cool * 0.45)
                    b = int(min(255, b * 0.80 + cool * 0.40 + 10))
                    if lum < 70:
                        alpha *= 0.15
                body_px[x, y] = (r, g, b, int(alpha * 255))

            glow_alpha = int(max(0.0, min(1.0, glow_strength)) * 255)
            glow_px[x, y] = (255, 255, 255, glow_alpha)

    # Fade leftover olive halo so blue/red tints never pick up a yellow fringe.
    cleaned = body.load()
    glow_src = glow.load()
    for y in range(height):
        for x in range(width):
            r, g, b, a = cleaned[x, y]
            if a == 0:
                continue
            lum = luminance(r, g, b)
            olive = r > 18 and g > 16 and r + 4 >= b and g + 2 >= b and (r + g) > b * 2.05
            if olive and lum < 78 and glow_src[x, y][3] < 40:
                fade = smoothstep(18.0, 78.0, lum)
                cleaned[x, y] = (r, g, b, int(a * fade * 0.25))

    body = body.filter(ImageFilter.GaussianBlur(radius=0.35))
    glow = glow.filter(ImageFilter.GaussianBlur(radius=0.8))

    bbox = body.getbbox()
    if not bbox:
        raise RuntimeError("mascot body became empty after background removal")
    pad = 36
    left = max(0, bbox[0] - pad)
    top = max(0, bbox[1] - pad)
    right = min(width, bbox[2] + pad)
    bottom = min(height, bbox[3] + pad)
    body = body.crop((left, top, right, bottom))
    glow = glow.crop((left, top, right, bottom))

    body.thumbnail((SIZE, SIZE), Image.Resampling.LANCZOS)
    glow = glow.resize(body.size, Image.Resampling.LANCZOS)

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    body_path = OUT_DIR / "firefly-body.webp"
    glow_path = OUT_DIR / "firefly-glow.webp"
    body.save(body_path, "WEBP", quality=86, method=6)
    glow.save(glow_path, "WEBP", quality=90, method=6)
    print(f"wrote {body_path} {body.size}")
    print(f"wrote {glow_path} {glow.size}")


if __name__ == "__main__":
    main()
