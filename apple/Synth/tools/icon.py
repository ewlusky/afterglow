#!/usr/bin/env python3
# The synth's icon, drawn with the pen of the two apps' icons (apple/tools/icons.py) into its asset catalogue.
# SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
#
#   python3 apple/Synth/tools/icon.py            (needs Pillow; run it again after a change here)
#
# The picture of its filter as the screen draws it, dots under a line that rises and falls, and at the line's top the
# light one that a finger takes hold of.
import os
import sys

APPLE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
sys.path.insert(0, os.path.join(APPLE, 'tools'))
from icons import CREAM, IRIS, SIZE, Image, dots, ground, light, mix  # noqa: E402

LINE = [4, 4, 5, 6, 3, 1]                 # how high the line stands over each column, in dots
STEP, MOST, HOLD = 128, 56, 80            # between two dots; the largest one; the one to take hold of


def synth():
    left = (SIZE - STEP * (len(LINE) - 1)) / 2
    foot = (SIZE + STEP * (max(LINE) - 1)) / 2
    ds = []
    for i, high in enumerate(LINE):
        for j in range(high):
            k = max(0.36, 1 - 0.13 * (high - 1 - j))          # smaller and darker the deeper it lies
            ds.append((left + STEP * i, foot - STEP * j, MOST * k, mix(mix((0x20, 0x1B, 0x27), IRIS, 0.35), IRIS, k)))
    top = LINE.index(max(LINE))
    at = (left + STEP * top, foot - STEP * (LINE[top] - 1))
    im = light(ground(), [(x, y, r * 1.35, c) for x, y, r, c in ds], 0.5, 40)
    im = light(im, [(*at, HOLD * 1.4, CREAM)], 0.45, 50)
    dots(im, ds)
    dots(im, [(*at, HOLD, CREAM)])
    return im


if __name__ == '__main__':
    path = os.path.join(APPLE, 'Synth', 'App', 'Assets.xcassets', 'AppIcon.appiconset', 'icon-1024.png')
    synth().resize((SIZE, SIZE), Image.LANCZOS).save(path, optimize=True)      # (RGB: the App Store takes no see-through icon)
    print(os.path.normpath(path))
