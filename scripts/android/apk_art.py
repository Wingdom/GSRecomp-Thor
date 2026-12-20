"""The APK's own pictures, made at build time (GSRecomp-Thor).

- shell(): the blank cartridge for the picker, drawn here from rectangles; no
  photo or render of a real cartridge, no marks. The label well is
  cartridge_art.h's kShellLabel, left black for the ROM's label.
- ribbon(): the "RECOMPILED" ribbon cut out of upstream's
  assets/launcher_logo.png, without the Golden Sun wordmark above it. It is the
  picker's logo, the app icon and the TV banner.

    python3 scripts/android/apk_art.py OUT_DIR   # writes both, to look at
"""
from __future__ import annotations

import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageChops

SHELL_SIZE = (180, 127)
SHELL_LABEL = (25, 34, 155, 107)  # cartridge_art.h kShellLabel; x1/y1 exclusive


def shell() -> Image.Image:
    s = 4  # drawn 4x, then reduced: smooth edges
    w, h = SHELL_SIZE[0] * s, SHELL_SIZE[1] * s
    im = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)

    def box(x0, y0, x1, y1):  # shell pixels, x1/y1 inclusive
        return (x0 * s, y0 * s, (x1 + 1) * s - 1, (y1 + 1) * s - 1)

    # Body: a top tab with shoulders, then the full-width body.
    d.rounded_rectangle(box(10, 0, 169, 20), radius=5 * s, fill=(70, 72, 75, 255))
    d.rounded_rectangle(box(0, 9, 179, 126), radius=9 * s, fill=(70, 72, 75, 255))
    d.rounded_rectangle(box(1, 10, 178, 125), radius=8 * s, fill=(84, 86, 89, 255))
    d.rounded_rectangle(box(11, 1, 168, 18), radius=4 * s, fill=(84, 86, 89, 255))
    d.rectangle(box(2, 11, 177, 12), fill=(98, 100, 103, 255))  # top light
    d.rectangle(box(12, 2, 167, 3), fill=(98, 100, 103, 255))
    # Grip ridges on the tab.
    for y in (8, 13):
        d.rectangle(box(40, y, 139, y), fill=(66, 68, 71, 255))
        d.rectangle(box(40, y + 1, 139, y + 1), fill=(96, 98, 101, 255))
    # Label well, its 1-px dark border, and the black label.
    d.rounded_rectangle(box(18, 27, 161, 114), radius=4 * s, fill=(62, 64, 67, 255))
    im = im.resize(SHELL_SIZE, Image.LANCZOS)
    d = ImageDraw.Draw(im)
    x0, y0, x1, y1 = SHELL_LABEL
    d.rectangle((x0 - 1, y0 - 1, x1, y1), fill=(28, 29, 31, 255))
    d.rectangle((x0, y0, x1 - 1, y1 - 1), fill=(0, 0, 0, 255))
    return im


def _small_components(im: Image.Image, below: int) -> None:
    p = im.load()
    w, h = im.size
    seen = bytearray(w * h)
    for y0 in range(h):
        for x0 in range(w):
            if seen[y0 * w + x0] or p[x0, y0][3] == 0:
                continue
            seen[y0 * w + x0] = 1
            stack, comp = [(x0, y0)], []
            while stack:
                x, y = stack.pop()
                comp.append((x, y))
                for dx in (-1, 0, 1):
                    for dy in (-1, 0, 1):
                        u, v = x + dx, y + dy
                        if 0 <= u < w and 0 <= v < h and not seen[v * w + u] and p[u, v][3]:
                            seen[v * w + u] = 1
                            stack.append((u, v))
            if len(comp) < below:
                for x, y in comp:
                    p[x, y] = (0, 0, 0, 0)


def ribbon(logo_path: Path) -> Image.Image:
    """The ribbon of the 960x484 logo: its gold letters and dark outline,
    taken by colour, cracks opened away, holes filled; then the stone and the
    sun's edge that touch it are cleared by hand-measured boxes."""
    src = Image.open(logo_path).convert("RGBA")
    if src.size != (960, 484):
        raise SystemExit(f"{logo_path}: expected 960x484, got {src.size}")
    crop = (140, 340, 860, 484)
    im = src.crop(crop)
    w, h = im.size
    p = im.load()
    mask = Image.new("L", (w, h), 0)
    m = mask.load()
    for y in range(h):
        for x in range(w):
            r, g, b, a = p[x, y]
            if a < 128:
                continue
            gold = r > 180 and g > 110 and b < 60 and r - b > 150
            dark = r + g + b < 170 and r >= g >= b - 10
            if gold or dark:
                m[x, y] = 255
    mask = mask.filter(ImageFilter.MinFilter(5)).filter(ImageFilter.MaxFilter(5))
    ImageDraw.floodfill(mask, (300 - crop[0], 440 - crop[1]), 128)  # the R
    mask = mask.point(lambda v: 255 if v == 128 else 0)
    ImageDraw.floodfill(mask, (0, h - 1), 64)
    mask = mask.point(lambda v: 0 if v == 64 else 255)
    mask = ImageChops.multiply(mask, im.getchannel("A"))
    im.putalpha(mask)
    im = im.crop(im.getbbox())
    # Boxes in the ribbon's own coordinates (667x131 before this step).
    d = ImageDraw.Draw(alpha := im.getchannel("A"))
    for r in ((390, 0, 520, 35), (270, 0, 345, 35), (596, 0, 700, 66), (596, 93, 700, 150)):
        d.rectangle(r, fill=0)
    im.putalpha(alpha)
    im = im.crop(im.getbbox())
    p = im.load()
    for y in range(im.height):
        for x in range(540, im.width):
            r, g, b, a = p[x, y]
            if not a:
                continue
            red = r > 120 and g < 70 and b < 70 and r > 2 * g
            tan = r + g + b >= 170 and b >= 40 and g < 175
            if ((x >= 572 and y >= 80) or (red and y < 62) or (x >= 563 and y >= 74 and tan)
                    or (x >= 572 and y >= 66 and tan) or (575 <= x <= 598 and y <= 56)):
                p[x, y] = (0, 0, 0, 0)
    _small_components(im, 400)
    return im.crop(im.getbbox())


def icon_foreground(rib: Image.Image) -> Image.Image:
    """432x432 adaptive-icon foreground: the ribbon across the safe zone."""
    fg = Image.new("RGBA", (432, 432), (0, 0, 0, 0))
    width = 300
    r = rib.resize((width, round(rib.height * width / rib.width)), Image.LANCZOS)
    fg.alpha_composite(r, ((432 - r.width) // 2, (432 - r.height) // 2))
    return fg


def tv_banner(rib: Image.Image) -> Image.Image:
    banner = Image.new("RGBA", (320, 180), (10, 22, 32, 255))
    r = rib.resize((280, round(rib.height * 280 / rib.width)), Image.LANCZOS)
    banner.alpha_composite(r, ((320 - r.width) // 2, (180 - r.height) // 2))
    return banner


if __name__ == "__main__":
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    root = Path(__file__).resolve().parents[2]
    shell().save(out / "cartridge_shell.png")
    rib = ribbon(root / "assets" / "launcher_logo.png")
    rib.save(out / "ribbon.png")
    icon_foreground(rib).save(out / "ic_launcher_foreground.png")
    tv_banner(rib).save(out / "tv_banner.png")
    print(rib.size)
