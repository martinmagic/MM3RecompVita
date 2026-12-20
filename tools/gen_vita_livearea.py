#!/usr/bin/env python3
"""Generate PlayStation Vita LiveArea 8-bit indexed PNG assets from boxart.tga."""
import argparse
import os
import sys

try:
    from PIL import Image, ImageDraw, ImageFilter
except ImportError:
    print("Pillow (PIL) is required to generate Vita LiveArea PNGs", file=sys.stderr)
    sys.exit(1)


def save_vita_png(img: Image.Image, path: str) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    # PS Vita LiveArea requires 8-bit indexed PNGs (mode 'P').
    pal = img.convert("RGB").quantize(colors=256, method=Image.Quantize.MEDIANCUT)
    pal.save(path, format="PNG", optimize=True)


def make_icon0(boxart: Image.Image) -> Image.Image:
    # 128x128 bubble icon: centered square crop of the box art.
    w, h = boxart.size
    side = min(w, h)
    # Bias slightly upward so the logo/character stays centered in the Vita circle.
    top = max(0, (h - side) // 4)
    left = (w - side) // 2
    crop = boxart.crop((left, top, left + side, top + side))
    return crop.resize((128, 128), Image.Resampling.LANCZOS)


def make_bg(boxart: Image.Image) -> Image.Image:
    # 840x500 LiveArea background: darkened blurred box art + sharp framed cover on right.
    canvas = Image.new("RGB", (840, 500), (10, 18, 36))
    w, h = boxart.size
    scale = max(840 / w, 500 / h)
    bw, bh = int(w * scale), int(h * scale)
    backdrop = boxart.resize((bw, bh), Image.Resampling.LANCZOS)
    bx = (bw - 840) // 2
    by = (bh - 500) // 2
    backdrop = backdrop.crop((bx, by, bx + 840, by + 500)).filter(ImageFilter.GaussianBlur(radius=12))
    # Darken backdrop for clean LiveArea readability.
    dark = Image.new("RGB", (840, 500), (8, 14, 30))
    canvas = Image.blend(backdrop, dark, 0.58)

    # Sharp cover panel on the right side.
    target_h = 410
    target_w = int(w * (target_h / h))
    cover = boxart.resize((target_w, target_h), Image.Resampling.LANCZOS)
    cx = 840 - target_w - 44
    cy = (500 - target_h) // 2
    draw = ImageDraw.Draw(canvas)
    draw.rectangle([cx - 4, cy - 4, cx + target_w + 4, cy + target_h + 4], fill=(80, 175, 255))
    canvas.paste(cover, (cx, cy))
    return canvas


def make_startup(boxart: Image.Image) -> Image.Image:
    # 280x158 LiveArea gate startup banner.
    canvas = Image.new("RGB", (280, 158), (12, 24, 52))
    w, h = boxart.size
    scale = max(280 / w, 158 / h)
    bw, bh = int(w * scale), int(h * scale)
    bg = boxart.resize((bw, bh), Image.Resampling.LANCZOS)
    bx = (bw - 280) // 2
    by = max(0, (bh - 158) // 3)
    bg = bg.crop((bx, by, bx + 280, by + 158))
    # Subtle bright cyan border around the gate button.
    draw = ImageDraw.Draw(bg)
    draw.rectangle([0, 0, 279, 157], outline=(96, 196, 255), width=3)
    return bg


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--boxart", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    boxart = Image.open(args.boxart).convert("RGB")
    save_vita_png(make_icon0(boxart), os.path.join(args.out, "sce_sys", "icon0.png"))
    save_vita_png(make_bg(boxart), os.path.join(args.out, "sce_sys", "livearea", "contents", "bg.png"))
    save_vita_png(make_startup(boxart), os.path.join(args.out, "sce_sys", "livearea", "contents", "startup.png"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
