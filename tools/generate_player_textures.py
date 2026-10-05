#!/usr/bin/env python3
"""Generate original player textures for the Tomulo engine (CC0).

textures/player_0.png .. player_3.png  128x128 atlases for the player body, one per player color
(red, blue, yellow, purple). The server assigns each connected player a color slot.
Quadrants (u right, v down): top-left = face (head front), top-right = body color,
bottom-left = dark trousers, bottom-right = darker accent (nose, shoes). The body mesh
(Primitives::humanoid) samples a small square in the middle of the flat quadrants, so mipmaps stay clean.
Pure Python, no dependencies. Run: python3 tools/generate_player_textures.py
"""
import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
COLORS = [(214, 62, 58), (58, 112, 224), (232, 196, 48), (156, 78, 206)]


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


def clamp(v):
    return max(0, min(255, int(round(v))))


def face(color, size):
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            shade = 1.08 - 0.2 * y / size
            r, g, b = (c * shade for c in color)
            # Eyes: white with dark pupils.
            for ex in (0.32, 0.68):
                dx, dy = x - ex * size, y - 0.42 * size
                if dx * dx + dy * dy < (0.13 * size) ** 2:
                    r, g, b = 245, 245, 240
                    if dx * dx + (dy + 0.02 * size) ** 2 < (0.06 * size) ** 2:
                        r, g, b = 25, 25, 30
            # Smile.
            dx, dy = x - 0.5 * size, y - 0.56 * size
            dist = (dx * dx + dy * dy) ** 0.5
            if 0.18 * size < dist < 0.24 * size and dy > 0.07 * size:
                r, g, b = 30, 25, 25
            row.append((clamp(r), clamp(g), clamp(b)))
        px.append(row)
    return px


def flat(color, size, noise=0.04):
    # Flat color with a faint woven pattern so it doesn't look like plastic.
    return [[tuple(clamp(c * (1.0 - noise * (((x // 4) + (y // 4)) % 2))) for c in color) for x in range(size)] for y in range(size)]


def player(color, size=128):
    half = size // 2
    quads = [
        face(color, half),
        flat(color, half),
        flat((48, 52, 66), half),
        flat(tuple(c * 0.45 for c in color), half),
    ]
    px = []
    for y in range(size):
        top = y < half
        left_q = quads[0] if top else quads[2]
        right_q = quads[1] if top else quads[3]
        row = left_q[y % half] + right_q[y % half]
        px.append(row)
    return px


def main():
    out = os.path.join(ROOT, "textures")
    os.makedirs(out, exist_ok=True)
    for i, color in enumerate(COLORS):
        path = os.path.join(out, "player_%d.png" % i)
        write_png(path, player(color))
        print("wrote", path)


if __name__ == "__main__":
    main()
