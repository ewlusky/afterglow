#!/usr/bin/env python3
# The two apps' icons, drawn from the look's own colours (apple/Look/Ink.swift) into their asset catalogues.
# SPDX-License-Identifier: MIT – Copyright (c) 2026 Evan (ewlusky).
#
#   python3 apple/tools/icons.py            (needs Pillow; run it again after a change here)
#
# Cacophony: four instruments round one home note, each a quarter of two loops, a dot as large as it is loud.
# Atelier: the stage from above, a pad, a pad and the keys, with a finger down on each.
import math
import os
from PIL import Image, ImageChops, ImageDraw, ImageFilter

S = 3                                     # drawn so many times larger, then made smaller: smooth edges
SIZE = 1024
SUN, SKY, ORCHID, IRIS = (0xFF, 0xA9, 0x2B), (0x3F, 0xC4, 0xF0), (0xD9, 0x3E, 0xA3), (0x7A, 0x57, 0xF2)
CREAM = (0xF4, 0xEC, 0xDD)
HOT = (255, 250, 240)


def mix(a, b, k):
    return tuple(round(a[i] + (b[i] - a[i]) * k) for i in range(3))


def ground():
    small = Image.new('RGB', (64, 64))
    p = small.load()
    for y in range(64):
        for x in range(64):
            p[x, y] = mix((0x20, 0x1B, 0x27), (0x0B, 0x0A, 0x0D), min(1, math.hypot(x - 31.5, y - 31.5) / 44))
    return small.resize((SIZE * S, SIZE * S), Image.BICUBIC)


def dots(im, ds):
    q = ImageDraw.Draw(im)
    for x, y, r, c in ds:
        q.ellipse([(x - r) * S, (y - r) * S, (x + r) * S, (y + r) * S], fill=c)


def light(im, ds, strength, blur):
    """What glows throws light on the ground round it."""
    g = Image.new('RGB', (SIZE // 2, SIZE // 2))
    q = ImageDraw.Draw(g)
    for x, y, r, c in ds:
        q.ellipse([(x - r) / 2, (y - r) / 2, (x + r) / 2, (y + r) / 2], fill=mix((0, 0, 0), c, strength))
    g = g.filter(ImageFilter.GaussianBlur(blur / 2)).resize(im.size, Image.BICUBIC)
    return ImageChops.screen(im, g)


def cacophony():
    ds = []
    for radius, n, most in ((376, 20, 50), (256, 14, 44)):
        for j in range(n):
            turn = (j + 0.5) / n
            th = 2 * math.pi * turn
            loud = 0.42 + 0.58 * abs(math.sin(th * 2 + radius * 0.021)) ** 0.9
            ink = (SUN, ORCHID, IRIS, SKY)[int(turn * 4)]
            ds.append((512 + radius * math.sin(th), 512 - radius * math.cos(th), most * loud, ink))
    im = light(ground(), [(x, y, r * 1.3, c) for x, y, r, c in ds], 0.55, 34)
    im = light(im, [(512, 512, 130, CREAM)], 0.4, 50)
    dots(im, ds)
    dots(im, [(512, 512, 112, CREAM)])
    return im


def atelier():
    wide, gap = 736.0, 40.0
    left = (SIZE - wide) / 2
    pad = (wide - gap) / 2
    # x, y, width, height, its colour, dots across, dots down, where the finger is
    seats = [(left, left, pad, pad, SUN, 4, 4, 1, 2), (left + pad + gap, left, pad, pad, ORCHID, 4, 4, 2, 1),
             (left, left + pad + gap, wide, pad, SKY, 8, 4, 5, 2)]
    im = light(ground(), [(x + w / 2, y + h / 2, min(w, h) * 0.5, c) for x, y, w, h, c, *_ in seats], 0.5, 70)
    q = ImageDraw.Draw(im)
    for x, y, w, h, c, across, down, fx, fy in seats:
        q.rounded_rectangle([x * S, y * S, (x + w) * S, (y + h) * S], 76 * S, fill=c)
        inset = 22
        sx, sy = (w - 2 * inset) / across, (h - 2 * inset) / down
        for i in range(across):
            for j in range(down):
                d = math.hypot(i - fx, j - fy)
                near = math.exp(-(d / 1.15) ** 2)
                dots(im, [(x + inset + sx * (i + 0.5), y + inset + sy * (j + 0.5), 8 + 31 * near, mix(c, CREAM if d == 0 else HOT, 0.3 + 0.7 * near))])
    return im


if __name__ == '__main__':
    apple = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
    for app, draw in (('App', cacophony), ('Atelier', atelier)):
        path = os.path.join(apple, app, 'Assets.xcassets', 'AppIcon.appiconset', 'icon-1024.png')
        draw().resize((SIZE, SIZE), Image.LANCZOS).save(path, optimize=True)      # (RGB: the App Store takes no see-through icon)
        print(os.path.normpath(path))
