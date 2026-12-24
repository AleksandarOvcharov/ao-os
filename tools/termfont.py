#!/usr/bin/env python3
"""Makes the fonts from DejaVu Sans Mono: kernel/aode/termfont.c and bigfont.c, the letters of the desktop, and
kernel/drivers/display/letters_font.c, those the text screen needs besides the PC's own font.
Run it by hand to change them; the build does not need it. Needs Pillow.
Usage: python tools/termfont.py DejaVuSansMono.ttf DejaVuSansMono-Bold.ttf DejaVuSans.ttf
"""
import os, re, sys
os.environ["FREETYPE_PROPERTIES"] = "truetype:interpreter-version=35"    # stems on whole pixels: sharp letters
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
LOW = "\0☺☻♥♦♣♠•◘○◙♂♀♪♫☼►◄↕‼¶§▬↨↑↓→←∟↔▲▼"             # what the PC font has below the space
table = open(os.path.join(ROOT, "include", "letters.h"), encoding="utf-8").read().split("letters_80[64] = {")[1].split("}")[0]
LETTERS = LOW + "".join(map(chr, range(32, 127))) + "⌂" + "".join(chr(int(c, 16)) for c in re.findall("0x[0-9A-F]+", table)) \
    + "".join(map(chr, range(0x410, 0x450)))
assert len(LETTERS) == 256

NOTICE = """ * Copyright (c) 2003 by Bitstream, Inc. All Rights Reserved. Bitstream Vera is a trademark of
 * Bitstream, Inc. DejaVu changes are in public domain. Free to use, copy, change and pass on:
 * https://dejavu-fonts.github.io/License.html
"""

def cells(file, size, w, h, mode):
    font = ImageFont.truetype(file, size, layout_engine=ImageFont.Layout.BASIC)
    top = max(0, (h - sum(font.getmetrics())) // 2)
    boxes = [font.getbbox(c) for c in LETTERS[32:]]
    assert font.getlength("M") == w and min(b[1] for b in boxes) + top >= 0 and max(b[3] for b in boxes) + top <= h
    for char in LETTERS:
        wide = Image.new("L", (3 * w, h), 0)
        draw = ImageDraw.Draw(wide)
        draw.fontmode = mode
        if char != "\0": draw.text((w, top), char, font=font, fill=255)
        left, right = (wide.getbbox() or (w, 0, 2 * w, h))[0::2]
        x = w
        if right - left <= w: x = max(min(w, left), right - w)      # into the cell, or the tail of "щ" is lost
        elif right - left == w + 1 and right > 2 * w:               # a bold "щ" is one too wide: a thinner first stem
            wide.paste(wide.crop((left, 0, left + 1, h)), (left + 1, 0))
            x = left + 1
        yield wide.crop((x, 0, x + w, h)).tobytes()

def grey(name, size, w, h):
    rows = []
    for cell in cells(sys.argv[1], size, w, h, "L"):
        p = [(v * 15 + 127) // 255 for v in cell]
        rows.append("    {" + ",".join(str(p[i] << 4 | p[i + 1]) for i in range(0, w * h, 2)) + "},")
    return "const uint8_t %s[256][%d * %d / 2] = {\n" % (name, w, h) + "\n".join(rows) + "\n};\n"

def write(path, text):
    open(os.path.join(ROOT, *path.split("/")), "w", encoding="utf-8", newline="\n").write(text)

write("kernel/aode/termfont.c", "/* The letters of the desktop, made by tools/termfont.py from DejaVu Sans Mono.\n" + NOTICE +
      " * One letter per row, in the order of letters.h; two pixels in a byte, 0 (nothing) to 15. */\n"
      '#include "termfont.h"\n\n' + grey("termfont", 15, 9, 18) + "\n" + grey("textfont", 13, 8, 16))

def large(name, file, size, w, h, letters):
    font = ImageFont.truetype(file, size, layout_engine=ImageFont.Layout.BASIC)
    top = (h - sum(font.getmetrics())) // 2
    out = []
    for char in letters:
        cell = Image.new("L", (w, h), 0)
        ImageDraw.Draw(cell).text(((w - font.getlength(char)) // 2, top), char, font=font, fill=255)
        p = [(v * 15 + 127) // 255 for v in cell.tobytes()]
        out.append("    {" + ",".join(str(p[i] << 4 | p[i + 1]) for i in range(0, w * h, 2)) + "},")
    return "const uint8_t %s[%d][%d * %d / 2] = {\n" % (name, len(letters), w, h) + "\n".join(out) + "\n};\n"

write("kernel/aode/bigfont.c", "/* The letters of the clock that has the screen for itself, made by tools/termfont.py from DejaVu Sans and Sans Mono.\n" + NOTICE +
      " * As in termfont.c: two pixels in a byte, 0 (nothing) to 15. */\n"
      '#include "termfont.h"\n\n' + large("clockfont", sys.argv[3], 108, 70, 88, "0123456789:") + "\n" +
      large("datefont", sys.argv[1], 27, 16, 32, "".join(map(chr, range(32, 127)))))

rows = [",".join("0x%02X" % sum((cell[y * 8 + x] > 0) << (7 - x) for x in range(8)) for y in range(16))
        for cell in list(cells(sys.argv[2], 13, 8, 16, "1"))[128:]]
write("kernel/drivers/display/letters_font.c", "/* The letters from 0x80 on (letters.h) for the text screen, made by tools/termfont.py from DejaVu Sans Mono.\n" + NOTICE +
      " * One letter per row, a byte for each of its 16 lines. */\n"
      '#include "display_internal.h"\n\nconst uint8_t letters_font[128][16] = {\n' + "\n".join("    {" + r + "}," for r in rows) + "\n};\n")
