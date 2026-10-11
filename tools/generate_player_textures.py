#!/usr/bin/env python3
"""Generate original player textures for the Tomulo engine (CC0).

textures/player_base.png  the same atlas in white, for the characters players make (Appearance::Look): the body
parts are tinted with the chosen colours (vertex colours, Primitives::playerPart), so the skin, the clothes and the
hair are white here and only the details (eyes, brows, mouth, the weave) are drawn.

textures/player_0.png .. player_3.png  128x128 atlases of 4 x 4 cells (32 px), one per player color
(the shirt: red, blue, yellow, purple; each also has its own hair). The server assigns each connected
player a color slot. The body parts (Primitives::playerPart) sample the middle of a cell, except the
face, which uses the whole of its cell. Cells (column, row):

    (0,0) face        (1,0) skin        (2,0) hair        (3,0) shirt
    (0,1) sleeve      (1,1) trousers    (2,1) shoes       (3,1) belt
    (0,2) dark skin (nose, ears)  (1,2) the female face (player_base.png only)

Pure Python, no dependencies. Run: python3 tools/generate_player_textures.py
"""
import os
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHIRTS = [(214, 62, 58), (58, 112, 224), (232, 196, 48), (156, 78, 206)]
HAIRS = [(92, 58, 36), (30, 30, 36), (214, 170, 70), (168, 76, 40)]
SKIN = (236, 190, 152)
CELL = 32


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


def flat(color, noise=0.05):
    # A flat color with a faint woven pattern so it doesn't look like plastic.
    return [[tuple(clamp(c * (1.0 - noise * (((x // 4) + (y // 4)) % 2))) for c in color) for x in range(CELL)] for y in range(CELL)]


def face(hair):
    px = []
    for y in range(CELL):
        row = []
        for x in range(CELL):
            shade = 1.05 - 0.12 * y / CELL
            color = tuple(c * shade for c in SKIN)
            # Hair fringe along the top, ragged at the bottom edge.
            fringe = 6 + (3 if x in (3, 4, 9, 10, 21, 22, 27, 28) else 0) - (2 if x in (14, 15, 16, 17) else 0)
            if y < fringe:
                color = tuple(c * (0.9 + 0.1 * ((x + y) % 2)) for c in hair)
            # Eyebrows.
            if y in (11, 12) and (6 <= x <= 12 or 19 <= x <= 25):
                color = tuple(c * 0.8 for c in hair)
            # Eyes: white with a dark pupil looking forward, and a lid line.
            for ex in (7, 20):
                if 14 <= y <= 18 and ex <= x <= ex + 5:
                    color = (248, 248, 244)
                    if ex + 2 <= x <= ex + 4 and 15 <= y <= 18:
                        color = (46, 78, 120) if y < 18 else (20, 20, 26)
                    if ex + 3 <= x <= ex + 4 and 16 <= y <= 17:
                        color = (18, 18, 22)
                if y == 13 and ex <= x <= ex + 5:
                    color = tuple(c * 0.62 for c in SKIN)
            # Cheeks.
            if 19 <= y <= 21 and (4 <= x <= 7 or 24 <= x <= 27):
                color = (min(255, color[0] + 8), color[1] * 0.9, color[2] * 0.9)
            # Mouth: a small smile.
            if y == 24 and 11 <= x <= 20:
                color = (150, 62, 60)
            if y == 23 and (10 == x or x == 21):
                color = (150, 62, 60)
            if y == 25 and 13 <= x <= 18:
                color = (190, 96, 90)
            row.append((clamp(color[0]), clamp(color[1]), clamp(color[2])))
        px.append(row)
    return px


def face_base():
    """The face in white skin: the head box is tinted with the skin tone."""
    px = []
    for y in range(CELL):
        row = []
        for x in range(CELL):
            shade = 1.0 - 0.10 * y / CELL
            color = (255 * shade, 255 * shade, 255 * shade)
            if y in (11, 12) and (6 <= x <= 12 or 19 <= x <= 25):
                color = (92, 80, 76)
            for ex in (7, 20):
                if 14 <= y <= 18 and ex <= x <= ex + 5:
                    color = (248, 248, 244)
                    if ex + 2 <= x <= ex + 4 and 15 <= y <= 18:
                        color = (46, 78, 120) if y < 18 else (20, 20, 26)
                    if ex + 3 <= x <= ex + 4 and 16 <= y <= 17:
                        color = (18, 18, 22)
                if y == 13 and ex <= x <= ex + 5:
                    color = (160, 150, 146)
            if y == 24 and 11 <= x <= 20:
                color = (190, 98, 94)
            if y == 23 and (10 == x or x == 21):
                color = (190, 98, 94)
            if y == 25 and 13 <= x <= 18:
                color = (225, 140, 130)
            row.append((clamp(color[0]), clamp(color[1]), clamp(color[2])))
        px.append(row)
    return px


def face_base_female():
    """The female face in white skin: thinner, arched brows, lashes and fuller lips."""
    px = []
    for y in range(CELL):
        row = []
        for x in range(CELL):
            shade = 1.0 - 0.10 * y / CELL
            color = (255 * shade, 255 * shade, 255 * shade)
            # Brows: one row, rising to an arch a third of the way out.
            for bx, step in ((7, 1), (24, -1)):
                for i in range(6):
                    if x == bx + step * i and y == (10 if 1 <= i <= 3 else 11):
                        color = (110, 96, 92)
            for ex in (7, 20):
                if 14 <= y <= 18 and ex <= x <= ex + 5:
                    color = (248, 248, 244)
                    if ex + 2 <= x <= ex + 4 and 15 <= y <= 18:
                        color = (46, 78, 120) if y < 18 else (20, 20, 26)
                    if ex + 3 <= x <= ex + 4 and 16 <= y <= 17:
                        color = (18, 18, 22)
                # A dark lid line with lashes flicking out at the outer corner.
                if y == 13 and ex <= x <= ex + 5:
                    color = (40, 32, 34)
                outer = ex - 1 if ex == 7 else ex + 6
                if (y == 13 and x == outer) or (y == 12 and x == (outer - 1 if ex == 7 else outer + 1)):
                    color = (40, 32, 34)
            # Cheeks: a little blush.
            if 19 <= y <= 21 and (4 <= x <= 7 or 24 <= x <= 27):
                color = (color[0], color[1] * 0.94, color[2] * 0.94)
            # Lips: fuller and rosier, a darker line between them.
            if y == 23 and 12 <= x <= 19 and x not in (15, 16):
                color = (200, 92, 104)
            if y == 24 and 11 <= x <= 20:
                color = (150, 58, 70)
            if y in (25, 26) and 12 <= x <= 19 and not (y == 26 and x in (12, 19)):
                color = (212, 104, 116)
            row.append((clamp(color[0]), clamp(color[1]), clamp(color[2])))
        px.append(row)
    return px


def player_base():
    size = CELL * 4
    white = (255, 255, 255)
    cells = {(0, 0): face_base(), (1, 2): face_base_female()}
    for cell in [(1, 0), (2, 0), (3, 0), (0, 1), (1, 1), (2, 1), (3, 1), (0, 2)]:
        cells[cell] = flat(white, 0.06)
    gray = flat((255, 255, 255), 0.0)
    px = []
    for y in range(size):
        row = []
        for cx in range(4):
            cell = cells.get((cx, y // CELL), gray)
            row.extend(cell[y % CELL])
        px.append(row)
    return px


def scale(color, k):
    return tuple(c * k for c in color)


def player(shirt, hair):
    size = CELL * 4
    cells = {
        (0, 0): face(hair),
        (1, 0): flat(SKIN),
        (2, 0): flat(hair, 0.09),
        (3, 0): flat(shirt),
        (0, 1): flat(scale(shirt, 0.82)),
        (1, 1): flat((62, 76, 118)),
        (2, 1): flat((52, 40, 34)),
        (3, 1): flat((44, 40, 38)),
        (0, 2): flat(scale(SKIN, 0.86)),
    }
    gray = flat((128, 128, 128), 0.0)
    px = []
    for y in range(size):
        row = []
        for cx in range(4):
            cell = cells.get((cx, y // CELL), gray)
            row.extend(cell[y % CELL])
        px.append(row)
    return px


def main():
    out = os.path.join(ROOT, "textures")
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, "player_base.png")
    write_png(path, player_base())
    print("wrote", path)
    for i, (shirt, hair) in enumerate(zip(SHIRTS, HAIRS)):
        path = os.path.join(out, "player_%d.png" % i)
        write_png(path, player(shirt, hair))
        print("wrote", path)


if __name__ == "__main__":
    main()
