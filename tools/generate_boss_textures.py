#!/usr/bin/env python3
"""Generate the textures of Krikkenkakkelkookel, the first boss (CC0).

textures/boss_scales.png    64x64 dark green dragon scales (body, neck, head, upper legs).
textures/boss_belly.png     64x64 pale olive plates (belly, jaw).
textures/boss_pig.png       64x64 pig pink skin (lower legs, above the hooves).
textures/boss_mane.png      64x64 flaxen hair in strands (the pony's tail).
textures/boss_hump.png      64x64 sandy camel fur (the humps).
textures/boss_wing.png      64x64 brown eagle feathers (the wings).
textures/boss_quill.png     64x64 dark brown flight feathers with pale shafts (wing tips).
textures/boss_tentacle.png  64x64 purple red with pale suckers (the tentacles, the spine ridges).
textures/boss_antler.png    64x64 knobbly antler bone.
textures/boss_eye.png       64x64 yellow with a black slit (a snake's eye).
Pure Python, no dependencies. Run: python3 tools/generate_boss_textures.py
"""
import os
import random

from generate_scene_textures import ROOT, clamp, tileable_value_noise, write_png


def shade(color, k):
    return (clamp(color[0] * k), clamp(color[1] * k), clamp(color[2] * k))


def scales(size=64):
    # Rows of round scales, each lighter at its rim and darker where the next row overlaps it.
    rng = random.Random(41)
    base, rim = (52, 86, 50), (92, 132, 72)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            sx = (x + (y // 8 % 2) * 4) % 8 - 3.5
            sy = y % 8
            # Distance from the scale's lower curved edge.
            edge = (sx * sx) / 12.0 + sy / 8.0
            k = 0.92 + 0.08 * rng.random()
            if edge > 0.95:
                c = shade(base, 0.62 * k)
            elif edge > 0.75:
                c = shade(rim, k)
            else:
                c = shade(base, (0.85 + 0.25 * (sy / 8.0)) * k)
            row.append(c)
        px.append(row)
    return px


def belly(size=64):
    rng = random.Random(42)
    color = (196, 188, 124)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = 0.94 + 0.06 * rng.random()
            if y % 8 == 0:
                k *= 0.62
            elif y % 8 == 1:
                k *= 1.08
            row.append(shade(color, k))
        px.append(row)
    return px


def mottled(color, spread, cells, seed, size=64):
    rng = random.Random(seed)
    blobs = tileable_value_noise(size, cells, seed)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = (1.0 - spread + 2.0 * spread * blobs[y][x]) * (0.95 + 0.05 * rng.random())
            row.append(shade(color, k))
        px.append(row)
    return px


def strands(color, seed, size=64):
    # Hair falling in strands: each column has its own shade, with a few dark streaks.
    rng = random.Random(seed)
    columns = [0.82 + 0.3 * rng.random() for _ in range(size)]
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = columns[x] * (0.96 + 0.04 * rng.random())
            if (x * 7 + y // 16) % 11 == 0:
                k *= 0.7
            row.append(shade(color, k))
        px.append(row)
    return px


def feathers(color, seed, shaft=None, size=64):
    # Long feathers side by side: a shaft down the middle of each, darker edges.
    rng = random.Random(seed)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            fx = (x + (y // 16 % 2) * 4) % 8
            fy = y % 16
            k = 0.9 + 0.1 * rng.random()
            if fx == 0 or fy == 0:
                k *= 0.7
            if shaft is not None and fx == 4:
                row.append(shade(shaft, 0.95 + 0.05 * rng.random()))
                continue
            k *= 0.9 + 0.2 * (fy / 16.0)
            row.append(shade(color, k))
        px.append(row)
    return px


def tentacle(size=64):
    rng = random.Random(44)
    skin, sucker, ring = (124, 50, 92), (228, 176, 196), (178, 96, 136)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = 0.92 + 0.08 * rng.random()
            # A sucker every 16 px, the rows offset.
            cx = (x + (y // 16 % 2) * 8) % 16 - 7.5
            cy = y % 16 - 7.5
            d = cx * cx + cy * cy
            if d < 12:
                row.append(shade(sucker, k))
            elif d < 22:
                row.append(shade(ring, k))
            else:
                row.append(shade(skin, k))
        px.append(row)
    return px


def antler(size=64):
    rng = random.Random(45)
    bumps = tileable_value_noise(size, 8, 45)
    color = (178, 150, 110)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = (0.72 + 0.4 * bumps[y][x]) * (0.94 + 0.06 * rng.random())
            row.append(shade(color, k))
        px.append(row)
    return px


def snake_eye(size=64):
    # Yellow iris, a narrow black slit in the middle, darker toward the edges.
    rng = random.Random(46)
    iris = (244, 206, 40)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            dx = abs(x - 31.5) / 31.5
            dy = abs(y - 31.5) / 31.5
            slit = abs(x - 31.5) < 3.0 + 2.0 * (1.0 - dy * dy)
            if slit:
                row.append((14, 10, 8))
                continue
            k = (1.05 - 0.45 * max(dx, dy) ** 2) * (0.94 + 0.06 * rng.random())
            row.append(shade(iris, k))
        px.append(row)
    return px


def main():
    out = os.path.join(ROOT, "textures")
    write_png(os.path.join(out, "boss_scales.png"), scales())
    write_png(os.path.join(out, "boss_belly.png"), belly())
    write_png(os.path.join(out, "boss_pig.png"), mottled((226, 158, 148), 0.08, 4, 47))
    write_png(os.path.join(out, "boss_mane.png"), strands((228, 206, 150), 48))
    write_png(os.path.join(out, "boss_hump.png"), mottled((196, 150, 94), 0.14, 8, 49))
    write_png(os.path.join(out, "boss_wing.png"), feathers((112, 74, 42), 50))
    write_png(os.path.join(out, "boss_quill.png"), feathers((56, 40, 28), 51, shaft=(214, 200, 170)))
    write_png(os.path.join(out, "boss_tentacle.png"), tentacle())
    write_png(os.path.join(out, "boss_antler.png"), antler())
    write_png(os.path.join(out, "boss_eye.png"), snake_eye())


if __name__ == "__main__":
    main()
