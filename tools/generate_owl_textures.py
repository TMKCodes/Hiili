#!/usr/bin/env python3
"""Generate the textures of the Majestic Owl, the sky raid's boss (CC0).

textures/owl_feather.png   64x64 golden tawny feathers barred with dark brown (body, head).
textures/owl_breast.png    64x64 buff breast with fine dark bars and streaks (breast, legs).
textures/owl_face.png      64x64 rusty facial disc with fine radiating lines.
textures/owl_rim.png       64x64 near black, the rim round the disc.
textures/owl_eye.png       64x64 glowing amber with a round black pupil.
textures/owl_beak.png      64x64 dark slate horn, paler toward the tip.
textures/owl_bib.png       64x64 white throat feathers.
textures/owl_tuft.png      64x64 dark brown streaked tufts (ear tufts, brows).
textures/owl_covert.png    64x64 bronze scalloped coverts with pale spots (the arm of the wing, the mantle).
textures/owl_primary.png   64x64 flight feathers banded gold and dark brown, pale shafts (the hand, the tail).
textures/owl_toe.png       64x64 yellow scaly toes.
textures/owl_talon.png     64x64 glossy black talons.
Pure Python, no dependencies. Run: python3 tools/generate_owl_textures.py
"""
import math
import os
import random

from generate_scene_textures import ROOT, clamp, tileable_value_noise, write_png


def shade(color, k):
    return (clamp(color[0] * k), clamp(color[1] * k), clamp(color[2] * k))


def mix(a, b, t):
    return (clamp(a[0] + (b[0] - a[0]) * t), clamp(a[1] + (b[1] - a[1]) * t), clamp(a[2] + (b[2] - a[2]) * t))


def feather(size=64):
    # Golden tawny with wavy dark bars, each feather's edge a little lighter (a gold sheen).
    rng = random.Random(71)
    noise = tileable_value_noise(size, 8, 72)
    base, bar, gold = (170, 120, 56), (66, 42, 22), (222, 176, 92)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            wave = math.sin((x / size) * 2 * math.pi * 2 + noise[y][x] * 2.5) * 1.6
            band = (y + wave) % 10
            k = 0.9 + 0.18 * noise[y][x] + 0.06 * rng.random()
            if band < 2.2:
                c = shade(bar, k)
            elif band > 8.2:
                c = shade(mix(base, gold, 0.6), k)
            else:
                c = shade(base, k)
            row.append(c)
        px.append(row)
    return px


def breast(size=64):
    rng = random.Random(73)
    noise = tileable_value_noise(size, 8, 74)
    base, bar = (228, 206, 158), (88, 60, 34)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            wave = math.sin((x / size) * 2 * math.pi * 3 + noise[y][x] * 3.0) * 1.2
            band = (y + wave) % 7
            streak = abs(((x + 3 * noise[y][x]) % 16) - 8) < 0.7 and (y % 16) < 9
            k = 0.92 + 0.12 * noise[y][x] + 0.05 * rng.random()
            c = shade(bar, k) if band < 1.1 or streak else shade(base, k)
            row.append(c)
        px.append(row)
    return px


def face(size=64):
    rng = random.Random(75)
    base = (196, 112, 52)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            angle = math.atan2(y - size / 2, x - size / 2)
            line = 0.5 + 0.5 * math.sin(angle * 24)
            k = 0.86 + 0.16 * line + 0.05 * rng.random()
            row.append(shade(base, k))
        px.append(row)
    return px


def flat(color, seed, spread=0.08, size=64):
    rng = random.Random(seed)
    noise = tileable_value_noise(size, 8, seed + 1)
    return [[shade(color, 1.0 - spread + 2 * spread * (0.6 * noise[y][x] + 0.4 * rng.random())) for x in range(size)] for y in range(size)]


def eye(size=64):
    # Glowing amber, brighter toward the middle, a round black pupil and a bright fleck.
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            dx, dy = (x - size / 2 + 0.5) / (size / 2), (y - size / 2 + 0.5) / (size / 2)
            r = math.sqrt(dx * dx + dy * dy)
            if r < 0.34:
                c = (8, 6, 6)
            elif r < 0.4:
                c = (120, 60, 10)
            else:
                c = mix((255, 196, 48), (226, 112, 12), min(1.0, (r - 0.4) / 0.6))
            if (dx + 0.18) ** 2 + (dy + 0.2) ** 2 < 0.012:
                c = (255, 250, 230)
            row.append(c)
        px.append(row)
    return px


def beak(size=64):
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            t = y / (size - 1)
            row.append(mix((44, 44, 50), (96, 94, 100), t * t))
        px.append(row)
    return px


def tuft(size=64):
    rng = random.Random(77)
    noise = tileable_value_noise(size, 8, 78)
    base, dark, light = (82, 56, 30), (34, 22, 12), (150, 110, 60)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            s = (x + 2 * noise[y][x]) % 6
            c = dark if s < 1.4 else light if s > 5.2 else base
            row.append(shade(c, 0.9 + 0.15 * rng.random()))
        px.append(row)
    return px


def covert(size=64):
    # Rows of scalloped feathers, bronze, darker where the next row overlaps, a pale spot at each tip.
    rng = random.Random(79)
    base, dark, spot = (138, 92, 44), (70, 46, 22), (232, 210, 160)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            sx = (x + (y // 10 % 2) * 6) % 12 - 5.5
            sy = y % 10
            edge = (sx * sx) / 30.0 + sy / 10.0
            k = 0.9 + 0.12 * rng.random()
            if sx * sx + (sy - 7.5) ** 2 < 2.2:
                c = shade(spot, k)
            elif edge > 0.95:
                c = shade(dark, k)
            else:
                c = shade(base, (0.82 + 0.3 * (sy / 10.0)) * k)
            row.append(c)
        px.append(row)
    return px


def primary(size=64):
    # Long feathers side by side (along y), banded gold and dark brown across, a pale shaft down each.
    rng = random.Random(81)
    gold, brown, shaft = (200, 152, 80), (72, 46, 24), (236, 222, 190)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            fx = x % 16
            band = (y + fx * 0.4) % 12
            k = 0.9 + 0.12 * rng.random()
            if fx in (7, 8):
                c = shade(shaft, k)
            elif fx == 0 or fx == 15:
                c = shade(brown, 0.7 * k)
            else:
                c = shade(brown if band < 4.5 else gold, k)
            row.append(c)
        px.append(row)
    return px


def toe(size=64):
    rng = random.Random(83)
    base = (214, 180, 70)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            ring = (x % 8 == 0)
            k = (0.7 if ring else 0.95) + 0.1 * rng.random()
            row.append(shade(base, k))
        px.append(row)
    return px


def transpose(px):
    return [list(row) for row in zip(*px)]


def main():
    out = os.path.join(ROOT, "textures")
    textures = {
        # (Turned a quarter: on the owl's upright eggs the bars then go round the body, as an owl's do.)
        "owl_feather.png": transpose(feather()),
        "owl_breast.png": transpose(breast()),
        "owl_face.png": face(),
        "owl_rim.png": flat((34, 22, 14), 85),
        "owl_eye.png": eye(),
        "owl_beak.png": beak(),
        "owl_bib.png": flat((240, 236, 226), 87, 0.05),
        "owl_tuft.png": tuft(),
        "owl_covert.png": covert(),
        "owl_primary.png": primary(),
        "owl_toe.png": toe(),
        "owl_talon.png": flat((26, 24, 26), 89, 0.1),
    }
    for name, px in textures.items():
        write_png(os.path.join(out, name), px)
        print("wrote", name)


if __name__ == "__main__":
    main()
