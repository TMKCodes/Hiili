#!/usr/bin/env python3
"""Generate textures/tomulo.png, an original test pattern for the Tomulo engine.

512x512 checkerboard with a "TOMULO" label and colored corner markers so texture
orientation (U to the right, V down) is easy to see. Pure Python, no dependencies.
Run: python3 tools/generate_test_texture.py
"""
import os
import struct
import zlib

SIZE = 512
CELLS = 8
LIGHT = (232, 232, 232)
DARK = (58, 58, 64)
LABEL_BG = (24, 24, 28)
LABEL_FG = (255, 196, 0)
CORNERS = {  # top-left red, top-right green, bottom-left blue, bottom-right magenta
    (0, 0): (220, 40, 40),
    (1, 0): (40, 200, 60),
    (0, 1): (50, 90, 230),
    (1, 1): (210, 60, 210),
}

# 5x7 bitmap glyphs for the letters we need.
GLYPHS = {
    "T": ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
    "O": [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "M": ["#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"],
    "U": ["#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "L": ["#....", "#....", "#....", "#....", "#....", "#....", "#####"],
}


def build_pixels():
    cell = SIZE // CELLS
    px = [[LIGHT if ((x // cell) + (y // cell)) % 2 == 0 else DARK for x in range(SIZE)] for y in range(SIZE)]

    # Corner markers
    m = cell // 2
    for (cx, cy), color in CORNERS.items():
        x0 = 0 if cx == 0 else SIZE - m
        y0 = 0 if cy == 0 else SIZE - m
        for y in range(y0, y0 + m):
            for x in range(x0, x0 + m):
                px[y][x] = color

    # Label band with "TOMULO"
    text = "TOMULO"
    scale = 9
    glyph_w, glyph_h, gap = 5 * scale, 7 * scale, 2 * scale
    text_w = len(text) * glyph_w + (len(text) - 1) * gap
    pad = 3 * scale
    bx0, by0 = (SIZE - text_w) // 2 - pad, (SIZE - glyph_h) // 2 - pad
    bx1, by1 = bx0 + text_w + 2 * pad, by0 + glyph_h + 2 * pad
    for y in range(by0, by1):
        for x in range(bx0, bx1):
            px[y][x] = LABEL_BG
    for i, ch in enumerate(text):
        gx = bx0 + pad + i * (glyph_w + gap)
        gy = by0 + pad
        for row, line in enumerate(GLYPHS[ch]):
            for col, bit in enumerate(line):
                if bit == "#":
                    for y in range(gy + row * scale, gy + (row + 1) * scale):
                        for x in range(gx + col * scale, gx + (col + 1) * scale):
                            px[y][x] = LABEL_FG
    return px


def write_png(path, px):
    raw = b"".join(b"\x00" + bytes(c for p in row for c in p) for row in px)

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


if __name__ == "__main__":
    out = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "textures", "tomulo.png")
    write_png(out, build_pixels())
    print("wrote", out)
