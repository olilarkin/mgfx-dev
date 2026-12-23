#!/usr/bin/env python3
"""Makes DejaVuSans-Symbols.ttf, the font web builds look in for symbols.

A page has no system fonts, so a web build embeds the ones it uses
(MGFX_WEB_FONTS and MGFX_WEB_FALLBACK_FONTS in CMakeLists.txt). The default
faces have few symbols. This keeps the symbol blocks of DejaVu Sans and drops
the rest: its letters, which the default faces have, are most of its 740 KB,
and its few emoji are left to the emoji font.
The result has a family name of its own, as it is no longer DejaVu Sans.

    python3 make_symbol_font.py <DejaVuSans.ttf> [<output.ttf>]

Needs fontTools (pip install fonttools). DejaVu Sans comes from
https://dejavu-fonts.github.io; its licence is in LICENSE_DEJAVU.txt.
"""

import os
import sys

from fontTools import subset
from fontTools.ttLib import TTFont

FAMILY = "DejaVu Sans Symbols"
POSTSCRIPT_NAME = "DejaVuSans-Symbols"

# General Punctuation to Miscellaneous Symbols and Arrows (arrows, mathematical
# operators, box drawing, shapes, dingbats, Braille), the replacement character,
# and the game pieces outside the basic plane (dominoes, playing cards)
RANGES = [(0x2000, 0x2BFF), (0xFFFD, 0xFFFD), (0x1F030, 0x1F093), (0x1F0A0, 0x1F0F5)]

# The emoji among those are left to the emoji font (MGFX_WEB_EMOJI_FONTS), or
# a line of text would have some in this font's style and some in that one's.
# These are the characters that are emoji unless the text says otherwise:
# Emoji_Presentation in Unicode's emoji-data.txt, as far as the ranges above go.
EMOJI = [
    (0x231A, 0x231B), (0x23E9, 0x23EC), (0x23F0, 0x23F0), (0x23F3, 0x23F3), (0x25FD, 0x25FE),
    (0x2614, 0x2615), (0x2648, 0x2653), (0x267F, 0x267F), (0x2693, 0x2693), (0x26A1, 0x26A1),
    (0x26AA, 0x26AB), (0x26BD, 0x26BE), (0x26C4, 0x26C5), (0x26CE, 0x26CE), (0x26D4, 0x26D4),
    (0x26EA, 0x26EA), (0x26F2, 0x26F3), (0x26F5, 0x26F5), (0x26FA, 0x26FA), (0x26FD, 0x26FD),
    (0x2705, 0x2705), (0x270A, 0x270B), (0x2728, 0x2728), (0x274C, 0x274C), (0x274E, 0x274E),
    (0x2753, 0x2755), (0x2757, 0x2757), (0x2795, 0x2797), (0x27B0, 0x27B0), (0x27BF, 0x27BF),
    (0x2B1B, 0x2B1C), (0x2B50, 0x2B50), (0x2B55, 0x2B55), (0x1F0CF, 0x1F0CF),
]


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    source = sys.argv[1]
    output = sys.argv[2] if len(sys.argv) == 3 else os.path.join(
        os.path.dirname(os.path.abspath(__file__)), POSTSCRIPT_NAME + ".ttf")

    # The same input gives the same file: keep the font's own timestamp
    font = TTFont(source, recalcTimestamp=False)

    options = subset.Options()
    options.layout_features = []   # symbols are not kerned or joined
    options.hinting = False
    options.name_IDs = ["*"]       # the copyright and licence text stay in the font
    options.notdef_outline = True
    options.drop_tables += ["MATH", "FFTM"]
    subsetter = subset.Subsetter(options)
    emoji = {c for first, last in EMOJI for c in range(first, last + 1)}
    subsetter.populate(unicodes=[c for first, last in RANGES for c in range(first, last + 1)
                                 if c not in emoji])
    subsetter.subset(font)

    names = font["name"]
    version = names.getDebugName(5)
    for record in names.names:
        if record.nameID in (1, 4, 16):
            record.string = FAMILY
        elif record.nameID == 3:
            record.string = f"{FAMILY} ({version})"
        elif record.nameID == 6:
            record.string = POSTSCRIPT_NAME

    font.save(output)
    print(f"{output}: {len(font.getBestCmap())} characters, {os.path.getsize(output)} bytes")


if __name__ == "__main__":
    main()
