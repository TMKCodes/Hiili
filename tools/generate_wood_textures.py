#!/usr/bin/env python3
"""Generate wooden textures for the placeable items (CC0).

textures/wood_planks.png  256x256 boards with horizontal grain, nail heads and dark gaps (cubes).
textures/wood_beam.png    256x256 a squared log with vertical grain (pillars).
textures/wood_<kind>.png  128x128 boards of each kind of wood the trees give (oak, pine, birch, maple, cherry, willow):
                          the items in the bag and trades.
Pure Python, no dependencies. Run: python3 tools/generate_wood_textures.py
"""
import math
import os
import random

from generate_scene_textures import ROOT, clamp, tileable_value_noise, write_png


def planks(size=256, color=(168, 120, 70), seed=21, nails=True):
    rng = random.Random(seed)
    grain = tileable_value_noise(size, 8, 5)
    boards = 4
    board_h = size // boards
    px = []
    for y in range(size):
        row = []
        board = y // board_h
        tint = 0.88 + 0.12 * ((board * 37) % 5) / 4
        for x in range(size):
            g = grain[(y + board * 53) % size][(x // 4) % size]
            stripe = 0.5 + 0.5 * math.sin((y + 9 * g) * 0.7)
            base = (0.72 + 0.18 * stripe + 0.10 * rng.random()) * tint
            r, gg, b = color[0] * base, color[1] * base, color[2] * base
            edge = y % board_h
            if edge < 2 or edge >= board_h - 1:
                r, gg, b = r * 0.45, gg * 0.42, b * 0.40
            # Nails near the ends of every board.
            for nx in ((14, size - 14) if nails else ()):
                ny = board * board_h + board_h // 2
                if (x - nx) ** 2 + (y - ny) ** 2 < 12:
                    r, gg, b = 72, 72, 78
            row.append((clamp(r), clamp(gg), clamp(b)))
        px.append(row)
    return px


def beam(size=256):
    rng = random.Random(31)
    grain = tileable_value_noise(size, 6, 7)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            g = grain[(y // 4) % size][x]
            stripe = 0.5 + 0.5 * math.sin((x + 10 * g) * 0.45)
            base = 0.70 + 0.20 * stripe + 0.10 * rng.random()
            r, gg, b = 150 * base, 104 * base, 60 * base
            if x < 3 or x >= size - 3:
                r, gg, b = r * 0.55, gg * 0.52, b * 0.48
            row.append((clamp(r), clamp(gg), clamp(b)))
        px.append(row)
    return px


# The color of the boards of each kind of wood, in the order of Terrain::woodName.
KINDS = {
    "oak": (168, 120, 70),
    "pine": (214, 172, 104),
    "birch": (230, 212, 168),
    "maple": (196, 112, 70),
    "cherry": (150, 66, 48),
    "willow": (148, 140, 100),
}


if __name__ == "__main__":
    textures = os.path.join(ROOT, "textures")
    os.makedirs(textures, exist_ok=True)
    write_png(os.path.join(textures, "wood_planks.png"), planks())
    write_png(os.path.join(textures, "wood_beam.png"), beam())
    for index, (name, color) in enumerate(KINDS.items()):
        write_png(os.path.join(textures, "wood_%s.png" % name), planks(128, color, 40 + index, nails=False))
    print("wrote textures/wood_planks.png, textures/wood_beam.png and the textures of the kinds of wood")
