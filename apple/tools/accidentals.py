#!/usr/bin/env python3
"""Instrument Sans has no flat and no sharp, and the ones iOS puts there instead stand a space away from their letter.
This draws both in the weight of the letters and adds them to the four files in apple/Look/Fonts (OFL: a changed font is
fine, and this one has no reserved name).
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).

  python3 apple/tools/accidentals.py           (needs fontTools; run again it draws them afresh)
"""
import pathlib
from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import TTFont

FONTS = pathlib.Path(__file__).resolve().parent.parent / "Look" / "Fonts"


def sharp(stem):
    """Two upright strokes and two slanted bars, one outline and the hole in the middle."""
    v, h, slope = 14 + stem * 0.54, 22 + stem * 0.64, 0.2
    left, right = 26, 26 + 310 + stem * 0.6
    middle, apart = (left + right) / 2, (right - left) * 0.24
    a1, a2, b1, b2 = middle - apart - v / 2, middle - apart + v / 2, middle + apart - v / 2, middle + apart + v / 2
    line = lambda y: lambda x: y + slope * (x - middle)
    lb, lt, ub, ut = line(248 - h / 2), line(248 + h / 2), line(474 - h / 2), line(474 + h / 2)
    p = TTGlyphPen(None)
    outer = [(left, lb(left)), (left, lt(left)), (a1, lt(a1)), (a1, ub(a1)), (left, ub(left)), (left, ut(left)), (a1, ut(a1)),
             (a1, 728), (a2, 728), (a2, ut(a2)), (b1, ut(b1)), (b1, 772), (b2, 772), (b2, ut(b2)), (right, ut(right)), (right, ub(right)),
             (b2, ub(b2)), (b2, lt(b2)), (right, lt(right)), (right, lb(right)), (b2, lb(b2)), (b2, -6), (b1, -6), (b1, lb(b1)),
             (a2, lb(a2)), (a2, -50), (a1, -50), (a1, lb(a1))]
    for points in (outer, [(a2, lt(a2)), (b1, lt(b1)), (b1, ub(b1)), (a2, ub(a2))]):
        p.moveTo(points[0])
        for q in points[1:]:
            p.lineTo(q)
        p.closePath()
    return p, round(right + 26)


def flat(stem):
    """A stroke with a belly at its foot that runs out into a point."""
    v, fat = stem * 0.78, stem * 1.02
    x0, x1 = 44, 44 + v
    out, top = x1 + 208 + stem * 0.35, 448
    p = TTGlyphPen(None)
    p.moveTo((x0, -14))
    p.lineTo((x0, 772))
    p.lineTo((x1, 772))
    p.lineTo((x1, 384))
    p.qCurveTo((x1 + 58, top), (x1 + (out - x1) * 0.6, top))
    p.qCurveTo((out, top), (out, 316))
    p.qCurveTo((out, 206), (x1 + (out - x1) * 0.55, 108))
    p.qCurveTo((x1 + (out - x1) * 0.2, 36), (x0 + v * 0.55, -14))
    p.closePath()
    # (the hole: the belly's thickness at its right, thin where it joins the stroke)
    i, t = out - fat, top - stem * 0.78
    p.moveTo((x1, 90 + stem * 0.35))
    p.qCurveTo((x1 + (i - x1) * 0.42, 128 + stem * 0.35), (x1 + (i - x1) * 0.72, 200))
    p.qCurveTo((i, 252), (i, 306))
    p.qCurveTo((i, t), (x1 + (i - x1) * 0.55, t))
    p.qCurveTo((x1 + (i - x1) * 0.2, t), (x1, 306))
    p.closePath()
    return p, round(out + 30)


for path in sorted(FONTS.glob("InstrumentSans-*.ttf")):
    font = TTFont(path, recalcTimestamp=False)
    bounds = BoundsPen(font.getGlyphSet())
    font.getGlyphSet()[font.getBestCmap()[ord("l")]].draw(bounds)
    stem = bounds.bounds[2] - bounds.bounds[0]
    for code, name, draw in ((0x266D, "uni266D", flat), (0x266F, "uni266F", sharp)):
        pen, wide = draw(stem)
        order = font.getGlyphOrder()
        if name not in order:
            font.setGlyphOrder(order + [name])
        glyph = pen.glyph(round=round) if "round" in TTGlyphPen.glyph.__code__.co_varnames else pen.glyph()
        glyph.recalcBounds(font["glyf"])
        font["glyf"][name] = glyph
        font["hmtx"][name] = (wide, glyph.xMin)
        for table in font["cmap"].tables:
            if table.isUnicode():
                table.cmap[code] = name
        font["GDEF"].table.GlyphClassDef.classDefs[name] = 1
    for record in font["name"].names:
        if record.nameID == 5 and "flat" not in record.toUnicode():
            record.string = record.toUnicode() + "; a flat and a sharp added"
    font.save(path)
    print(path.name, "stroke", stem)
