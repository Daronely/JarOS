#!/usr/bin/env python3
"""
JarOS 0.4.1 - tools/mkfont.py

Generates kernel/console/font.c - a multi-size monospace bitmap font
covering ASCII 32..127 plus 26 programmatically drawn box/progress
glyphs. The ASCII set is rendered from a system monospace TTF (DejaVu
Sans Mono) with Pillow; the box glyphs are drawn by pixel programs so
box seams stay pixel-perfect at every size. The result is embedded in
the kernel; no runtime font dependencies.

Sizes (the `br` / `sr` commands step through these one at a time):

    index   cell     TTF pixel size
    0       8x16     14
    1       10x20    17
    2       12x24    21
    3       14x28    24
    4       16x32    28

Box glyphs live at bytes 128..153 (see font.h for the order).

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

# (cell width, cell height, TTF pixel size) - smallest to largest
SIZES = [(8, 16, 14), (10, 20, 17), (12, 24, 21), (14, 28, 24), (16, 32, 28)]

# ---- box glyph pixel programs --------------------------------------
# every entry maps (cell_w, cell_h) -> set of filled (x, y) pixels.
# single lines sit on the centre row/column; double lines leave a
# one-pixel gap; the tiny 8x16 cells use a 1px corner join instead of
# the 3px double-line join used by wider cells.

def g_h(w, h):        # U+2500 ─
    return {(x, h // 2) for x in range(w)}

def g_v(w, h):        # U+2502 │
    return {(w // 2, y) for y in range(h)}

def g_hv(w, h):       # U+253C ┼
    return g_h(w, h) | g_v(w, h)

def g_dh(w, h):       # U+2550 ═
    return {(x, y) for x in range(w) for y in (h // 2 - 1, h // 2 + 1)}

def g_dv(w, h):       # U+2551 ║
    return {(x, y) for y in range(h) for x in (w // 2 - 1, w // 2 + 1)}

def g_dhv(w, h):      # U+256C ╬
    return g_dh(w, h) | g_dv(w, h)

def _corner(w, h, right, down):
    """Single-line corner: H from the joint to one side, V from the
    joint to one side. (right/down are booleans)."""
    hx = range(w // 2, w) if right else range(0, w // 2 + 1)
    hy = range(h // 2, h) if down else range(0, h // 2 + 1)
    return {(x, h // 2) for x in hx} | {(w // 2, y) for y in hy}

def g_tl(w, h):       # U+250C ┌
    return _corner(w, h, True, True)

def g_tr(w, h):       # U+2510 ┐
    return _corner(w, h, False, True)

def g_bl(w, h):       # U+2514 └
    return _corner(w, h, True, False)

def g_br(w, h):       # U+2518 ┘
    return _corner(w, h, False, False)

def g_tee_r(w, h):    # U+251C ├
    return g_v(w, h) | {(x, h // 2) for x in range(w // 2, w)}

def g_tee_l(w, h):    # U+2524 ┤
    return g_v(w, h) | {(x, h // 2) for x in range(0, w // 2 + 1)}

def g_tee_d(w, h):    # U+252C ┬
    return g_h(w, h) | {(w // 2, y) for y in range(h // 2, h)}

def g_tee_u(w, h):    # U+2534 ┴
    return g_h(w, h) | {(w // 2, y) for y in range(0, h // 2 + 1)}

def _dcorner(w, h, right, down):
    """Double-line corner: both lines turn; the outer line is longer so
    the joint stays clean at small cell sizes."""
    jx, jy = w // 2 - 1, h // 2 - 1        # inner line position
    ox, oy = w // 2 + 1, h // 2 + 1        # outer line position
    px = set()
    if right:
        px |= {(x, jy) for x in range(jx, w)}
        px |= {(x, oy) for x in range(ox, w)}
        px |= {(jx + 1, oy)}
    else:
        px |= {(x, jy) for x in range(0, jx + 1)}
        px |= {(x, oy) for x in range(0, ox)}
        px |= {(ox - 1, jy)}
    if down:
        px |= {(jx, y) for y in range(jy, h)}
        px |= {(ox, y) for y in range(oy, h)}
        px |= {(ox, jy + 1)}
    else:
        px |= {(jx, y) for y in range(0, jy + 1)}
        px |= {(ox, y) for y in range(0, oy)}
        px |= {(ox, oy - 1)}
    return px

def g_dtl(w, h):      # U+2554 ╔
    return _dcorner(w, h, True, True)

def g_dtr(w, h):      # U+2557 ╗
    return _dcorner(w, h, False, True)

def g_dbl(w, h):      # U+255A ╚
    return _dcorner(w, h, True, False)

def g_dbr(w, h):      # U+255D ╝
    return _dcorner(w, h, False, False)

def g_dtee_r(w, h):   # U+2560 ╠ : double vertical, single right stub
    return g_dv(w, h) | {(x, h // 2) for x in range(w // 2 + 1, w)}

def g_dtee_l(w, h):   # U+2563 ╣
    return g_dv(w, h) | {(x, h // 2) for x in range(0, w // 2)}

def g_dtee_d(w, h):   # U+2566 ╦ : double horizontal, single down stub
    return g_dh(w, h) | {(w // 2, y) for y in range(h // 2 + 1, h)}

def g_dtee_u(w, h):   # U+2569 ╩
    return g_dh(w, h) | {(w // 2, y) for y in range(0, h // 2)}

def g_block_full(w, h):    # U+2588 █
    s = max(2, min(w, h) // 2)
    return {(x, y) for x in range((w - s) // 2, (w - s) // 2 + s)
                    for y in range((h - s) // 2, (h - s) // 2 + s)}

def _shade(w, h, every):
    s = max(2, min(w, h) // 2)
    x0, y0 = (w - s) // 2, (h - s) // 2
    return {(x, y) for x in range(x0, x0 + s) for y in range(y0, y0 + s)
            if ((x + y) % every) == 0}

BOX_GLYPHS = [
    g_h, g_v, g_tl, g_tr, g_bl, g_br, g_tee_r, g_tee_l, g_tee_d, g_tee_u,
    g_hv, g_dh, g_dv, g_dtl, g_dtr, g_dbl, g_dbr, g_dtee_r, g_dtee_l,
    g_dtee_d, g_dtee_u, g_dhv,
    g_block_full,                    # █
    lambda w, h: _shade(w, h, 2),    # ▓
    lambda w, h: _shade(w, h, 3),    # ▒
    lambda w, h: _shade(w, h, 4),    # ░
]

BOX_COUNT = len(BOX_GLYPHS)     # 26


def find_font():
    if len(sys.argv) > 1:
        return sys.argv[1]
    for c in CANDIDATES:
        if os.path.exists(c):
            return c
    raise SystemExit("no monospace TTF found; pass one explicitly")


def render_size(font_path, W, H, px):
    """Render ASCII 32..127 for one cell size -> {code: rows of 0/1}."""
    from PIL import Image, ImageDraw, ImageFont

    font = ImageFont.truetype(font_path, px)
    glyphs = {}
    for code in range(32, 127):
        img = Image.new("1", (W, H), 0)
        draw = ImageDraw.Draw(img)
        ch = chr(code)
        try:
            bbox = draw.textbbox((0, 0), ch, font=font)
        except AttributeError:  # Pillow < 8
            bbox = font.getbbox(ch)
        if bbox is None:
            bbox = (0, 0, px, px)
        x0, y0, x1, y1 = bbox
        gw, gh = x1 - x0, y1 - y0
        if gw > W or gh > H:
            gw, gh = min(gw, W), min(gh, H)
        x = (W - gw) // 2 - x0
        y = (H - gh) // 2 - y0 - (H // 12)  # optical baseline tweak
        draw.text((x, y), ch, fill=1, font=font)
        rows = []
        for py in range(H):
            row = []
            for pxx in range(W):
                v = img.getpixel((pxx, py))
                if isinstance(v, tuple):
                    v = v[0]
                row.append(1 if v else 0)
            rows.append(row)
        glyphs[code] = rows
    return glyphs


def pack_rows(rows, W):
    """Pack rows of 0/1 pixels into bytes, left-aligned in the first W
    bits of bpr bytes per row, MSB first."""
    bpr = (W + 7) // 8
    out = []
    for row in rows:
        for b in range(bpr):
            byte = 0
            for bit in range(8):
                x = b * 8 + bit
                if x < W and row[x]:
                    byte |= 1 << (bpr * 8 - 1 - x)
            out.append(byte)
    return out, bpr


def main():
    font_path = find_font()

    data = []          # flat glyph bytes
    specs = []         # (w, h, bpr, stride, offset)
    for (W, H, px) in SIZES:
        ascii_g = render_size(font_path, W, H, px)
        offset = len(data)
        for code in range(32, 128):
            # 96 glyphs (32..127) so the box block starts at index 96,
            # exactly where kernel/console/console.c glyph_index() expects
            # it; byte 127 (DEL) renders as blank.
            rows = ascii_g.get(code) or [[0] * W for _ in range(H)]
            b, _ = pack_rows(rows, W)
            data.extend(b)
        for i in range(BOX_COUNT):
            b, _ = pack_rows(
                [[1 if (x, y) in BOX_GLYPHS[i](W, H) else 0
                  for x in range(W)] for y in range(H)], W)
            data.extend(b)
        bpr = (W + 7) // 8
        specs.append((W, H, bpr, H * bpr, offset))

    lines = []
    lines.append("/*")
    lines.append(" * JarOS 0.4.1 - multi-size bitmap font (ASCII 32..127 +")
    lines.append(" * %d box/progress glyphs at bytes 128..%d)." % (BOX_COUNT, 127 + BOX_COUNT))
    lines.append(" * GENERATED FILE - regenerate with: python3 tools/mkfont.py")
    lines.append(" * ASCII rendered from %s (DejaVu font licence," % os.path.basename(font_path))
    lines.append(" * free redistribution); box glyphs drawn programmatically.")
    lines.append(" */")
    lines.append('#include "font.h"')
    lines.append("")
    lines.append("const uint8_t jaros_font_data[] = {")
    for i in range(0, len(data), 16):
        lines.append("    " + ",".join("0x%02X" % b for b in data[i:i + 16]) + ",")
    lines.append("};")
    lines.append("")
    lines.append("const struct jaros_font_spec jaros_font_specs[FONT_SIZES] = {")
    for (W, H, bpr, stride, off) in specs:
        lines.append("    { %d, %d, %d, %d, %d }," % (W, H, bpr, stride, off))
    lines.append("};")
    with open(OUT, "w") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote %s (%d sizes, %d glyphs/size, %d bytes)" %
          (OUT, len(SIZES), 96 + BOX_COUNT, len(data)))


if __name__ == "__main__":
    main()
