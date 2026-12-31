#!/usr/bin/env python3
"""Export the original firefly GIF for the web UI without cutting out its backdrop.

The source frames stay intact on #03060b. This script writes a looping animated
WebP, a still fallback, and glow masks for the lantern, antenna tips, and floor
spot so the page can tint those lights without altering the body.
"""

from __future__ import annotations

import subprocess
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src" / "assets" / "firefly-animated.gif"
OUT_DIR = ROOT / "public" / "mascot"
FRAME_MS = 140


def load_frames() -> list[Image.Image]:
    gif = Image.open(SRC)
    frames = []
    for index in range(gif.n_frames):
        gif.seek(index)
        frames.append(gif.convert("RGB"))
    return frames


def glow_mask(frame: Image.Image) -> Image.Image:
    rgb = np.asarray(frame).astype(np.float32)
    red, green, blue = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    height = rgb.shape[0]
    rows = np.arange(height)[:, None]
    warm = (green > 78) & (red > 48) & (green > blue + 22) & ((red + green) > 170)
    # The baked floor spot is dimmer than the lantern, so catch it separately.
    floor = (rows > height * 0.78) & (green > 36) & (red > 28) & (green > blue + 6) & (green < 150)
    # Keep the mask on the lights. Dark body shading and eye whites stay out.
    light = np.clip((green - 60) / 140.0, 0.0, 1.0) * np.clip((green - blue - 10) / 80.0, 0.0, 1.0)
    spot = np.clip((green - 28) / 70.0, 0.0, 1.0) * np.clip((green - blue) / 36.0, 0.0, 1.0)
    alpha = np.where(warm, np.maximum(light, 0.55), 0.0)
    alpha = np.where(floor, np.maximum(alpha, spot), alpha)
    mask = Image.fromarray(np.uint8(np.clip(alpha * 255.0, 0, 255)), mode="L")
    mask = mask.filter(ImageFilter.GaussianBlur(radius=2.0))
    glow = Image.new("RGBA", frame.size, (255, 255, 255, 0))
    glow.putalpha(mask)
    return glow


def save_animated(frames: list[Image.Image], path: Path, *, lossless: bool) -> None:
    frames[0].save(
        path,
        save_all=True,
        append_images=frames[1:],
        duration=FRAME_MS,
        loop=0,
        lossless=lossless,
        quality=92,
        method=6,
    )


def export_body_webp() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    animated = OUT_DIR / "firefly-animated.webp"
    subprocess.run(
        [
            "ffmpeg",
            "-y",
            "-i",
            str(SRC),
            "-c:v",
            "libwebp",
            "-lossless",
            "1",
            "-loop",
            "0",
            "-an",
            str(animated),
        ],
        check=True,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )


def main() -> None:
    frames = load_frames()
    export_body_webp()
    frames[0].save(OUT_DIR / "firefly-body.webp", lossless=True, quality=100, method=6)

    masks = [glow_mask(frame) for frame in frames]
    save_animated(masks, OUT_DIR / "firefly-glow.webp", lossless=True)
    masks[0].save(OUT_DIR / "firefly-glow-still.webp", lossless=True, quality=100, method=6)

    for name in (
        "firefly-animated.webp",
        "firefly-body.webp",
        "firefly-glow.webp",
        "firefly-glow-still.webp",
    ):
        path = OUT_DIR / name
        print(f"{name}: {path.stat().st_size} bytes")


if __name__ == "__main__":
    main()
