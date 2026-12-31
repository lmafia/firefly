#!/usr/bin/env python3
"""Cut the 9-frame firefly GIF out of its dark backdrop for the web UI.

The source GIF sits on #03060b with a baked yellow floor spot. This script
flood-fills only the perimeter-connected backdrop, keeps interior features
(eyes, smile, wings, legs, lantern) fully intact, feathers the silhouette,
neutralizes the lantern so the page can recolor it, and writes a looping
animated WebP plus a matching glow mask.
"""

from __future__ import annotations

from collections import deque
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
SRC_CANDIDATES = [
    ROOT / "src" / "assets" / "firefly-animated.gif",
    Path("/tmp/firefly-gif/firefly-animated.gif"),
    Path("/home/ubuntu/.cursor/projects/agent-repos-firefly/uploads/firefly-animated.gif"),
]
OUT_DIR = ROOT / "public" / "mascot"
BG = np.array([3.0, 6.0, 11.0], dtype=np.float32)
FRAME_MS = 140
SIZE = 448


def find_source() -> Path:
    for path in SRC_CANDIDATES:
        if path.exists():
            return path
    raise FileNotFoundError("firefly-animated.gif not found")


def luminance(rgb: np.ndarray) -> np.ndarray:
    return 0.2126 * rgb[..., 0] + 0.7152 * rgb[..., 1] + 0.0722 * rgb[..., 2]


def dilate(mask: np.ndarray, radius: int = 1) -> np.ndarray:
    img = Image.fromarray((mask.astype(np.uint8) * 255), mode="L")
    for _ in range(max(0, radius)):
        img = img.filter(ImageFilter.MaxFilter(3))
    return np.array(img) > 127


def erode(mask: np.ndarray, radius: int = 1) -> np.ndarray:
    img = Image.fromarray((mask.astype(np.uint8) * 255), mode="L")
    for _ in range(max(0, radius)):
        img = img.filter(ImageFilter.MinFilter(3))
    return np.array(img) > 127


def flood_from_border(candidate: np.ndarray) -> np.ndarray:
    h, w = candidate.shape
    visited = np.zeros((h, w), dtype=bool)
    is_bg = np.zeros((h, w), dtype=bool)
    queue: deque[tuple[int, int]] = deque()

    def seed(x: int, y: int) -> None:
        if candidate[y, x] and not visited[y, x]:
            visited[y, x] = True
            queue.append((x, y))

    for x in range(w):
        seed(x, 0)
        seed(x, h - 1)
    for y in range(h):
        seed(0, y)
        seed(w - 1, y)

    while queue:
        x, y = queue.popleft()
        is_bg[y, x] = True
        for nx, ny in (
            (x - 1, y),
            (x + 1, y),
            (x, y - 1),
            (x, y + 1),
            (x - 1, y - 1),
            (x + 1, y - 1),
            (x - 1, y + 1),
            (x + 1, y + 1),
        ):
            if 0 <= nx < w and 0 <= ny < h and not visited[ny, nx] and candidate[ny, nx]:
                visited[ny, nx] = True
                queue.append((nx, ny))
    return is_bg


def fill_holes(fg: np.ndarray) -> np.ndarray:
    """Restore enclosed interior pixels, including near-black pupils and the smile."""
    exterior = flood_from_border(~fg)
    return fg | (~fg & ~exterior)


def fill_small_holes(fg: np.ndarray, max_area: int = 420) -> np.ndarray:
    """Fill pupils and the smile, but leave large enclosed backdrop pockets open."""
    exterior = flood_from_border(~fg)
    holes = ~fg & ~exterior
    if not holes.any():
        return fg
    h, w = fg.shape
    seen = np.zeros((h, w), dtype=bool)
    out = fg.copy()
    ys, xs = np.where(holes)
    for y, x in zip(ys.tolist(), xs.tolist()):
        if seen[y, x]:
            continue
        queue: deque[tuple[int, int]] = deque([(x, y)])
        seen[y, x] = True
        cells: list[tuple[int, int]] = []
        while queue:
            cx, cy = queue.popleft()
            cells.append((cx, cy))
            for nx, ny in ((cx - 1, cy), (cx + 1, cy), (cx, cy - 1), (cx, cy + 1)):
                if 0 <= nx < w and 0 <= ny < h and holes[ny, nx] and not seen[ny, nx]:
                    seen[ny, nx] = True
                    queue.append((nx, ny))
        if len(cells) <= max_area:
            for cx, cy in cells:
                out[cy, cx] = True
    return out


def load_frames(path: Path) -> list[np.ndarray]:
    image = Image.open(path)
    frames = []
    for index in range(getattr(image, "n_frames", 1)):
        image.seek(index)
        frames.append(np.array(image.convert("RGB")))
    if len(frames) != 9:
        raise RuntimeError(f"expected 9 frames, got {len(frames)}")
    return frames


def largest_component(mask: np.ndarray) -> np.ndarray:
    """Keep the firefly and drop detached floor or halo specks."""
    h, w = mask.shape
    seen = np.zeros((h, w), dtype=bool)
    best: list[tuple[int, int]] = []
    ys, xs = np.where(mask)
    for y, x in zip(ys.tolist(), xs.tolist()):
        if seen[y, x]:
            continue
        queue: deque[tuple[int, int]] = deque([(x, y)])
        seen[y, x] = True
        cells: list[tuple[int, int]] = []
        while queue:
            cx, cy = queue.popleft()
            cells.append((cx, cy))
            for nx, ny in ((cx - 1, cy), (cx + 1, cy), (cx, cy - 1), (cx, cy + 1)):
                if 0 <= nx < w and 0 <= ny < h and mask[ny, nx] and not seen[ny, nx]:
                    seen[ny, nx] = True
                    queue.append((nx, ny))
        if len(cells) > len(best):
            best = cells
    out = np.zeros((h, w), dtype=bool)
    for x, y in best:
        out[y, x] = True
    return out


def cutout_frame(rgb: np.ndarray) -> tuple[np.ndarray, dict[str, np.ndarray]]:
    rgb_f = rgb.astype(np.float32)
    lum = luminance(rgb_f)
    dist = np.sqrt(((rgb_f - BG) ** 2).sum(axis=2))
    height, width = lum.shape
    yy = np.arange(height)[:, None]
    xx = np.arange(width)[None, :]
    red, green, blue = rgb_f[..., 0], rgb_f[..., 1], rgb_f[..., 2]

    # The backdrop is a flat #03060b. A tight seed keeps the soft outer halo
    # from becoming a hard dark plate, while fill_holes restores pupils.
    seed = (dist > 22.0) | (lum > 28.0)
    solid = fill_small_holes(dilate(seed, 1))
    near_bg = (dist <= 18.0) & (lum <= 26.0)
    is_bg = flood_from_border(near_bg | ~dilate(solid, 1))
    fg = largest_component(fill_small_holes(~is_bg))
    if not fg.any():
        raise RuntimeError("cutout lost the firefly body")

    warm = (red + green) > (blue * 2.0 + 8.0)
    navy = (blue >= red + 3.0) & (blue + 6.0 >= green) & (lum > 14.0) & (lum < 130.0)
    wing = (
        (np.abs(red - blue) < 50.0)
        & (np.abs(green - blue) < 54.0)
        & (lum > 68.0)
        & (blue + 12.0 >= red)
        & ~navy
    )
    face = np.broadcast_to((yy > height * 0.28) & (yy < height * 0.60) & (xx < width * 0.58), fg.shape)
    blush = face & (red > green + 10.0) & (red > blue + 8.0) & (lum > 36.0) & (lum < 180.0)

    lantern_core = (
        warm
        & (lum > 188.0)
        & np.broadcast_to(yy > height * 0.48, fg.shape)
        & np.broadcast_to(xx > width * 0.36, fg.shape)
        & fg
    )
    if not lantern_core.any():
        lantern_core = warm & (lum > 150.0) & fg & np.broadcast_to(yy > height * 0.48, fg.shape)
    lantern_bottom = int(np.where(lantern_core)[0].max()) if lantern_core.any() else int(np.where(fg)[0].max()) - 24
    lantern = dilate(lantern_core, 3) & fg & warm & (lum > 70.0)

    # Legs are dark navy and continue below the lantern. The floor puddle does not.
    legs = navy & fg & np.broadcast_to(yy >= lantern_bottom - 18, fg.shape) & np.broadcast_to(xx < width * 0.62, fg.shape)
    body_keep = dilate(navy | wing | blush | lantern | legs, 1) | (fg & (lum > 34.0) & ~warm)
    floor = fg & np.broadcast_to(yy >= lantern_bottom - 2, fg.shape) & ~body_keep
    floor |= fg & np.broadcast_to(yy >= lantern_bottom + 8, fg.shape) & ~dilate(navy | legs | lantern, 2)

    # Do not fill holes after dropping the floor: the puddle sits in a pocket
    # under the lantern, and hole-filling would restore that baked spot.
    silhouette = largest_component(fg & ~floor)
    # Drop detached floor crumbs and dark halo plates that are still near the backdrop.
    plate = silhouette & (dist < 20.0) & (lum < 26.0) & ~dilate(navy | legs | lantern_core, 2)
    # Keep plate pixels only when they sit inside the solid body, not on the outer halo.
    plate &= ~erode(silhouette, 3)
    silhouette = largest_component(silhouette & ~plate)
    core = erode(silhouette, 1)
    interior = erode(core, 1)

    alpha = np.zeros((height, width), dtype=np.float32)
    alpha[silhouette] = 1.0
    rim = silhouette & ~core
    alpha[rim] = np.clip((dist[rim] - 7.0) / 20.0, 0.35, 1.0)

    # Soft natural halo only around antenna tips and the tail, not a body-wide plate.
    antenna_band = np.broadcast_to(yy < height * 0.34, fg.shape)
    tail_band = np.broadcast_to((yy > height * 0.46) & (yy < lantern_bottom + 8) & (xx > width * 0.40), fg.shape)
    halo = dilate(silhouette, 7) & ~silhouette & (antenna_band | tail_band) & (lum > 14.0)
    alpha[halo] = np.maximum(alpha[halo], np.clip((lum[halo] - 12.0) / 72.0, 0.0, 0.55))

    fade = np.clip((lantern_bottom + 10 - yy) / 10.0, 0.0, 1.0)
    floor_zone = np.broadcast_to(floor, alpha.shape)
    alpha[floor_zone] *= np.broadcast_to(fade, alpha.shape)[floor_zone]
    alpha[np.broadcast_to(yy >= lantern_bottom + 10, alpha.shape) & ~dilate(legs | navy, 1)] = 0.0

    alpha_img = Image.fromarray(np.clip(alpha * 255.0, 0, 255).astype(np.uint8), mode="L")
    alpha_img = alpha_img.filter(ImageFilter.GaussianBlur(radius=0.65))
    alpha = np.array(alpha_img).astype(np.float32) / 255.0
    alpha[interior] = 1.0
    wing_keep = dilate(wing & silhouette, 1) & silhouette
    alpha[wing_keep] = np.maximum(alpha[wing_keep], 0.96)
    alpha[floor] = 0.0
    alpha[np.broadcast_to(yy >= lantern_bottom + 10, alpha.shape) & ~dilate(legs | navy, 1)] = 0.0
    alpha[alpha < 0.035] = 0.0

    rgb_out = decontaminate(rgb_f, alpha)
    protect = interior | wing_keep | (navy & silhouette) | blush | legs
    rgb_out = bleed_edge_colors(rgb_out, alpha, protect)
    rec_lum = luminance(rgb_out.astype(np.float32))
    # Drop leftover near-black fringe outside the solid body, but keep legs and pupils.
    fringe = (alpha > 0.0) & (alpha < 0.92) & ~dilate(protect, 1) & (rec_lum < 28.0) & ~(warm & (rec_lum > 40.0))
    alpha[fringe] = 0.0
    rgb_out[alpha <= 0.0] = 0
    rgb_out = bleed_edge_colors(rgb_out, alpha, protect & (alpha > 0.9))

    rgba = np.dstack([rgb_out, np.clip(np.round(alpha * 255.0), 0, 255).astype(np.uint8)])
    feats = {
        "navy": navy,
        "wing": wing,
        "blush": blush,
        "warm": warm,
        "lantern": lantern,
        "legs": legs,
        "floor": floor,
        "silhouette": silhouette,
        "lum": lum,
    }
    return rgba, feats


def decontaminate(rgb: np.ndarray, alpha: np.ndarray) -> np.ndarray:
    """Unmix semi-transparent edge pixels from the dark backdrop color."""
    src = rgb.astype(np.float32)
    a = np.clip(alpha, 1e-3, 1.0)[..., None]
    recovered = (src - (1.0 - a) * BG) / a
    out = src.copy()
    edge = (alpha > 0.0) & (alpha < 0.995)
    out[edge] = recovered[edge]
    return np.clip(np.round(out), 0, 255).astype(np.uint8)


def bleed_edge_colors(rgb: np.ndarray, alpha: np.ndarray, core: np.ndarray) -> np.ndarray:
    """Replace fringe RGB with nearby body color so magenta checks stay fringe-free."""
    out = rgb.astype(np.float32).copy()
    known = core & (alpha > 0.90)
    if not known.any():
        known = alpha > 0.90
    for _ in range(10):
        weight = np.array(
            Image.fromarray((known.astype(np.uint8) * 255), mode="L").filter(ImageFilter.BoxBlur(1))
        ).astype(np.float32)
        grown = weight > 8
        frontier = grown & ~known & (alpha > 0.02)
        if not frontier.any():
            break
        for channel in range(3):
            premul = np.array(
                Image.fromarray(np.clip(out[..., channel] * known, 0, 255).astype(np.uint8), mode="L").filter(
                    ImageFilter.BoxBlur(1)
                )
            ).astype(np.float32)
            avg = np.divide(premul * 255.0, np.maximum(weight, 1.0))
            out[..., channel][frontier] = avg[frontier]
        known |= frontier
    rim = (alpha > 0.02) & (alpha < 0.995) & ~core
    mixed = rgb.astype(np.float32)
    mixed[rim] = out[rim]
    dark = rim & (luminance(mixed) < 36.0)
    mixed[dark] = np.maximum(mixed[dark], out[dark])
    return np.clip(np.round(mixed), 0, 255).astype(np.uint8)


def glow_and_body(rgba: np.ndarray, feats: dict[str, np.ndarray]) -> tuple[Image.Image, Image.Image]:
    rgb = rgba[..., :3].astype(np.float32)
    alpha = rgba[..., 3].astype(np.float32) / 255.0
    lum = luminance(rgb)
    red, green, blue = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    height, width = lum.shape
    yy = np.arange(height)[:, None]
    xx = np.arange(width)[None, :]

    wing = feats["wing"]
    blush = feats["blush"]
    navy = feats["navy"]
    legs = feats["legs"]
    lantern = feats["lantern"]
    warm = (red + green) > (blue * 2.0 + 8.0)

    antenna_tips = (
        np.broadcast_to(yy < height * 0.32, alpha.shape)
        & warm
        & (lum > 70.0)
        & (alpha > 0.08)
        & ~navy
    )
    antenna_tips = dilate(antenna_tips, 2) & np.broadcast_to(yy < height * 0.36, alpha.shape) & (alpha > 0.04) & ~navy

    wing_like = wing | (
        (np.abs(red - blue) < 48.0)
        & (np.abs(green - blue) < 52.0)
        & (lum > 70.0)
        & (blue + 12.0 >= red)
        & ~navy
        & ~blush
    )
    abdomen = dilate(lantern, 10) & ~wing_like & ~blush & ~navy & ~legs & (alpha > 0.08)
    abdomen |= (
        np.broadcast_to((yy > height * 0.50) & (xx > width * 0.42), alpha.shape)
        & warm
        & (lum > 48.0)
        & ~wing_like
        & ~navy
        & ~legs
        & ~blush
        & (alpha > 0.04)
    )
    glow_zone = antenna_tips | abdomen

    glow_w = np.zeros((height, width), dtype=np.float32)
    glow_w[glow_zone] = np.clip((lum[glow_zone] - 28.0) / 180.0, 0.10, 1.0) ** 0.72
    bloom = dilate(glow_zone, 4) & ~dilate(wing_like, 2) & ~dilate(navy | legs, 1) & ~blush & (alpha > 0.03)
    glow_w[bloom] = np.maximum(glow_w[bloom], np.clip((lum[bloom] - 18.0) / 170.0, 0.0, 0.38))
    glow_w *= np.clip(alpha * 1.05, 0.0, 1.0)
    glow_w[dilate(wing_like, 2)] = 0.0
    glow_w[blush] = 0.0
    glow_w[navy | legs] = 0.0
    glow_w[feats["floor"]] = 0.0
    glow_w[~(glow_zone | bloom)] = 0.0

    body = rgb.copy()
    shade = 28.0 + lum * 0.20
    neutral = np.stack(
        [
            np.clip(shade * 0.92, 22, 108),
            np.clip(shade * 0.98, 24, 114),
            np.clip(shade * 1.12, 30, 128),
        ],
        axis=2,
    )
    mix = np.clip(glow_w * 1.15, 0.0, 1.0)[..., None]
    body = body * (1.0 - mix) + neutral * mix

    body_img = Image.fromarray(
        np.dstack([np.clip(body, 0, 255).astype(np.uint8), rgba[..., 3]]),
        mode="RGBA",
    )
    glow_alpha = np.clip(glow_w * 255.0, 0, 255).astype(np.uint8)
    glow_img = Image.fromarray(
        np.dstack(
            [
                np.full((height, width), 255, dtype=np.uint8),
                np.full((height, width), 255, dtype=np.uint8),
                np.full((height, width), 255, dtype=np.uint8),
                glow_alpha,
            ]
        ),
        mode="RGBA",
    )
    return body_img, glow_img


def union_bbox(images: list[Image.Image], pad: int = 14) -> tuple[int, int, int, int]:
    boxes = [im.getbbox() for im in images]
    boxes = [box for box in boxes if box]
    if not boxes:
        raise RuntimeError("all frames became empty after cutout")
    left = min(box[0] for box in boxes)
    top = min(box[1] for box in boxes)
    right = max(box[2] for box in boxes)
    bottom = max(box[3] for box in boxes)
    width, height = images[0].size
    return (
        max(0, left - pad),
        max(0, top - pad),
        min(width, right + pad),
        min(height, bottom + pad),
    )


def resize_rgba(image: Image.Image, size: tuple[int, int]) -> Image.Image:
    if image.size == size:
        return image
    arr = np.array(image).astype(np.float32)
    alpha = arr[..., 3:4] / 255.0
    prem = arr.copy()
    prem[..., :3] *= alpha
    channels = []
    for index in range(4):
        channel = Image.fromarray(prem[..., index], mode="F")
        channel = channel.resize(size, Image.Resampling.LANCZOS)
        channels.append(np.array(channel, dtype=np.float32))
    resized = np.stack(channels, axis=2)
    out_a = np.clip(resized[..., 3:4] / 255.0, 0.0, 1.0)
    safe = np.clip(out_a, 1e-6, 1.0)
    resized[..., :3] = np.clip(resized[..., :3] / safe, 0.0, 255.0)
    resized[..., :3][resized[..., 3] < 1.0] = 0.0
    resized[..., 3] = np.clip(resized[..., 3], 0.0, 255.0)
    return Image.fromarray(np.clip(np.round(resized), 0, 255).astype(np.uint8), mode="RGBA")


def save_animated(frames: list[Image.Image], path: Path, quality: int) -> None:
    frames[0].save(
        path,
        format="WEBP",
        save_all=True,
        append_images=frames[1:],
        duration=[FRAME_MS] * len(frames),
        loop=0,
        quality=quality,
        method=6,
        minimize_size=False,
    )


def drop_specks(image: Image.Image, min_area: int = 28) -> Image.Image:
    arr = np.array(image)
    alpha = arr[..., 3]
    mask = alpha > 18
    h, w = mask.shape
    seen = np.zeros((h, w), dtype=bool)
    keep = np.zeros((h, w), dtype=bool)
    ys, xs = np.where(mask)
    for y, x in zip(ys.tolist(), xs.tolist()):
        if seen[y, x]:
            continue
        queue: deque[tuple[int, int]] = deque([(x, y)])
        seen[y, x] = True
        cells: list[tuple[int, int]] = []
        while queue:
            cx, cy = queue.popleft()
            cells.append((cx, cy))
            for nx, ny in ((cx - 1, cy), (cx + 1, cy), (cx, cy - 1), (cx, cy + 1)):
                if 0 <= nx < w and 0 <= ny < h and mask[ny, nx] and not seen[ny, nx]:
                    seen[ny, nx] = True
                    queue.append((nx, ny))
        if len(cells) >= min_area:
            for cx, cy in cells:
                keep[cy, cx] = True
    arr[..., 3] = np.where(keep, alpha, 0)
    arr[arr[..., 3] == 0] = 0
    return Image.fromarray(arr, mode="RGBA")


def defringe(image: Image.Image) -> Image.Image:
    """Push interior color into the feathered rim so magenta checks stay fringe-free."""
    image = drop_specks(image)
    arr = np.array(image)
    alpha = arr[..., 3].astype(np.float32) / 255.0
    rgb = arr[..., :3]
    core = alpha >= 0.94
    bled = bleed_edge_colors(rgb, alpha, core).astype(np.float32)
    lum = luminance(bled)
    rim = (alpha > 0.02) & (alpha < 0.98)
    # Feather dark outer shading so the silhouette dissolves instead of ending on a hard plate.
    dark_rim = rim & (lum < 46.0) & ~erode(core, 1)
    alpha[dark_rim] *= np.clip((lum[dark_rim] - 16.0) / 30.0, 0.15, 1.0)
    drop = (alpha > 0.0) & (alpha < 0.72) & (lum < 28.0) & ~dilate(core, 1)
    alpha[drop] = 0.0
    # Close pinholes created by the fringe cleanup, without reopening the backdrop.
    solid = fill_small_holes(alpha > 0.45, max_area=80)
    newly = solid & (alpha < 0.45)
    alpha[newly] = 1.0
    bled = bleed_edge_colors(np.clip(bled, 0, 255).astype(np.uint8), alpha, (alpha >= 0.94) & ~newly).astype(np.float32)
    bled[alpha <= 0.0] = 0.0
    out = np.dstack(
        [
            np.clip(np.round(bled), 0, 255).astype(np.uint8),
            np.clip(np.round(alpha * 255.0), 0, 255).astype(np.uint8),
        ]
    )
    return drop_specks(Image.fromarray(out, mode="RGBA"))


def _fit_square(images: list[Image.Image]) -> list[Image.Image]:
    width, height = images[0].size
    side = max(width, height)
    if side > SIZE:
        scale = SIZE / side
        new_size = (max(1, int(round(width * scale))), max(1, int(round(height * scale))))
        images = [resize_rgba(im, new_size) for im in images]
        width, height = images[0].size
        side = max(width, height)
    canvases = []
    for im in images:
        canvas = Image.new("RGBA", (side, side), (0, 0, 0, 0))
        canvas.paste(im, ((side - width) // 2, (side - height) // 2), im)
        canvases.append(canvas)
    return canvases


def interior_holes(alpha: np.ndarray) -> int:
    fg = alpha > 24
    exterior = flood_from_border(~fg)
    return int(((~fg) & ~exterior).sum())


def main() -> None:
    source = find_source()
    raw_frames = load_frames(source)
    bodies: list[Image.Image] = []
    glows: list[Image.Image] = []
    cutouts: list[Image.Image] = []

    for rgb in raw_frames:
        rgba, feats = cutout_frame(rgb)
        body, glow = glow_and_body(rgba, feats)
        cutouts.append(Image.fromarray(rgba, mode="RGBA"))
        bodies.append(body)
        glows.append(glow)

    box = union_bbox(cutouts, pad=12)
    bodies = [im.crop(box) for im in bodies]
    glows = [im.crop(box) for im in glows]
    cutouts = [im.crop(box) for im in cutouts]

    bodies = [defringe(im) for im in _fit_square(bodies)]
    glows = _fit_square(glows)
    cutouts = _fit_square(cutouts)

    for index, image in enumerate(bodies):
        holes = interior_holes(np.array(image)[..., 3])
        if holes > 80:
            raise RuntimeError(f"frame {index} has {holes} interior holes")
        if holes:
            print(f"note: frame {index} has {holes} tiny interior gaps")

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    animated_path = OUT_DIR / "firefly-animated.webp"
    glow_path = OUT_DIR / "firefly-glow.webp"
    still_path = OUT_DIR / "firefly-body.webp"
    glow_still_path = OUT_DIR / "firefly-glow-still.webp"
    save_animated(bodies, animated_path, quality=95)
    save_animated(glows, glow_path, quality=92)
    bodies[0].save(still_path, "WEBP", quality=95, method=6)
    glows[0].save(glow_still_path, "WEBP", quality=95, method=6)

    print(f"source {source}")
    print(f"crop {box} -> {bodies[0].size}")
    for path in (animated_path, glow_path, still_path, glow_still_path):
        print(f"wrote {path} ({path.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
