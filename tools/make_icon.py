#!/usr/bin/env python3
"""Draws the Dormick icon and writes every format the packages need.

Run:  python3 tools/make_icon.py     (needs Pillow; the results are committed)

A speech bubble with five equally tall sound bars: everyone equally loud.
"""
from pathlib import Path
from PIL import Image, ImageDraw

OUT = Path(__file__).resolve().parent.parent / "client" / "assets"
S = 1024


def draw():
    top, bottom = (226, 98, 106), (176, 44, 53)
    grad = Image.new("RGB", (1, S))
    for y in range(S):
        t = y / (S - 1)
        grad.putpixel((0, y), tuple(round(a + (b - a) * t) for a, b in zip(top, bottom)))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle((40, 40, S - 40, S - 40), 200, fill=255)
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    img.paste(grad.resize((S, S)), (0, 0), mask)

    d = ImageDraw.Draw(img)
    white, red = (255, 255, 255, 255), (190, 52, 61, 255)
    d.rounded_rectangle((170, 210, 854, 700), 130, fill=white)
    d.polygon([(290, 660), (290, 850), (480, 680)], fill=white)
    for i in range(5):
        x = 290 + i * 111
        d.rounded_rectangle((x - 30, 340, x + 30, 570), 30, fill=red)
    return img


icon = draw()
icon.resize((512, 512), Image.LANCZOS).save(OUT / "icon.png", optimize=True)
icon.save(OUT / "icon.ico", sizes=[(n, n) for n in (16, 24, 32, 48, 64, 128, 256)])
icon.save(OUT / "icon.icns")
# Raw pixels for glfwSetWindowIcon, so the app does not need a PNG reader.
(OUT / "icon48.rgba").write_bytes(icon.resize((48, 48), Image.LANCZOS).tobytes())
