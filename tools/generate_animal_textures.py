#!/usr/bin/env python3
"""Generate the textures of the sheep, the wolf, the horse, the unicorn, the pig and the crocodile (CC0).

textures/sheep_wool.png        64x64 off-white curly fleece.
textures/sheep_wool_black.png  64x64 the fleece of a black sheep.
textures/sheep_face.png        64x64 pale grey brown (face and legs).
textures/wolf_fur.png          64x64 grey fur with darker streaks.
textures/wolf_pale.png         64x64 cream (belly, muzzle, tail tip).
textures/wolf_eye.png          64x64 amber (eyes).
textures/horse_coat_0..3.png   64x64 a horse's coat: bay, chestnut, black and dapple grey.
textures/horse_mane_0..3.png   64x64 the mane and tail that go with each coat.
textures/horse_hoof.png        64x64 dark horn (hooves, stirrups).
textures/horse_saddle.png      64x64 brown leather with stitching (the saddle of a ridden horse).
textures/unicorn_coat.png      64x64 pearly white.
textures/unicorn_mane.png      64x64 pale rainbow bands.
textures/unicorn_horn.png      64x64 gold spiral.
textures/pig_skin.png          64x64 pink skin with a few bristles.
textures/pig_snout.png         64x64 darker pink (snout, ears, tail).
textures/croc_skin.png         64x64 olive green scales.
textures/croc_dark.png         64x64 dark scales (the ridge along its back and tail).
textures/croc_belly.png        64x64 pale yellow belly plates.
textures/dolphin_skin.png      64x64 smooth blue grey.
textures/dolphin_belly.png     64x64 pale grey white.
textures/shark_skin.png        64x64 darker slate grey.
textures/shark_belly.png       64x64 white.
textures/whale_skin.png        64x64 deep blue grey with pale barnacle spots.
textures/whale_belly.png       64x64 pale grooved throat.
textures/octopus_skin.png      64x64 reddish orange with darker spots.
Pure Python, no dependencies. Run: python3 tools/generate_animal_textures.py
"""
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


def fleece(color, seed, size=64):
    # Little curls: a bright ring round a darker middle, in a staggered grid.
    rng = random.Random(seed)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            cx = (x + (y // 6 % 2) * 3) % 6 - 2.5
            cy = y % 6 - 2.5
            d = (cx * cx + cy * cy) ** 0.5
            k = 1.0 if 1.2 < d < 2.6 else 0.86
            k *= 0.92 + 0.08 * rng.random()
            row.append((clamp(color[0] * k), clamp(color[1] * k), clamp(color[2] * k)))
        px.append(row)
    return px


def fur(color, streak, seed, size=64):
    # Hairs along the body: vertical streaks of a second colour over a noisy base.
    rng = random.Random(seed)
    blobs = tileable_value_noise(size, 4, seed)
    columns = [rng.random() for _ in range(size)]
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = 0.9 + 0.1 * rng.random()
            c = streak if columns[x] * 0.6 + blobs[y][x] * 0.6 > 0.82 else color
            row.append((clamp(c[0] * k), clamp(c[1] * k), clamp(c[2] * k)))
        px.append(row)
    return px


def coat(color, seed, dapple=None, size=64):
    # A short glossy coat: soft noise, and for a grey horse lighter dapples.
    rng = random.Random(seed)
    blobs = tileable_value_noise(size, 6, seed)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = 0.9 + 0.12 * blobs[y][x] + 0.04 * rng.random()
            c = color
            if dapple is not None and blobs[y][x] > 0.62:
                c = dapple
            row.append((clamp(c[0] * k), clamp(c[1] * k), clamp(c[2] * k)))
        px.append(row)
    return px


def mane(color, seed, size=64):
    # Long hair: thin vertical strands of slightly different shades.
    rng = random.Random(seed)
    shades = [0.75 + 0.35 * rng.random() for _ in range(size)]
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = shades[x] * (0.95 + 0.05 * rng.random())
            row.append((clamp(color[0] * k), clamp(color[1] * k), clamp(color[2] * k)))
        px.append(row)
    return px


def rainbow_mane(size=64):
    rng = random.Random(77)
    bands = [(255, 190, 210), (255, 220, 170), (250, 245, 175), (190, 240, 200), (180, 215, 255), (215, 190, 255)]
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            c = bands[(x // 4 + y // 16) % len(bands)]
            k = 0.9 + 0.1 * rng.random()
            row.append((clamp(c[0] * k), clamp(c[1] * k), clamp(c[2] * k)))
        px.append(row)
    return px


def spiral_horn(size=64):
    rng = random.Random(78)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            # Diagonal grooves winding round the horn.
            k = 1.0 if (x + y) % 8 < 5 else 0.78
            k *= 0.94 + 0.06 * rng.random()
            row.append((clamp(240 * k), clamp(200 * k), clamp(96 * k)))
        px.append(row)
    return px


def saddle(size=64):
    rng = random.Random(79)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = 0.9 + 0.1 * rng.random()
            c = (120, 70, 38)
            # A line of pale stitches round the edge.
            if (x in (4, size - 5) or y in (4, size - 5)) and (x + y) % 4 < 2:
                c = (214, 190, 150)
            row.append((clamp(c[0] * k), clamp(c[1] * k), clamp(c[2] * k)))
        px.append(row)
    return px


def bristly(color, seed, size=64):
    # Smooth skin with a scatter of short pale bristles.
    rng = random.Random(seed)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = 0.95 + 0.05 * rng.random()
            if rng.random() < 0.03:
                k = 1.12
            row.append((clamp(color[0] * k), clamp(color[1] * k), clamp(color[2] * k)))
        px.append(row)
    return px


def scales(color, seed, cell=6, size=64):
    # Rows of square scales, each a little different, with dark seams between them.
    rng = random.Random(seed)
    shade = {}
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            sx = (x + (y // cell % 2) * (cell // 2)) // cell
            sy = y // cell
            if (sx, sy) not in shade:
                shade[(sx, sy)] = 0.82 + 0.3 * rng.random()
            seam = (x + (y // cell % 2) * (cell // 2)) % cell == 0 or y % cell == 0
            k = shade[(sx, sy)] * (0.6 if seam else 1.0)
            row.append((clamp(color[0] * k), clamp(color[1] * k), clamp(color[2] * k)))
        px.append(row)
    return px


def spotted(color, spot, chance, seed, size=64):
    # A smooth skin with small round spots of another colour.
    rng = random.Random(seed)
    spots = [(rng.randrange(size), rng.randrange(size), rng.uniform(1.0, 2.6)) for _ in range(int(chance * size))]
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = 0.94 + 0.06 * rng.random()
            c = color
            for sx, sy, r in spots:
                dx = min(abs(x - sx), size - abs(x - sx))
                dy = min(abs(y - sy), size - abs(y - sy))
                if dx * dx + dy * dy <= r * r:
                    c = spot
                    break
            row.append((clamp(c[0] * k), clamp(c[1] * k), clamp(c[2] * k)))
        px.append(row)
    return px


def grooved(color, seed, size=64):
    # Pale lengthwise grooves (a whale's throat).
    rng = random.Random(seed)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            k = (0.8 if y % 5 == 0 else 1.0) * (0.95 + 0.05 * rng.random())
            row.append((clamp(color[0] * k), clamp(color[1] * k), clamp(color[2] * k)))
        px.append(row)
    return px


def main():
    out = os.path.join(ROOT, "textures")
    write_png(os.path.join(out, "sheep_wool.png"), fleece((238, 232, 216), 31))
    write_png(os.path.join(out, "sheep_wool_black.png"), fleece((58, 52, 50), 32))
    write_png(os.path.join(out, "sheep_face.png"), flat(64, (176, 160, 140), 0.06, 33))
    write_png(os.path.join(out, "wolf_fur.png"), fur((128, 126, 122), (78, 74, 70), 34))
    write_png(os.path.join(out, "wolf_pale.png"), flat(64, (222, 214, 196), 0.06, 35))
    write_png(os.path.join(out, "wolf_eye.png"), flat(64, (232, 176, 40), 0.05, 36))
    coats = [
        coat((132, 78, 42), 41),
        coat((176, 98, 50), 42),
        coat((36, 32, 32), 43),
        coat((176, 176, 172), 44, dapple=(222, 222, 218)),
    ]
    manes = [(28, 22, 20), (150, 84, 40), (22, 20, 20), (236, 234, 228)]
    for i in range(4):
        write_png(os.path.join(out, "horse_coat_%d.png" % i), coats[i])
        write_png(os.path.join(out, "horse_mane_%d.png" % i), mane(manes[i], 50 + i))
    write_png(os.path.join(out, "horse_hoof.png"), flat(64, (54, 46, 40), 0.08, 55))
    write_png(os.path.join(out, "horse_saddle.png"), saddle())
    write_png(os.path.join(out, "unicorn_coat.png"), coat((246, 244, 250), 56))
    write_png(os.path.join(out, "unicorn_mane.png"), rainbow_mane())
    write_png(os.path.join(out, "unicorn_horn.png"), spiral_horn())
    write_png(os.path.join(out, "pig_skin.png"), bristly((236, 168, 168), 61))
    write_png(os.path.join(out, "pig_snout.png"), flat(64, (214, 128, 134), 0.06, 62))
    write_png(os.path.join(out, "croc_skin.png"), scales((84, 104, 54), 63))
    write_png(os.path.join(out, "croc_dark.png"), scales((48, 60, 32), 64, cell=4))
    write_png(os.path.join(out, "croc_belly.png"), scales((214, 206, 150), 65, cell=8))
    write_png(os.path.join(out, "dolphin_skin.png"), coat((112, 132, 152), 66))
    write_png(os.path.join(out, "dolphin_belly.png"), flat(64, (226, 230, 234), 0.04, 67))
    write_png(os.path.join(out, "shark_skin.png"), coat((92, 106, 120), 68))
    write_png(os.path.join(out, "shark_belly.png"), flat(64, (236, 236, 234), 0.04, 69))
    write_png(os.path.join(out, "whale_skin.png"), spotted((52, 64, 82), (176, 180, 176), 0.5, 70))
    write_png(os.path.join(out, "whale_belly.png"), grooved((206, 210, 214), 71))
    write_png(os.path.join(out, "octopus_skin.png"), spotted((206, 94, 62), (150, 56, 40), 1.2, 72))


if __name__ == "__main__":
    main()
