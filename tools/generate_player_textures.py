#!/usr/bin/env python3
"""Generate original player textures for the Tomulo engine (CC0).

textures/player_base.png  the same atlas in white and twice as fine (64 px cells), for the characters players make
(Appearance::Look): the body parts are tinted with the chosen colours (vertex colours, Primitives::playerPart), so the
skin, the clothes and the hair are white here and only the details (the shape of the face, the mouth) are
drawn. It adds, for the body's rounded parts:

    (2,2) hair strands  (0,3) leather  (the rest plain white)

textures/player_0.png .. player_3.png  128x128 atlases of 4 x 4 cells (32 px), one per player color
(the shirt: red, blue, yellow, purple; each also has its own hair). The server assigns each connected
player a color slot. The body parts (Primitives::playerPart) sample the middle of a cell, except the
face, which uses the whole of its cell. Cells (column, row):

    (0,0) face        (1,0) skin        (2,0) hair        (3,0) shirt
    (0,1) sleeve      (1,1) trousers    (2,1) shoes       (3,1) belt
    (0,2) dark skin (nose, ears)  (1,2) the female face (player_base.png only)

Pure Python, no dependencies. Run: python3 tools/generate_player_textures.py
"""
import math
import os
import random
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHIRTS = [(214, 62, 58), (58, 112, 224), (232, 196, 48), (156, 78, 206)]
HAIRS = [(92, 58, 36), (30, 30, 36), (214, 170, 70), (168, 76, 40)]
SKIN = (236, 190, 152)
CELL = 32
BASE_CELL = 64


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


def base_plain():
    # Plain white. A weave cannot be drawn here: a texel of these cells covers some 2 cm of a body, so a check of a few
    # texels shows on it as squares.
    return [[(255, 255, 255) for _ in range(BASE_CELL)] for _ in range(BASE_CELL)]


def smooth(edge0, edge1, x):
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3 - 2 * t)


def face_at(u, v, female):
    """The colour of the face at (u, v) (0 to 1 over the head, u across, v from the crown down), to multiply with the skin.

    Primitives::playerPart lays the head's front onto the middle of the cell (HeadSize 0.34 across and high). Near, the eyes
    and the brows are drawn on the face in their own colours (they stay white and dark on any skin) over what is here:
    this is what shows from far off.
    """
    color = [1.0, 1.0, 1.0]

    def mix(target, amount):
        for i in range(3):
            color[i] += (target[i] - color[i]) * amount

    across = abs(u - 0.5)
    # Soft shape: the sockets, the sides of the nose and the shadow under it, under the lower lip, a warmth in the cheeks.
    socket = math.exp(-(((across - 0.19) / 0.11) ** 2 + ((v - 0.46) / 0.05) ** 2))
    mix((0.78, 0.68, 0.64), 0.42 * socket)
    nose = math.exp(-(((across - 0.05) / 0.018) ** 2 + ((v - 0.60) / 0.09) ** 2))
    mix((0.72, 0.62, 0.58), 0.4 * nose)
    under_nose = math.exp(-((across / 0.05) ** 2 + ((v - 0.725) / 0.012) ** 2))
    mix((0.60, 0.48, 0.44), 0.5 * under_nose)
    cheek = math.exp(-(((across - 0.25) / 0.09) ** 2 + ((v - 0.65) / 0.07) ** 2))
    mix((1.0, 0.8, 0.76), (0.22 if female else 0.14) * cheek)
    under_lip = math.exp(-((across / 0.09) ** 2 + ((v - 0.875) / 0.012) ** 2))
    mix((0.66, 0.54, 0.50), 0.32 * under_lip)
    # From far off: the brows and the eyes as they look at a distance.
    for side in (-1.0, 1.0):
        eye_u = 0.5 + side * 0.188
        eye = ((u - eye_u) / 0.1) ** 2 + ((v - 0.462) / 0.055) ** 2
        mix((0.92, 0.90, 0.88), 1.0 - smooth(0.6, 1.1, eye))
        iris = ((u - eye_u + side * 0.008) / 0.046) ** 2 + ((v - 0.46) / 0.048) ** 2
        mix((0.14, 0.10, 0.10), 1.0 - smooth(0.6, 1.1, iris))
        brow_v = 0.34 if female else 0.355
        brow = ((u - (0.5 + side * 0.19)) / 0.115) ** 2 + ((v - brow_v) / (0.012 if female else 0.022)) ** 2
        mix((0.30, 0.24, 0.22), 1.0 - smooth(0.6, 1.1, brow))
    # The mouth.
    smile = 0.012 * (across / 0.1) ** 2
    if female:
        # Fuller, rosier lips, a darker line between them.
        upper = (across / 0.105) ** 2 + ((v - 0.782 + smile) / 0.025) ** 2
        lower = (across / 0.098) ** 2 + ((v - 0.826 + smile) / 0.031) ** 2
        mix((0.84, 0.48, 0.48), 0.85 * (1.0 - smooth(0.55, 1.1, min(upper, lower))))
        line = (across / 0.105) ** 2 + ((v - 0.803 + smile) / 0.0065) ** 2
        mix((0.42, 0.18, 0.2), 1.0 - smooth(0.5, 1.1, line))
    else:
        lips = (across / 0.095) ** 2 + ((v - 0.81 + smile) / 0.028) ** 2
        mix((0.84, 0.52, 0.48), 0.75 * (1.0 - smooth(0.55, 1.1, lips)))
        line = (across / 0.105) ** 2 + ((v - 0.803 + smile) / 0.0065) ** 2
        mix((0.36, 0.17, 0.17), 1.0 - smooth(0.5, 1.1, line))
    return tuple(clamp(c * 255) for c in color)


def face_base(female=False):
    """The face in white skin: the head is tinted with the skin tone. The whole cell, u and v running 0.04 to 0.96 over the head."""
    px = []
    for y in range(BASE_CELL):
        row = []
        for x in range(BASE_CELL):
            u = ((x + 0.5) / BASE_CELL - 0.04) / 0.92
            v = ((y + 0.5) / BASE_CELL - 0.04) / 0.92
            row.append(face_at(u, v, female))
        px.append(row)
    return px


def noise_row(seed, size, smoothing):
    """Values from 0 to 1 that wrap around and change gently along the row."""
    rng = random.Random(seed)
    values = [rng.random() for _ in range(size)]
    for _ in range(smoothing):
        values = [(values[i - 1] + values[i] * 2 + values[(i + 1) % size]) / 4 for i in range(size)]
    low, high = min(values), max(values)
    return [(v - low) / (high - low) for v in values]


def hair_cell():
    """Strands, running along v (from the crown toward the ends): thin ones on broad ones."""
    broad = noise_row(11, BASE_CELL, 3)
    fine = noise_row(12, BASE_CELL, 0)
    drift = noise_row(13, BASE_CELL, 4)
    px = []
    for y in range(BASE_CELL):
        row = []
        for x in range(BASE_CELL):
            sway = int(round(2 * math.sin(y / BASE_CELL * 2 * math.pi + drift[x] * 3)))
            at = (x + sway) % BASE_CELL
            value = 0.70 + 0.2 * broad[at] + 0.1 * fine[at]
            row.append((clamp(value * 255),) * 3)
        px.append(row)
    return px


def leather_cell():
    """Worn leather: blotches, brighter where it rubs."""
    a = noise_row(31, BASE_CELL, 5)
    b = noise_row(32, BASE_CELL, 5)
    fine = noise_row(33, BASE_CELL, 1)
    px = []
    for y in range(BASE_CELL):
        row = []
        for x in range(BASE_CELL):
            value = 0.74 + 0.15 * a[x] + 0.15 * b[y] - 0.04 * fine[(x * 3 + y * 5) % BASE_CELL]
            row.append((clamp(value * 255),) * 3)
        px.append(row)
    return px


def player_base():
    size = BASE_CELL * 4
    cells = {(0, 0): face_base(), (1, 2): face_base(True), (2, 2): hair_cell(), (0, 3): leather_cell()}
    gray = base_plain()
    px = []
    for y in range(size):
        row = []
        for cx in range(4):
            cell = cells.get((cx, y // BASE_CELL), gray)
            row.extend(cell[y % BASE_CELL])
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
