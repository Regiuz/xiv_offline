"""Rebuild launcher/jobs.ttf with fontTools. The launcher only needs the font.

Original weapon and discipline symbols on a 24-unit square. Glyphs use the
private-use range starting at U+E000 plus the corresponding ClassJob ID.
"""

from pathlib import Path

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.svgLib.path import parse_path

SYMBOLS = {
    1: ("gladiator", "M4 3L13 5L13 7L6 6L6 13L9 16L7 18Q3 15 3 12Z "
        "M21 2L20 8L13 15L16 18L14 20L11 17L6 22L4 20L9 15L6 12L8 10L11 13Z"),
    2: ("pugilist", "M3 7L6 6L7 12L4 13Z M7 4L10 3L11 11L8 12Z M11 3L14 2L15 10L12 11Z "
        "M15 4L18 3L19 8L16 9Z M4 14L20 9L21 12L16 18L17 20L9 22Z"),
    3: ("marauder", "M4 20L18 2L20 4L6 22Z M7 2Q12 6 16 6L11 12Q8 11 5 15Q1 8 7 2Z "
        "M17 7L21 9L20 14L14 11Z"),
    4: ("lancer", "M12 1L18 12L13 10L13 22L11 22L11 10L6 12Z M6 14L10 12L10 17Z M18 14L14 17L14 12Z"),
    5: ("archer", "M3 2Q25 12 3 22L5 18Q18 12 5 6Z M4 6L6 8L6 16L4 18Z "
        "M1 11L16 11L16 8L23 12L16 16L16 13L1 13Z"),
    6: ("conjurer", "M11 22L11 13Q1 13 3 4Q10 5 11 11Q12 2 21 2Q21 11 14 12L14 22Z "
        "M15 16Q17 12 22 13Q21 17 15 18Z"),
    7: ("thaumaturge", "M15 2Q5 7 10 12Q15 16 21 8Q20 16 14 17L13 22L10 22L10 17Q2 14 4 8Q6 1 15 2Z "
        "M15 4L18 8L14 12L11 8Z"),
    19: ("paladin", "M3 4L12 1L21 4L20 14Q18 19 12 23Q6 19 4 14Z M11 5L11 9L6 9L6 12L11 12L11 18L13 18L13 12L18 12L18 9L13 9L13 5Z"),
    20: ("monk", "M12 2L16 9L12 16L8 9Z M2 6Q8 8 10 17Q3 15 2 6Z M22 6Q16 8 14 17Q21 15 22 6Z M2 16L12 19L22 16L16 22L8 22Z"),
    21: ("warrior", "M3 3Q8 7 11 6L11 13Q6 13 4 18Q-1 10 3 3Z M21 3Q16 7 13 6L13 13Q18 13 20 18Q25 10 21 3Z M12 1L15 5L13 6L13 22L11 22L11 6L9 5Z"),
    22: ("dragoon", "M12 1L15 10L12 23L9 10Z M1 3L8 7L9 16L5 13L6 10Z M23 3L16 7L15 16L19 13L18 10Z"),
    23: ("bard", "M2 3Q10 8 20 2L22 5L11 22L8 22Z M6 8L10 18L17 7Z M9 7L9 17L10 18L10 7Z M12 7L12 16L13 15L13 7Z"),
    24: ("whiteMage", "M12 2L15 9L12 22L9 9Z M1 5L8 9L9 13Q2 12 1 5Z M23 5L16 9L15 13Q22 12 23 5Z M4 13L9 15L10 19Z M20 13L15 15L14 19Z"),
    25: ("blackMage", "M2 15L7 12L12 2L21 6L15 7L17 12L23 15Z M5 17L10 18L10 22L7 21Z M19 17L14 18L14 22L17 21Z"),
    26: ("arcanist", "M2 4Q8 3 11 7L11 21Q7 17 2 18Z M4 8L4 10L9 12L9 10Z M22 4Q16 3 13 7L13 21Q17 17 22 18Z M20 8L15 10L15 12L20 10Z"),
    27: ("summoner", "M2 3Q6 9 10 8L7 14L4 12Z M22 3Q18 9 14 8L17 14L20 12Z M12 6L17 16L12 22L7 16Z M12 12L10 16L12 18L14 16Z"),
    28: ("scholar", "M1 11L11 14L11 22L1 18Z M23 11L13 14L13 22L23 18Z M10 1L14 1L14 5L18 5L18 8L14 8L14 12L10 12L10 8L6 8L6 5L10 5Z"),
    29: ("rogue", "M2 2L8 6L17 17L21 20L19 22L15 18L5 9Z M22 2L16 6L13 10L15 12L19 9Z M10 13L12 16L5 22L3 20Z M3 13L11 20L9 22L1 15Z M21 13L23 15L15 22L13 20Z"),
    30: ("ninja", "M12 1L15 8L22 5L18 12L23 18L15 17L12 23L9 17L1 18L6 12L2 5L9 8Z M12 9L9 12L12 15L15 12Z"),
    31: ("machinist", "M1 6L6 6L6 4L9 4L9 6L22 6L22 11L13 11L13 15L8 15L6 21L1 21L5 12L1 10Z M9 11L8 13L11 13L11 11Z M16 12L22 12L22 14L16 14Z"),
    32: ("darkKnight", "M12 1L17 7L14 14L21 11L19 17L14 17L13 22L11 22L10 17L5 17L3 11L10 14L7 7Z M12 5L11 8L12 13L13 8Z"),
    33: ("astrologian", "M12 1L15 9L23 12L15 15L12 23L9 15L1 12L9 9Z M12 9L9 12L12 15L15 12Z "
         "M3 3L8 5L5 8Z M21 3L19 8L16 5Z M3 21L5 16L8 19Z M21 21L16 19L19 16Z"),
}


def build():
    font = FontBuilder(1200, isTTF=True)
    font.font.recalcTimestamp = False
    font.font["head"].created = font.font["head"].modified = 3800000000
    glyphs = {".notdef": TTGlyphPen(None).glyph()}
    for name, path in SYMBOLS.values():
        pen = TTGlyphPen(None)
        parse_path(path, TransformPen(pen, (50, 0, 0, -50, 0, 960)))
        glyphs[name] = pen.glyph()
    font.setupGlyphOrder(list(glyphs))
    font.setupCharacterMap({0xE000 + job: name for job, (name, _) in SYMBOLS.items()})
    font.setupGlyf(glyphs)
    font.setupHorizontalMetrics({name: (1200, getattr(g, "xMin", 0)) for name, g in glyphs.items()})
    font.setupHorizontalHeader(ascent=960, descent=-240)
    font.setupNameTable({"familyName": "Party Symbols", "styleName": "Regular"})
    font.setupOS2(sTypoAscender=960, sTypoDescender=-240, usWinAscent=960, usWinDescent=240)
    font.setupPost()
    font.save(Path(__file__).resolve().parents[1] / "launcher" / "jobs.ttf")


if __name__ == "__main__":
    build()
