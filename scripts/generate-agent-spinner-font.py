#!/usr/bin/env python3
"""Draws app/LinuxRunnerActivity/AgentSpinner.ttf (needs fonttools).

Live Activities cannot run animations, but the system redraws a timer text
every second. In this font the digits are the ten frames of a pulsing star, and
only the last character of the timer is visible, so the timer becomes a spinner.
"""
import math, pathlib
from fontTools.feaLib.builder import addOpenTypeFeaturesFromString
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

EM, C, MIDDLE = 1000, 500, 350
def polygon(pen, points):
    pen.moveTo(points[0]); [pen.lineTo(p) for p in points[1:]]; pen.closePath()
def star(rays, length, inner, outer):
    """Rays from the center, `inner` wide at the center and `outer` at the round tip."""
    pen = TTGlyphPen(None)
    at = lambda a, along, across: (round(C + along * math.sin(a) + across * math.cos(a)), round(MIDDLE + along * math.cos(a) - across * math.sin(a)))
    for k in range(rays):
        a, r = 2 * math.pi * k / rays, outer / 2
        tip = [(length - r + r * math.cos(t), r * math.sin(t)) for t in (math.pi * (i / 8 - 0.5) for i in range(9))]
        polygon(pen, [at(a, 0, -inner / 2)] + [at(a, *p) for p in tip] + [at(a, 0, inner / 2)])
    return pen.glyph()
def dot(radius):
    pen = TTGlyphPen(None)
    polygon(pen, [(round(C + radius * math.sin(2 * math.pi * i / 24)), round(MIDDLE + radius * math.cos(2 * math.pi * i / 24))) for i in range(24)])
    return pen.glyph()

grow = [dot(95), star(4, 260, 60, 110), star(8, 320, 50, 70), star(6, 370, 150, 60), star(6, 410, 70, 130), star(8, 440, 90, 120)]
frames = grow + grow[-2:0:-1]
digits = "zero one two three four five six seven eight nine".split()
glyphs = {".notdef": TTGlyphPen(None).glyph(), "hidden": TTGlyphPen(None).glyph(), "colon": TTGlyphPen(None).glyph(), **dict(zip(digits, frames))}
font = FontBuilder(EM, isTTF=True)
font.setupGlyphOrder(list(glyphs))
font.setupCharacterMap({ord(":"): "colon", **{ord(str(i)): name for i, name in enumerate(digits)}})
font.setupGlyf(glyphs)
table = font.font["glyf"]
font.setupHorizontalMetrics({name: (EM if name in digits else 0, getattr(table[name], "xMin", 0)) for name in glyphs})
font.setupHorizontalHeader(ascent=850, descent=-150)
font.setupOS2(sTypoAscender=850, sTypoDescender=-150, usWinAscent=850, usWinDescent=150)
font.setupNameTable({"familyName": "AgentSpinner", "styleName": "Regular", "psName": "AgentSpinner", "fullName": "AgentSpinner", "uniqueFontIdentifier": "AgentSpinner"})
font.setupPost()
font.setupHead(unitsPerEm=EM, created=0, modified=0)
font.font.recalcTimestamp = False
addOpenTypeFeaturesFromString(font.font, """
@digit = [%s]; @any = [@digit colon];
lookup hide { sub @digit by hidden; } hide;
feature calt { sub @digit' lookup hide @any; } calt;
feature rclt { sub @digit' lookup hide @any; } rclt;
""" % " ".join(digits))
font.save(pathlib.Path(__file__).resolve().parent.parent / "app/LinuxRunnerActivity/AgentSpinner.ttf")
