#!/usr/bin/env python3
"""Generate the tree texture for the Tomulo engine (CC0).

textures/tree.png  128x192 atlas of 2 x 3 cells (64 px): bark (brown, vertical streaks), leaves
                   (green speckles), pine needles (dark blue green speckles), birch bark (pale with dark
                   marks) and pale speckled leaves (tinted red or pink by the vertex colors: maple, cherry). The tree meshes (src/Client/terrainview.cpp) sample the middle of a cell, and tint
                   it with vertex colors.
Pure Python, no dependencies. Run: python3 tools/generate_tree_texture.py
"""
import os
import random

from generate_scene_textures import ROOT, clamp, write_png

CELL = 64


def speckled(base, spread, seed, blob=3):
    rng = random.Random(seed)
    # Blocky speckles: a grid of random brightness, blob pixels wide, with a little fine noise on top.
    cells = [[rng.uniform(-spread, spread) for _ in range(CELL // blob + 1)] for _ in range(CELL // blob + 1)]
    px = []
    for y in range(CELL):
        row = []
        for x in range(CELL):
            k = 1.0 + cells[y // blob][x // blob] + rng.uniform(-0.04, 0.04)
            row.append((clamp(base[0] * k), clamp(base[1] * k), clamp(base[2] * k)))
        px.append(row)
    return px


def bark(seed, base=(104, 72, 44), streak=0.16):
    rng = random.Random(seed)
    columns = [rng.uniform(-streak, streak) for _ in range(CELL // 2 + 1)]
    px = []
    for y in range(CELL):
        row = []
        for x in range(CELL):
            # Vertical streaks that wobble a little as they go down, and darker cracks.
            wobble = int(2.0 * ((y // 8) % 3 - 1) * (1 if (x // 6) % 2 else -1))
            k = 1.0 + columns[((x + wobble) // 2) % len(columns)] + rng.uniform(-0.05, 0.05)
            if (x + wobble) % 9 == 0 and (y // 5 + x) % 4 != 0:
                k *= 0.72
            row.append((clamp(base[0] * k), clamp(base[1] * k), clamp(base[2] * k)))
        px.append(row)
    return px


def birch(seed):
    rng = random.Random(seed)
    px = []
    for y in range(CELL):
        row = []
        for x in range(CELL):
            k = 1.0 + rng.uniform(-0.04, 0.04)
            c = (226 * k, 224 * k, 214 * k)
            # Dark horizontal marks, broken up.
            if y % 11 in (3, 4) and (x * 7 + y * 3) % 17 < 9:
                c = (58, 54, 50)
            row.append((clamp(c[0]), clamp(c[1]), clamp(c[2])))
        px.append(row)
    return px


def atlas():
    cells = {
        (0, 0): bark(1),
        (1, 0): speckled((70, 140, 52), 0.22, 2),
        (0, 1): speckled((38, 92, 62), 0.2, 3, blob=2),
        (1, 1): birch(4),
        (0, 2): speckled((222, 222, 222), 0.14, 5),
        (1, 2): speckled((222, 222, 222), 0.14, 6),
    }
    px = []
    for y in range(CELL * 3):
        row = []
        for cx in range(2):
            row.extend(cells[(cx, y // CELL)][y % CELL])
        px.append(row)
    return px


if __name__ == "__main__":
    textures = os.path.join(ROOT, "textures")
    os.makedirs(textures, exist_ok=True)
    write_png(os.path.join(textures, "tree.png"), atlas())
    print("wrote textures/tree.png")
