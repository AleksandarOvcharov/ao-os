#!/usr/bin/env python3
"""Makes kernel/aode/termfont.c, the letters of the terminal's window, from DejaVu Sans Mono.
Run it by hand to change the font; the build does not need it. Needs Pillow.
Usage: python tools/termfont.py DejaVuSansMono.ttf
"""
import os, sys
os.environ["FREETYPE_PROPERTIES"] = "truetype:interpreter-version=35"    # stems on whole pixels: sharp letters
from PIL import Image, ImageDraw, ImageFont

W, H, SIZE = 9, 18, 15
LOW = "\0☺☻♥♦♣♠•◘○◙♂♀♪♫☼►◄↕‼¶§▬↨↑↓→←∟↔▲▼"             # what the PC font has below the space

font = ImageFont.truetype(sys.argv[1], SIZE, layout_engine=ImageFont.Layout.BASIC)
assert font.getlength("M") == W and sum(font.getmetrics()) == H
out = ["/* The letters of the terminal's window, made by tools/termfont.py from DejaVu Sans Mono.",
       " * Copyright (c) 2003 by Bitstream, Inc. All Rights Reserved. Bitstream Vera is a trademark of",
       " * Bitstream, Inc. DejaVu changes are in public domain. Free to use, copy, change and pass on:",
       " * https://dejavu-fonts.github.io/License.html",
       " * One character per row, in the order of code page 437; two pixels in a byte, 0 (nothing) to 15. */",
       '#include "termfont.h"', "", "const uint8_t termfont[256][TERM_CELL_W * TERM_CELL_H / 2] = {"]
for code in range(256):
    char = LOW[code] if code < 32 else "⌂" if code == 127 else bytes([code]).decode("cp437")
    cell = Image.new("L", (W, H), 0)
    if code: ImageDraw.Draw(cell).text((0, 0), char, font=font, fill=255)
    p = [(v * 15 + 127) // 255 for v in cell.tobytes()]
    out.append("    {" + ",".join(str(p[i] << 4 | p[i + 1]) for i in range(0, W * H, 2)) + "},")
out += ["};", ""]
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
open(os.path.join(root, "kernel", "aode", "termfont.c"), "w", encoding="utf-8", newline="\n").write("\n".join(out))
