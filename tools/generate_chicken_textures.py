#!/usr/bin/env python3
"""Generate the textures of the chicken, the cow, the duck, the frog, the crow and the eagle (CC0).

textures/chicken_feather.png  64x64 white feathers (body, head, tail).
textures/chicken_comb.png     64x64 red (comb).
textures/chicken_beak.png     64x64 orange yellow (beak and legs).
textures/chicken_eye.png      64x64 near black (eyes).
textures/cow_hide.png        128x128 white with black patches (body, head).
textures/cow_dark.png        64x64 dark brown black (legs, ears, tail).
textures/cow_pink.png        64x64 pink (muzzle, udder).
textures/cow_horn.png        64x64 cream (horns).
textures/duck_body.png       64x64 brown speckled feathers (a mallard's body).
textures/duck_head.png       64x64 glossy green (its head).
textures/duck_wing.png       64x64 grey feathers (wings).
textures/frog_skin.png       64x64 mottled green (a frog's back and legs).
textures/frog_belly.png      64x64 pale yellow green (its belly and throat).
textures/crow_feather.png    64x64 glossy blue black feathers (a crow).
textures/crow_beak.png       64x64 dark grey (its beak and legs).
textures/eagle_feather.png   64x64 dark brown feathers (an eagle's body and wings).
textures/eagle_white.png     64x64 white feathers (its head and tail).
textures/eagle_beak.png      64x64 yellow (its beak and feet).
Pure Python, no dependencies. Run: python3 tools/generate_chicken_textures.py
"""
import math
import os
import random

from generate_scene_textures import ROOT, clamp, tileable_value_noise, write_png


def flat(size, color, spread, seed):
    rng = random.Random(seed)
    px = []
    for _ in range(size):
        row = []
        for _ in range(size):
            k = 1.0 - spread + spread * 2.0 * rng.random()
            row.append((clamp(color[0] * k), clamp(color[1] * k), clamp(color[2] * k)))
        px.append(row)
    return px


def feathers(size=64):
    rng = random.Random(5)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            # Rows of overlapping scales.
            sx = (x + (y // 8 % 2) * 4) % 8
            sy = y % 8
            edge = 0.9 if (sx == 0 or sy == 0) else 1.0
            k = (0.93 + 0.07 * rng.random()) * edge
            row.append((clamp(245 * k), clamp(243 * k), clamp(236 * k)))
        px.append(row)
    return px


def tinted_feathers(color, seed, speckle=0.0, size=64):
    rng = random.Random(seed)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            sx = (x + (y // 8 % 2) * 4) % 8
            sy = y % 8
            edge = 0.85 if (sx == 0 or sy == 0) else 1.0
            k = (0.92 + 0.08 * rng.random()) * edge
            if speckle and rng.random() < speckle:
                k *= 0.6
            row.append((clamp(color[0] * k), clamp(color[1] * k), clamp(color[2] * k)))
        px.append(row)
    return px


def mottled(color, dark, seed, size=64):
    rng = random.Random(seed)
    blobs = tileable_value_noise(size, 4, seed)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = 0.93 + 0.07 * rng.random()
            c = dark if blobs[y][x] > 0.6 else color
            row.append((clamp(c[0] * k), clamp(c[1] * k), clamp(c[2] * k)))
        px.append(row)
    return px


def cow_hide(size=128):
    rng = random.Random(11)
    blobs = tileable_value_noise(size, 4, 17)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = 0.94 + 0.06 * rng.random()
            if blobs[y][x] > 0.56:
                r, g, b = 34 * k, 30 * k, 30 * k
            else:
                r, g, b = 244 * k, 240 * k, 232 * k
            row.append((clamp(r), clamp(g), clamp(b)))
        px.append(row)
    return px


def main():
    out = os.path.join(ROOT, "textures")
    write_png(os.path.join(out, "chicken_feather.png"), feathers())
    write_png(os.path.join(out, "chicken_comb.png"), flat(64, (205, 36, 40), 0.06, 1))
    write_png(os.path.join(out, "chicken_beak.png"), flat(64, (232, 160, 40), 0.06, 2))
    write_png(os.path.join(out, "chicken_eye.png"), flat(64, (20, 18, 18), 0.1, 3))
    write_png(os.path.join(out, "cow_hide.png"), cow_hide())
    write_png(os.path.join(out, "cow_dark.png"), flat(64, (46, 36, 32), 0.08, 4))
    write_png(os.path.join(out, "cow_pink.png"), flat(64, (232, 160, 160), 0.06, 5))
    write_png(os.path.join(out, "cow_horn.png"), flat(64, (232, 222, 196), 0.06, 6))
    write_png(os.path.join(out, "duck_body.png"), tinted_feathers((150, 112, 80), 21, 0.12))
    write_png(os.path.join(out, "duck_head.png"), tinted_feathers((30, 104, 62), 22))
    write_png(os.path.join(out, "duck_wing.png"), tinted_feathers((150, 152, 158), 23))
    write_png(os.path.join(out, "frog_skin.png"), mottled((78, 140, 58), (40, 80, 34), 24))
    write_png(os.path.join(out, "frog_belly.png"), flat(64, (204, 214, 140), 0.06, 25))
    write_png(os.path.join(out, "crow_feather.png"), tinted_feathers((38, 38, 48), 26))
    write_png(os.path.join(out, "crow_beak.png"), flat(64, (52, 50, 52), 0.08, 27))
    write_png(os.path.join(out, "eagle_feather.png"), tinted_feathers((92, 62, 38), 28, 0.08))
    write_png(os.path.join(out, "eagle_white.png"), tinted_feathers((242, 240, 232), 29))
    write_png(os.path.join(out, "eagle_beak.png"), flat(64, (228, 178, 42), 0.06, 30))


if __name__ == "__main__":
    main()
