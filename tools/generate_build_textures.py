#!/usr/bin/env python3
"""Generate original building and hotbar textures for the Tomulo engine (CC0).

textures/build_valid.png    preview of an object that can be placed there (green)
textures/build_invalid.png  preview where the server would refuse it (red)
textures/build_target.png   placed object you aim at with an item that removes it (orange)
textures/hud_slot.png       hotbar slot background
textures/hud_selected.png   selected hotbar slot background
textures/items.png          atlas for the hand and hammer models (see Primitives::hand/hammer):
                            skin, wood, metal and sleeve quadrants

The build textures are 64x64, a bright frame (outlines the faces of the cube model) around
diagonal stripes, so the preview reads as "not a real object" without needing transparency.
Pure Python, no dependencies. Run: python3 tools/generate_build_textures.py
"""
import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SIZE = 64
BORDER = 4
TEXTURES = {
    "build_valid.png": ((70, 220, 110), (30, 120, 60)),
    "build_invalid.png": ((235, 70, 60), (120, 30, 30)),
    "build_target.png": ((255, 170, 40), (140, 80, 20)),
}


def write_png(path, px):
    height, width = len(px), len(px[0])
    raw = b"".join(b"\x00" + bytes(c for p in row for c in p) for row in px)

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def texture(bright, dark):
    px = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            edge = x < BORDER or y < BORDER or x >= SIZE - BORDER or y >= SIZE - BORDER
            stripe = ((x + y) // 8) % 2 == 0
            row.append(bright if edge or stripe else dark)
        px.append(row)
    return px


def slot(fill, border, width):
    return [[border if x < width or y < width or x >= SIZE - width or y >= SIZE - width else fill
             for x in range(SIZE)] for y in range(SIZE)]


def items_atlas():
    def skin(x, y):
        v = ((x * 7 + y * 13) % 5) - 2
        return (224 + v, 172 + v, 132 + v)

    def wood(x, y):
        grain = 18 if (y + (x // 6) % 3) % 7 < 2 else 0
        return (150 - grain, 100 - grain, 55 - grain // 2)

    def metal(x, y):
        v = (y % 32) // 2
        return (150 + v, 156 + v, 166 + v)

    def sleeve(x, y):
        v = 10 if (x // 4 + y // 4) % 2 else 0
        return (55 + v, 85 + v, 150 + v)

    px = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            left, top = x < SIZE // 2, y < SIZE // 2
            quadrant = (skin if left else wood) if top else (metal if left else sleeve)
            row.append(quadrant(x, y))
        px.append(row)
    return px


def main():
    images = {name: texture(bright, dark) for name, (bright, dark) in TEXTURES.items()}
    images["hud_slot.png"] = slot((38, 42, 50), (105, 112, 124), 3)
    images["hud_selected.png"] = slot((64, 70, 82), (255, 214, 90), 6)
    images["items.png"] = items_atlas()
    for name, px in images.items():
        path = os.path.join(ROOT, "textures", name)
        write_png(path, px)
        print("wrote", os.path.relpath(path, ROOT))


if __name__ == "__main__":
    main()
