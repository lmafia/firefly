#!/usr/bin/env python3
"""Rebuild the 3D firefly cutout and glow mask from Kyle's original render.

The source is the intact character on a near-black backdrop. Dark interior
pixels such as the eyes, catchlights, smile, and legs belong to the firefly, so
the matte is a filled silhouette rather than a luminance key. The yellow spill
painted onto the backdrop around the tail is removed after hole-filling, and
only the outer edge is feathered.
"""

from __future__ import annotations

from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy import ndimage

ROOT = Path(__file__).resolve().parents[1]
SRC_CANDIDATES = [
    ROOT / "src" / "assets" / "firefly_mascot_3d.png",
    Path("/home/ubuntu/.cursor/projects/agent-repos-firefly/uploads/firefly_mascot_3d_26b5.png"),
]
OUT_DIRS = [ROOT / "public" / "mascot", ROOT / "docs" / "mascot"]
SIZE = 640
BG = np.array([0, 2, 7], dtype=np.int16)


def find_source() -> Path:
    for path in SRC_CANDIDATES:
        if path.exists():
            return path
    raise FileNotFoundError("firefly mascot source PNG not found")


def luminance(rgb: np.ndarray) -> np.ndarray:
    r = rgb[:, :, 0].astype(np.float32)
    g = rgb[:, :, 1].astype(np.float32)
    b = rgb[:, :, 2].astype(np.float32)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def morph(mask: np.ndarray, radius: int, op: str) -> np.ndarray:
    img = Image.fromarray((mask.astype(np.uint8) * 255), mode="L")
    size = radius * 2 + 1
    filt = ImageFilter.MaxFilter(size) if op == "dilate" else ImageFilter.MinFilter(size)
    return np.array(img.filter(filt)) > 127


def fill_holes(mask: np.ndarray) -> np.ndarray:
    """Fill background components that are not connected to the border."""
    inv = Image.fromarray((~mask).astype(np.uint8) * 255, mode="L")
    flooded = inv.copy()
    w, h = flooded.size
    px = flooded.load()
    for x in range(w):
        if px[x, 0] == 255:
            ImageDraw.floodfill(flooded, (x, 0), 64)
        if px[x, h - 1] == 255:
            ImageDraw.floodfill(flooded, (x, h - 1), 64)
    for y in range(h):
        if px[0, y] == 255:
            ImageDraw.floodfill(flooded, (0, y), 64)
        if px[w - 1, y] == 255:
            ImageDraw.floodfill(flooded, (w - 1, y), 64)
    holes = np.array(flooded) == 255
    return mask | holes


def largest_component(mask: np.ndarray) -> np.ndarray:
    labeled, count = ndimage.label(mask)
    if count == 0:
        return np.zeros_like(mask, dtype=bool)
    sizes = np.bincount(labeled.ravel())
    sizes[0] = 0
    return labeled == int(sizes.argmax())


def keep_seeded(mask: np.ndarray, seed: np.ndarray) -> np.ndarray:
    labeled, _ = ndimage.label(mask)
    keep = set(np.unique(labeled[seed & mask]).tolist()) - {0}
    if not keep:
        return largest_component(mask)
    return np.isin(labeled, list(keep))


def pad_square(im: Image.Image) -> Image.Image:
    canvas = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    x = (SIZE - im.size[0]) // 2
    y = (SIZE - im.size[1]) // 2
    canvas.paste(im, (x, y), im)
    return canvas


def build_silhouette(src: np.ndarray) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    h, w = src.shape[:2]
    rgb = src.astype(np.int16)
    r, g, b = rgb[:, :, 0], rgb[:, :, 1], rgb[:, :, 2]
    lum = luminance(src)
    diff = np.max(np.abs(rgb - BG), axis=2)
    yy, xx = np.mgrid[0:h, 0:w]
    warm = (r > 36) & (g > 28) & (r > b + 14) & (g > b + 8)

    filled = largest_component(fill_holes(morph(morph(diff > 9, 2, "dilate"), 2, "erode")))

    core = largest_component(warm & (lum > 118) & (yy > 680) & (xx > 620))
    core = fill_holes(ndimage.binary_dilation(core, iterations=2))
    abdomen = ndimage.binary_dilation(core, iterations=6)
    dist_out = ndimage.distance_transform_edt(~abdomen)

    cool = (b >= r + 4) & (lum > 16)
    mx = np.maximum(np.maximum(r, g), b)
    mn = np.minimum(np.minimum(r, g), b)
    wings = filled & (lum > 58) & ((mx - mn) < 48) & (xx > 540) & (yy > 250) & (yy < 760)
    head = filled & (yy < 710) & (xx < 730)
    near_body = ndimage.binary_dilation(cool | wings | head, iterations=10)

    # Backdrop glow around the lantern is warm and dim. Body shell, wings, and
    # the head stay protected so the spill cut cannot punch through the insect.
    spill = (
        filled
        & ~abdomen
        & ~near_body
        & ~cool
        & ~wings
        & (dist_out < 250)
        & (
            ((lum < 118) & (r > b + 4) & (xx > 640))
            | ((lum < 72) & (xx > 700) & (yy > 700))
        )
    )
    silhouette = fill_holes((filled & ~spill) | abdomen)
    silhouette = keep_seeded(silhouette, (yy < 520) & (xx < 620))
    silhouette = fill_holes(silhouette)

    thorax = filled & (yy > 620) & (yy < 820) & (xx < 720) & (lum > 18)
    legs = filled & (yy > 700) & (xx < 780) & (lum > 11) & (lum < 120) & (b + 8 >= r) & ~abdomen
    legs = ndimage.binary_opening(legs, iterations=1)
    leg_labels, _ = ndimage.label(legs | thorax)
    leg_seed = legs & ndimage.binary_dilation(thorax | cool, iterations=6)
    keep = set(np.unique(leg_labels[leg_seed | thorax]).tolist()) - {0}
    legs = np.isin(leg_labels, list(keep)) & legs

    # Drop the faint fringe, then restore legs and refill interior features.
    strong = silhouette & ((lum >= 22) | abdomen | wings | cool | legs)
    silhouette = silhouette & ndimage.binary_dilation(strong, iterations=2)
    silhouette |= legs
    silhouette = fill_holes(silhouette)

    tab = (
        silhouette
        & ~abdomen
        & ~wings
        & ~legs
        & ~cool
        & (xx > 980)
        & (xx < 1120)
        & (yy > 700)
        & (yy < 860)
        & (lum < 40)
    )
    silhouette &= ~tab
    silhouette = fill_holes(silhouette)
    silhouette = keep_seeded(silhouette, (yy < 520) & (xx < 620))
    silhouette = fill_holes(silhouette)
    return silhouette, abdomen, warm


def main() -> None:
    src = np.array(Image.open(find_source()).convert("RGB"))
    h, w = src.shape[:2]
    lum = luminance(src)
    yy, xx = np.mgrid[0:h, 0:w]
    silhouette, abdomen, warm = build_silhouette(src)

    interior = ndimage.binary_erosion(silhouette, iterations=2)
    feather = (
        np.array(
            Image.fromarray((silhouette.astype(np.uint8) * 255), mode="L").filter(
                ImageFilter.GaussianBlur(radius=1.05)
            )
        ).astype(np.float32)
        / 255.0
    )
    alpha = np.where(interior, 1.0, feather)
    alpha = np.where(ndimage.binary_dilation(silhouette, iterations=2), alpha, 0.0)
    alpha = np.where(interior, 1.0, alpha)
    alpha = np.clip(alpha, 0.0, 1.0)

    holes = fill_holes(silhouette) & ~silhouette
    if holes.any() or float(alpha[interior].min()) < 0.999:
        raise RuntimeError("mascot silhouette still has interior holes")

    body = np.zeros((h, w, 4), dtype=np.uint8)
    body[:, :, :3] = src
    body[:, :, 3] = np.round(alpha * 255.0).astype(np.uint8)

    antenna_zone = yy < 360
    left_tip = largest_component(warm & (lum > 90) & antenna_zone & (xx < 400))
    right_tip = largest_component(warm & (lum > 90) & antenna_zone & (xx >= 400))
    tips = ndimage.binary_dilation(left_tip | right_tip, iterations=4)

    glow_strength = np.zeros((h, w), dtype=np.float32)
    lantern_glow = abdomen.astype(np.float32) * (smoothstep(36.0, 220.0, lum) ** 0.72)
    tip_glow = tips.astype(np.float32) * (smoothstep(40.0, 220.0, lum) ** 0.7)
    glow_strength = np.maximum(lantern_glow, tip_glow)

    glow_img = Image.fromarray(np.clip(glow_strength * 255.0, 0, 255).astype(np.uint8), mode="L")
    glow_img = glow_img.filter(ImageFilter.GaussianBlur(radius=0.8))
    glow_alpha = np.array(glow_img).astype(np.float32) / 255.0
    # Recolor only the painted lantern and antenna tips. Clip to the opaque
    # body so the mask cannot shine through missing pixels.
    glow_alpha *= silhouette.astype(np.float32)
    glow_alpha *= np.maximum(abdomen, tips).astype(np.float32)

    glow = np.zeros((h, w, 4), dtype=np.uint8)
    glow[:, :, :3] = 255
    glow[:, :, 3] = np.round(np.clip(glow_alpha, 0.0, 1.0) * 255.0).astype(np.uint8)

    body_img = Image.fromarray(body, mode="RGBA")
    glow_rgba = Image.fromarray(glow, mode="RGBA")

    bbox = body_img.getbbox()
    if not bbox:
        raise RuntimeError("mascot body became empty after background removal")
    pad = 28
    left = max(0, bbox[0] - pad)
    top = max(0, bbox[1] - pad)
    right = min(w, bbox[2] + pad)
    bottom = min(h, bbox[3] + pad)
    body_img = body_img.crop((left, top, right, bottom))
    glow_rgba = glow_rgba.crop((left, top, right, bottom))

    body_img.thumbnail((SIZE, SIZE), Image.Resampling.LANCZOS)
    glow_rgba = glow_rgba.resize(body_img.size, Image.Resampling.LANCZOS)
    body_img = pad_square(body_img)
    glow_rgba = pad_square(glow_rgba)

    for out_dir in OUT_DIRS:
        out_dir.mkdir(parents=True, exist_ok=True)
        body_path = out_dir / "firefly-body.webp"
        glow_path = out_dir / "firefly-glow.webp"
        body_img.save(body_path, "WEBP", quality=92, method=6)
        glow_rgba.save(glow_path, "WEBP", quality=92, method=6)
        print(f"wrote {body_path} {body_img.size}")
        print(f"wrote {glow_path} {glow_rgba.size}")


if __name__ == "__main__":
    main()
