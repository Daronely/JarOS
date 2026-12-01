#!/usr/bin/env python3
"""
JarOS 0.3.0 - tools/mkfont.py

Generates kernel/console/font.c - a 8x16 monospace bitmap font covering
ASCII 32..127, rendered from a system monospace TTF (DejaVu Sans Mono)
with Pillow. The result is embedded in the kernel; no runtime font
dependencies.

Usage: python3 tools/mkfont.py [font.ttf]
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, ".."))
OUT = os.path.join(ROOT, "kernel", "console", "font.c")

CANDIDATES = [
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
    "/usr/share/fonts/truetype/liberation/LiberationMono-Regular.ttf",
    "/usr/share/fonts/truetype/noto/NotoSansMono-Regular.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
]

W, H = 8, 16


def find_font():
    if len(sys.argv) > 1:
        return sys.argv[1]
    for c in CANDIDATES:
        if os.path.exists(c):
            return c
    raise SystemExit("no monospace TTF found; pass one explicitly")


def render(font_path):
    from PIL import Image, ImageDraw, ImageFont

    glyphs = {}
    size = 14
    font = ImageFont.truetype(font_path, size)
    for code in range(32, 127):
        img = Image.new("1", (W, H), 0)
        draw = ImageDraw.Draw(img)
        ch = chr(code)
        try:
            bbox = draw.textbbox((0, 0), ch, font=font)
        except AttributeError:  # Pillow < 8
            bbox = font.getbbox(ch)
        if bbox is None:
            bbox = (0, 0, size, size)
        x0, y0, x1, y1 = bbox
        gw, gh = x1 - x0, y1 - y0
        if gw > W or gh > H:  # clip pathological cases
            gw, gh = min(gw, W), min(gh, H)
        x = (W - gw) // 2 - x0
        y = (H - gh) // 2 - y0 - (H // 12)  # optical baseline tweak
        draw.text((x, y), ch, fill=1, font=font)
        rows = []
        for py in range(H):
            bits = 0
            for px in range(W):
                v = img.getpixel((px, py))
                if isinstance(v, tuple):
                    v = v[0]
                bits |= (1 if v else 0) << (W - 1 - px)
            rows.append(bits)
        glyphs[code] = rows
    return glyphs


def main():
    font_path = find_font()
    glyphs = render(font_path)

    lines = []
    lines.append("/*")
    lines.append(" * JarOS 0.3.0 - 8x16 bitmap font (ASCII 32..127).")
    lines.append(" * GENERATED FILE - regenerate with: python3 tools/mkfont.py")
    lines.append(" * Source font: %s (DejaVu font licence," % os.path.basename(font_path))
    lines.append(" * free redistribution).")
    lines.append(" */")
    lines.append('#include "font.h"')
    lines.append("")
    lines.append("const uint8_t jaros_font[FONT_COUNT][FONT_H] = {")
    for code in range(32, 127):
        rows = glyphs[code]
        hexes = ",".join("0x%02X" % r for r in rows)
        ch = chr(code) if chr(code) not in "\\/*\"" else " "
        lines.append("    /* %3d '%s' */ {%s}," % (code, ch, hexes))
    lines.append("};")
    with open(OUT, "w") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote %s (%d glyphs)" % (OUT, len(glyphs)))


if __name__ == "__main__":
    main()
