#!/usr/bin/env python3
"""Generate wooden textures for the placeable items (CC0).

textures/wood_planks.png  256x256 boards with horizontal grain, nail heads and dark gaps (cubes).
textures/wood_beam.png    256x256 a squared log with vertical grain.
textures/pillar.png       256x256 a fluted column: base, shaft and capital (the crafted pillar).
textures/crafting_table.png 256x256 an atlas for the workbench: oak boards on the left, brushed steel on the right.
textures/wood_<kind>.png  128x128 boards of each kind of wood the trees give (oak, pine, birch, maple, cherry, willow,
                          mahogany, yew, aetherwood, giant cedar):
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


def pillar(size=256):
    """A wooden column: flutes down the shaft, a base and a capital, and darker corners so the cube face reads as round."""
    rng = random.Random(19)
    grain = tileable_value_noise(size, 6, 4)
    px = []
    flutes = 8
    for y in range(size):
        row = []
        v = y / float(size)
        # Base in the bottom fifth, capital in the top fifth, shaft between them.
        band = min(v, 1.0 - v)
        molding = band < 0.16
        for x in range(size):
            u = x / float(size)
            flute = 0.5 + 0.5 * math.cos(u * flutes * math.pi * 2.0)
            g = grain[(y // 3) % size][x]
            stripe = 0.5 + 0.5 * math.sin((y * 0.09) + g * 2.0)
            base = 0.62 + 0.22 * flute + 0.10 * stripe + 0.06 * rng.random()
            if molding:
                # Rings of the base and the capital: a dark fillet, a light torus, a dark plinth.
                ring = (0.16 - band) / 0.16
                if ring > 0.72 or ring < 0.18:
                    base *= 0.55
                elif 0.34 < ring < 0.62:
                    base *= 1.18
            # The corners of the face fall into shadow, so the shaft looks turned.
            edge = min(u, 1.0 - u)
            if edge < 0.08:
                base *= 0.45 + 0.55 * (edge / 0.08)
            r, gg, b = 158 * base, 108 * base, 62 * base
            row.append((clamp(r), clamp(gg), clamp(b)))
        px.append(row)
    return px


def crafting_table(size=256):
    """Oak boards on the left, brushed steel on the right.

    The workbench mesh reads the left side across its top (u 0.02 to 0.72) and a patch of that
    wood around (0.32, 0.5) for the legs. The vise and the hammer head read the steel around (0.88, 0.45).
    """
    rng = random.Random(77)
    grain = tileable_value_noise(size, 8, 11)
    fine = tileable_value_noise(size, 32, 13)
    # Four boards. The seams are shifted so the leg sample, at v = 0.5, sits mid-board.
    boards = 4
    board_h = size // boards
    seam = board_h // 2
    wood_end = int(size * 0.74)
    steel_start = int(size * 0.78)
    px = []
    for y in range(size):
        row = []
        board = ((y + seam) // board_h) % boards
        tint = 0.90 + 0.10 * ((board * 37) % 5) / 4.0
        local = (y + seam) % board_h
        for x in range(size):
            if x >= steel_start:
                u = (x - steel_start) / float(size - steel_start)
                brush = 0.5 + 0.5 * math.sin(y * 1.7 + fine[y][x] * 6.0)
                shade = 0.84 + 0.14 * brush + 0.04 * rng.random()
                shade *= 0.93 + 0.08 * math.sin(u * math.pi)
                r, g, b = 176 * shade, 182 * shade, 190 * shade
            elif x >= wood_end:
                r, g, b = 46, 34, 22
            else:
                gnoise = grain[(y + board * 53) % size][(x // 3) % size]
                stripe = 0.5 + 0.5 * math.sin(x * 0.09 + gnoise * 5.0)
                base = (0.76 + 0.14 * stripe + 0.07 * fine[y][x] + 0.05 * rng.random()) * tint
                # A soft worn patch in the middle of the worktop. No frame: a frame would be painted onto the top.
                cx = (x / float(wood_end) - 0.5) / 0.55
                cy = (y / float(size) - 0.5) / 0.42
                wear = cx * cx + cy * cy
                if wear < 1.0:
                    base *= 0.90 + 0.10 * wear
                r, g, b = 162 * base, 112 * base, 64 * base
                if local < 2 or local >= board_h - 1:
                    r, g, b = r * 0.42, g * 0.38, b * 0.34
                # One knot, off the patch the legs sample (u 0.25 to 0.39, v 0.43 to 0.57).
                kx, ky = int(wood_end * 0.62), int(size * 0.28)
                if (x - kx) ** 2 + (y - ky) ** 2 < 80:
                    r, g, b = r * 0.55, g * 0.48, b * 0.42
            row.append((clamp(r), clamp(g), clamp(b)))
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
    "mahogany": (120, 50, 34),
    "yew": (178, 96, 58),
    "aetherwood": (132, 170, 176),
    "giant_cedar": (170, 70, 48),
}


if __name__ == "__main__":
    textures = os.path.join(ROOT, "textures")
    os.makedirs(textures, exist_ok=True)
    write_png(os.path.join(textures, "wood_planks.png"), planks())
    write_png(os.path.join(textures, "wood_beam.png"), beam())
    write_png(os.path.join(textures, "pillar.png"), pillar())
    write_png(os.path.join(textures, "crafting_table.png"), crafting_table())
    for index, (name, color) in enumerate(KINDS.items()):
        write_png(os.path.join(textures, "wood_%s.png" % name), planks(128, color, 40 + index, nails=False))
    print("wrote textures/wood_planks.png, textures/wood_beam.png, textures/pillar.png, textures/crafting_table.png and the textures of the kinds of wood")
