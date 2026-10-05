#!/usr/bin/env python3
"""Generate original build mode textures for the Tomulo engine (CC0).

textures/build_valid.png    preview of an object that can be placed there (green)
textures/build_invalid.png  preview where the server would refuse it (red)
textures/build_target.png   placed object under the cursor, the one right click removes (orange)

64x64, a bright frame (outlines the faces of the cube model) around diagonal stripes, so the
preview reads as "not a real object" without needing transparency.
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


def main():
    for name, (bright, dark) in TEXTURES.items():
        path = os.path.join(ROOT, "textures", name)
        write_png(path, texture(bright, dark))
        print("wrote", os.path.relpath(path, ROOT))


if __name__ == "__main__":
    main()
