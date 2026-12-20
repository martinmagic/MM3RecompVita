#!/usr/bin/env python3
"""Generate original CC0/open-source PlayStation Vita LiveArea 8-bit indexed PNG assets.

All artwork is procedurally generated (no copyrighted game cover art or assets).
Typography uses the OFL-licensed Lato font when available, falling back to Pillow's default.
"""
import argparse
import math
import os
import sys

try:
    from PIL import Image, ImageDraw, ImageFont
except ImportError:
    print("Pillow (PIL) is required to generate Vita LiveArea PNGs", file=sys.stderr)
    sys.exit(1)


def save_vita_png(img: Image.Image, path: str) -> None:
    os.makedirs(os.path.dirname(path), exist_ok=True)
    # PS Vita LiveArea requires 8-bit indexed PNGs (mode 'P').
    pal = img.convert("RGB").quantize(colors=256, method=Image.Quantize.MEDIANCUT)
    pal.save(path, format="PNG", optimize=True)


def load_font(font_path: str, size: int) -> ImageFont.ImageFont:
    if font_path and os.path.isfile(font_path):
        try:
            return ImageFont.truetype(font_path, size)
        except OSError:
            pass
    return ImageFont.load_default()


def draw_vertical_gradient(img: Image.Image, top_rgb, bot_rgb) -> None:
    w, h = img.size
    draw = ImageDraw.Draw(img)
    for y in range(h):
        t = y / max(1, h - 1)
        r = int(top_rgb[0] + (bot_rgb[0] - top_rgb[0]) * t)
        g = int(top_rgb[1] + (bot_rgb[1] - top_rgb[1]) * t)
        b = int(top_rgb[2] + (bot_rgb[2] - top_rgb[2]) * t)
        draw.line([(0, y), (w, y)], fill=(r, g, b))


def draw_radial_glow(base: Image.Image, cx: int, cy: int, radius: int, color_rgb, strength: float = 0.65) -> Image.Image:
    w, h = base.size
    px = base.load()
    r2 = float(radius * radius)
    x0 = max(0, cx - radius)
    x1 = min(w, cx + radius + 1)
    y0 = max(0, cy - radius)
    y1 = min(h, cy + radius + 1)
    cr, cg, cb = color_rgb
    for y in range(y0, y1):
        dy2 = (y - cy) ** 2
        for x in range(x0, x1):
            d2 = (x - cx) ** 2 + dy2
            if d2 >= r2:
                continue
            f = (1.0 - math.sqrt(d2) / radius) ** 2 * strength
            br, bg, bb = px[x, y]
            px[x, y] = (
                min(255, int(br + cr * f)),
                min(255, int(bg + cg * f)),
                min(255, int(bb + cb * f)),
            )
    return base


def draw_circuit_grid(draw: ImageDraw.ImageDraw, w: int, h: int, step: int, color, accent) -> None:
    for x in range(0, w, step):
        draw.line([(x, 0), (x, h)], fill=color, width=1)
    for y in range(0, h, step):
        draw.line([(0, y), (w, y)], fill=color, width=1)
    # Minimal geometric circuit nodes & traces.
    for x in range(step, w - step, step * 3):
        for y in range(step, h - step, step * 2):
            if ((x // step) + (y // step)) % 2 == 0:
                draw.rectangle([x - 2, y - 2, x + 2, y + 2], fill=accent)


def draw_energy_emblem(draw: ImageDraw.ImageDraw, cx: int, cy: int, r: int) -> None:
    # Concentric cybernetic target / energy core rings (100% original geometric art).
    draw.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(40, 175, 255), width=max(2, r // 14))
    r2 = int(r * 0.80)
    draw.ellipse([cx - r2, cy - r2, cx + r2, cy + r2], outline=(110, 225, 255), width=max(2, r // 20))
    r3 = int(r * 0.62)
    draw.ellipse([cx - r3, cy - r3, cx + r3, cy + r3], fill=(10, 32, 74), outline=(255, 210, 75), width=max(2, r // 22))
    # Cardinal pixel ticks.
    tick = max(4, r // 8)
    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        x0 = cx + dx * (r2 + 2)
        y0 = cy + dy * (r2 + 2)
        x1 = cx + dx * (r + tick // 2)
        y1 = cy + dy * (r + tick // 2)
        draw.line([(x0, y0), (x1, y1)], fill=(150, 235, 255), width=max(2, r // 18))


def draw_centered_text(draw: ImageDraw.ImageDraw, cx: int, cy: int, text: str, font, fill, shadow=(6, 14, 34)) -> None:
    bbox = draw.textbbox((0, 0), text, font=font)
    tw = bbox[2] - bbox[0]
    th = bbox[3] - bbox[1]
    x = cx - tw // 2 - bbox[0]
    y = cy - th // 2 - bbox[1]
    if shadow is not None:
        draw.text((x + 2, y + 2), text, font=font, fill=shadow)
    draw.text((x, y), text, font=font, fill=fill)


def make_icon0(font_bold: str) -> Image.Image:
    # 128x128 Vita bubble icon: cobalt energy emblem + crisp "MM3" pixel-tech badge.
    img = Image.new("RGB", (128, 128), (8, 20, 48))
    draw_vertical_gradient(img, (10, 30, 78), (6, 14, 36))
    draw = ImageDraw.Draw(img)
    draw_circuit_grid(draw, 128, 128, 16, (16, 44, 96), (35, 110, 190))
    draw_radial_glow(img, 64, 60, 62, (35, 175, 255), 0.72)
    draw = ImageDraw.Draw(img)
    draw_energy_emblem(draw, 64, 64, 52)
    f_main = load_font(font_bold, 30)
    f_sub = load_font(font_bold, 12)
    draw_centered_text(draw, 64, 55, "MM3", f_main, (240, 250, 255))
    draw_centered_text(draw, 64, 80, "RECOMP", f_sub, (255, 215, 90))
    return img


def make_bg(font_bold: str, font_reg: str) -> Image.Image:
    # 840x500 LiveArea background: original cyber-grid horizon + emblem + clean typography.
    img = Image.new("RGB", (840, 500), (8, 18, 42))
    draw_vertical_gradient(img, (8, 24, 62), (5, 10, 26))
    draw = ImageDraw.Draw(img)
    draw_circuit_grid(draw, 840, 500, 32, (14, 36, 78), (38, 125, 210))

    # Perspective retro horizon lines in the lower third.
    horizon_y = 350
    draw.line([(0, horizon_y), (840, horizon_y)], fill=(45, 165, 245), width=2)
    for i in range(1, 9):
        y = horizon_y + int((i ** 1.6) * 6)
        if y < 500:
            draw.line([(0, y), (840, y)], fill=(18, 62, 125), width=1)
    for x in range(-280, 1121, 70):
        draw.line([(420 + (x - 420) // 4, horizon_y), (x, 500)], fill=(18, 56, 115), width=1)

    # Energy glow behind the right-side emblem.
    draw_radial_glow(img, 645, 235, 195, (30, 165, 255), 0.55)
    draw_radial_glow(img, 240, 210, 220, (20, 100, 220), 0.30)

    draw = ImageDraw.Draw(img)
    # Subtle horizontal scanlines for retro flavor.
    for y in range(0, 500, 4):
        draw.line([(0, y), (840, y)], fill=(6, 14, 32), width=1)

    # Right-side geometric energy emblem.
    draw_energy_emblem(draw, 645, 235, 122)
    f_emblem = load_font(font_bold, 64)
    f_emblem_sub = load_font(font_bold, 20)
    draw_centered_text(draw, 645, 216, "MM3", f_emblem, (240, 250, 255))
    draw_centered_text(draw, 645, 268, "6502 -> ARM", f_emblem_sub, (255, 215, 90))

    # Left-side open-source title block (leaves clear room for LiveArea gate).
    f_title = load_font(font_bold, 52)
    f_sub = load_font(font_bold, 22)
    f_meta = load_font(font_reg, 17)
    draw.text((54, 96), "MM3 RECOMP", font=f_title, fill=(6, 14, 32))
    draw.text((52, 94), "MM3 RECOMP", font=f_title, fill=(235, 248, 255))
    draw.rectangle([52, 162, 415, 166], fill=(55, 190, 255))
    draw.text((52, 178), "PLAYSTATION VITA EDITION", font=f_sub, fill=(255, 215, 90))
    draw.text((52, 216), "STATIC RECOMPILATION  |  60 FPS  |  16:9 WIDESCREEN", font=f_meta, fill=(165, 215, 250))
    draw.text((52, 246), "3-CORE ENGINE  |  SELECT + START FOR MENU", font=f_meta, fill=(125, 175, 220))
    return img


def make_startup(font_bold: str) -> Image.Image:
    # 280x158 LiveArea gate startup button.
    img = Image.new("RGB", (280, 158), (10, 24, 58))
    draw_vertical_gradient(img, (14, 42, 102), (8, 18, 46))
    draw = ImageDraw.Draw(img)
    draw_circuit_grid(draw, 280, 158, 20, (18, 52, 114), (48, 145, 230))
    draw_radial_glow(img, 140, 79, 110, (40, 185, 255), 0.55)
    draw = ImageDraw.Draw(img)

    # Outer bright cyan frame + inner subtle frame.
    draw.rectangle([0, 0, 279, 157], outline=(96, 205, 255), width=3)
    draw.rectangle([8, 8, 271, 149], outline=(38, 115, 200), width=1)

    f_title = load_font(font_bold, 30)
    f_sub = load_font(font_bold, 15)
    draw_centered_text(draw, 140, 56, "MM3 RECOMP", f_title, (240, 250, 255))
    draw.rectangle([62, 84, 218, 87], fill=(255, 210, 80))
    draw_centered_text(draw, 140, 108, "START GAME", f_sub, (150, 235, 255))
    return img


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--font-bold", default="")
    ap.add_argument("--font-regular", default="")
    args = ap.parse_args()

    save_vita_png(make_icon0(args.font_bold), os.path.join(args.out, "sce_sys", "icon0.png"))
    save_vita_png(make_bg(args.font_bold, args.font_regular), os.path.join(args.out, "sce_sys", "livearea", "contents", "bg.png"))
    save_vita_png(make_startup(args.font_bold), os.path.join(args.out, "sce_sys", "livearea", "contents", "startup.png"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
