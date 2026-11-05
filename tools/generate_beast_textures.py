"""Generates the beasts' textures (Game/beasts.hpp, Client/beastlooks.inl): small 32x32 coats, skins and markings.

textures/beast_*.png   32x32 flat, mottled, spotted or striped coats in the blocky style of the other animals.
Pure Python, no dependencies. Run: python3 tools/generate_beast_textures.py
"""
import math
import os
import random

from generate_scene_textures import ROOT, clamp, tileable_value_noise, write_png

SIZE = 32


def flat(color, spread, seed):
    rng = random.Random(seed)
    return [[tuple(clamp(c * (1.0 - spread + 2.0 * spread * rng.random())) for c in color) for _ in range(SIZE)] for _ in range(SIZE)]


def mottled(color, dark, seed, cells=4, cut=0.6):
    rng = random.Random(seed)
    blobs = tileable_value_noise(SIZE, cells, seed)
    px = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            k = 0.92 + 0.08 * rng.random()
            c = dark if blobs[y][x] > cut else color
            row.append(tuple(clamp(v * k) for v in c))
        px.append(row)
    return px


def spotted(color, dark, seed, every, radius, ring=False):
    rng = random.Random(seed)
    spots = []
    for gy in range(0, SIZE, every):
        for gx in range(0, SIZE, every):
            spots.append((gx + rng.randint(0, every - 1), gy + rng.randint(0, every - 1)))
    px = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            k = 0.92 + 0.08 * rng.random()
            c = color
            for sx, sy in spots:
                dx = min(abs(x - sx), SIZE - abs(x - sx))
                dy = min(abs(y - sy), SIZE - abs(y - sy))
                d = dx * dx + dy * dy
                if (ring and radius * radius * 0.3 <= d <= radius * radius) or (not ring and d <= radius * radius):
                    c = dark
            row.append(tuple(clamp(v * k) for v in c))
        px.append(row)
    return px


def striped(color, dark, seed, period, width):
    rng = random.Random(seed)
    px = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            k = 0.92 + 0.08 * rng.random()
            # (A stripe wanders from side to side down the coat, and meets itself top to bottom and across.)
            wobble = round(1.6 * math.sin(2.0 * math.pi * 2.0 * y / SIZE))
            c = dark if (x + wobble) % period < width else color
            row.append(tuple(clamp(v * k) for v in c))
        px.append(row)
    return px


TEXTURES = {
    "tan": lambda: flat((190, 160, 110), 0.07, 1),
    "brown": lambda: flat((120, 80, 45), 0.07, 2),
    "darkbrown": lambda: flat((70, 48, 30), 0.07, 3),
    "grey": lambda: flat((132, 130, 126), 0.07, 4),
    "darkgrey": lambda: flat((70, 70, 72), 0.07, 5),
    "black": lambda: flat((32, 30, 30), 0.08, 6),
    "white": lambda: flat((236, 235, 230), 0.04, 7),
    "cream": lambda: flat((225, 205, 165), 0.05, 8),
    "orange": lambda: flat((205, 105, 40), 0.07, 9),
    "rust": lambda: flat((150, 62, 36), 0.07, 10),
    "sand": lambda: flat((214, 190, 140), 0.06, 11),
    "golden": lambda: flat((205, 160, 70), 0.07, 12),
    "blue": lambda: flat((40, 90, 175), 0.08, 13),
    "green": lambda: flat((40, 122, 72), 0.08, 14),
    "red": lambda: flat((192, 32, 36), 0.07, 15),
    "ivory": lambda: flat((234, 224, 192), 0.04, 16),
    "hoof": lambda: flat((44, 38, 32), 0.06, 17),
    "purple": lambda: flat((96, 50, 122), 0.08, 18),
    "teal": lambda: flat((40, 132, 130), 0.08, 19),
    "pink": lambda: flat((222, 152, 150), 0.06, 20),
    "olive": lambda: flat((104, 110, 52), 0.08, 21),
    "leopard": lambda: spotted((206, 160, 72), (40, 30, 22), 22, 8, 2.2, ring=True),
    "cheetah": lambda: spotted((218, 186, 120), (36, 28, 22), 23, 6, 1.2),
    "hyena": lambda: spotted((176, 160, 122), (72, 58, 40), 24, 8, 1.8),
    "tiger": lambda: striped((214, 112, 36), (28, 22, 18), 25, 8, 2),
    "quill": lambda: striped((226, 214, 186), (36, 32, 30), 26, 4, 2),
    "scales": lambda: mottled((100, 104, 60), (58, 62, 36), 27, 6, 0.55),
    "chitin": lambda: mottled((118, 36, 30), (60, 18, 16), 28, 5, 0.58),
    "bark": lambda: mottled((116, 110, 104), (88, 84, 80), 29, 6, 0.55),
    "hippo": lambda: mottled((122, 102, 112), (96, 80, 90), 30, 4, 0.6),
    "shaggy": lambda: mottled((96, 64, 38), (58, 40, 26), 31, 6, 0.5),
    "frost": lambda: mottled((214, 228, 238), (160, 190, 214), 32, 5, 0.6),
    "ember": lambda: mottled((60, 24, 20), (210, 90, 30), 33, 5, 0.66),
    "moss": lambda: mottled((70, 96, 50), (44, 62, 34), 34, 5, 0.55),
    "zebra": lambda: striped((236, 235, 230), (30, 28, 28), 35, 8, 3),
    "giraffe": lambda: spotted((226, 196, 136), (138, 78, 38), 36, 6, 3.0),
    "snowleo": lambda: spotted((206, 206, 200), (70, 70, 72), 37, 8, 2.0, ring=True),
}


def main():
    out = os.path.join(ROOT, "textures")
    for name, make in TEXTURES.items():
        write_png(os.path.join(out, "beast_" + name + ".png"), make())


if __name__ == "__main__":
    main()
