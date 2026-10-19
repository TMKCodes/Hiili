#!/usr/bin/env python3
"""Generate original terrain and digging textures for the Tomulo engine (CC0).

textures/terrain.png     grayscale detail for the terrain mesh (128x128, tiles seamlessly); the
                         mesh's vertex colors give the material color (grass, soil, clay, rock)
textures/mat_soil.png    material swatches (32x32) for dig debris and the HUD material icons
textures/mat_clay.png
textures/mat_rock.png
textures/hud_digits.png  LCD style digits for the HUD counters: 12 cells of 20x32 pixels,
                         0-9, "L" (liters) and blank (see Primitives::flatQuadCell)
textures/hud_font.png    a 5x7 pixel font for HUD messages, one 24x32 cell per character of
                         FONT_CHARS (keep in sync with HudFontChars in src/application.cpp)

Pure Python, no dependencies, deterministic. Run: python3 tools/generate_terrain_textures.py
"""
import os
import random
import struct
import zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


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


def tiling_noise(size, cells, rng):
    """Smooth value noise in 0..1 that wraps around at the edges."""
    lattice = [[rng.random() for _ in range(cells)] for _ in range(cells)]
    out = []
    for y in range(size):
        row = []
        for x in range(size):
            fx = x * cells / size
            fy = y * cells / size
            x0, y0 = int(fx), int(fy)
            tx, ty = fx - x0, fy - y0
            tx = tx * tx * (3 - 2 * tx)
            ty = ty * ty * (3 - 2 * ty)
            x1, y1 = (x0 + 1) % cells, (y0 + 1) % cells
            a = lattice[y0][x0] * (1 - tx) + lattice[y0][x1] * tx
            b = lattice[y1][x0] * (1 - tx) + lattice[y1][x1] * tx
            row.append(a * (1 - ty) + b * ty)
        out.append(row)
    return out


def detail(size, rng, low, high, speckles):
    octaves = [(tiling_noise(size, 4, rng), 0.5), (tiling_noise(size, 8, rng), 0.3), (tiling_noise(size, 32, rng), 0.2)]
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            v = sum(o[y][x] * w for o, w in octaves)
            row.append(low + (high - low) * v)
        px.append(row)
    # Small pebbles: darker and lighter dots.
    for _ in range(speckles):
        cx, cy = rng.randrange(size), rng.randrange(size)
        r = rng.choice((1, 1, 2))
        shade = rng.choice((-40, -28, 22))
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                if dx * dx + dy * dy <= r * r:
                    yy, xx = (cy + dy) % size, (cx + dx) % size
                    px[yy][xx] = max(0, min(255, px[yy][xx] + shade))
    return px


def terrain(rng):
    gray = detail(128, rng, 175, 255, 260)
    return [[(int(v), int(v), int(v)) for v in row] for row in gray]


def swatch(rng, color, speckles):
    gray = detail(32, rng, 0.75, 1.15, 0)
    px = [[tuple(max(0, min(255, int(c * v))) for c in color) for v in row] for row in gray]
    for _ in range(speckles):
        x, y = rng.randrange(32), rng.randrange(32)
        shade = rng.choice((0.7, 0.8, 1.2))
        px[y][x] = tuple(max(0, min(255, int(c * shade))) for c in px[y][x])
    return px


def ore_swatch(rng, base, fleck, count):
    """Rock with flecks of the ore colour (and a few dark ones)."""
    px = swatch(rng, base, 60)
    for _ in range(count):
        x, y = rng.randrange(1, 31), rng.randrange(1, 31)
        for dx, dy in rng.choice(((0, 0), (0, 0), (1, 0), (0, 1), (1, 1))), (0, 0):
            xx, yy = min(31, x + dx), min(31, y + dy)
            px[yy][xx] = tuple(max(0, min(255, int(c * rng.choice((0.85, 1.0, 1.15))))) for c in fleck)
    return px


def lava_swatch(rng):
    """Molten rock: a glowing orange melt, yellow where it is hottest, under plates of dark crust."""
    size = 32
    heat = [[a * 0.65 + b * 0.35 for a, b in zip(ra, rb)]
            for ra, rb in zip(tiling_noise(size, 4, rng), tiling_noise(size, 8, rng))]
    px = []
    for row in heat:
        out = []
        for v in row:
            if v > 0.58:
                # Crust: dark red-brown rock floating on the melt.
                c = (58, 26, 18)
            else:
                t = max(0.0, min(1.0, (0.58 - v) / 0.3))
                c = (int(220 + 35 * t), int(60 + 150 * t), int(10 + 50 * t))
            out.append(c)
        px.append(out)
    return px


# Seven segments (a top, b top right, c bottom right, d bottom, e bottom left, f top left, g middle).
SEGMENTS = {
    "0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc",
    "5": "afgcd", "6": "afgedc", "7": "abc", "8": "abcdefg", "9": "abfgcd",
    "L": "fed", " ": "",
}


def digits():
    cell_w, cell_h = 20, 32
    cells = "0123456789L "
    background = (26, 28, 34)
    on = (240, 236, 220)
    px = [[background for _ in range(cell_w * len(cells))] for _ in range(cell_h)]
    t = 3  # segment thickness
    left, right, top, middle, bottom = 4, 15, 4, 15, 27
    for i, ch in enumerate(cells):
        ox = i * cell_w
        rects = []
        segs = SEGMENTS[ch]
        if "a" in segs: rects.append((left, top, right, top + t))
        if "g" in segs: rects.append((left, middle, right, middle + t))
        if "d" in segs: rects.append((left, bottom - t, right, bottom))
        if "f" in segs: rects.append((left, top, left + t, middle + t))
        if "b" in segs: rects.append((right - t, top, right, middle + t))
        if "e" in segs: rects.append((left, middle, left + t, bottom))
        if "c" in segs: rects.append((right - t, middle, right, bottom))
        for x0, y0, x1, y1 in rects:
            for y in range(y0, y1):
                for x in range(x0, x1):
                    px[y][ox + x] = on
    return px


FONT_CHARS = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:()!-'/?*_>abcdefghijklmnopqrstuvwxyz;\"#$%&+<=@[\\]^`{|}~\xc5\xc4\xd6\xe5\xe4\xf6"
FONT = {
    "A": [".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "B": ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
    "C": [".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."],
    "D": ["####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."],
    "E": ["#####", "#....", "#....", "####.", "#....", "#....", "#####"],
    "F": ["#####", "#....", "#....", "####.", "#....", "#....", "#...."],
    "G": [".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".####"],
    "H": ["#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "I": [".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."],
    "J": ["..###", "...#.", "...#.", "...#.", "...#.", "#..#.", ".##.."],
    "K": ["#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"],
    "L": ["#....", "#....", "#....", "#....", "#....", "#....", "#####"],
    "M": ["#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"],
    "N": ["#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#"],
    "O": [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "P": ["####.", "#...#", "#...#", "####.", "#....", "#....", "#...."],
    "Q": [".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"],
    "R": ["####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"],
    "S": [".####", "#....", "#....", ".###.", "....#", "....#", "####."],
    "T": ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
    "U": ["#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "V": ["#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."],
    "W": ["#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#."],
    "X": ["#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"],
    "Y": ["#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."],
    "Z": ["#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"],
    "0": [".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."],
    "1": ["..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."],
    "2": [".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"],
    "3": ["####.", "....#", "....#", ".###.", "....#", "....#", "####."],
    "4": ["...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."],
    "5": ["#####", "#....", "####.", "....#", "....#", "#...#", ".###."],
    "6": [".###.", "#....", "#....", "####.", "#...#", "#...#", ".###."],
    "7": ["#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."],
    "8": [".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."],
    "9": [".###.", "#...#", "#...#", ".####", "....#", "....#", ".###."],
    ".": [".....", ".....", ".....", ".....", ".....", ".##..", ".##.."],
    ",": [".....", ".....", ".....", ".....", ".##..", "..#..", ".#..."],
    ":": [".....", ".##..", ".##..", ".....", ".##..", ".##..", "....."],
    "(": ["...#.", "..#..", ".#...", ".#...", ".#...", "..#..", "...#."],
    ")": [".#...", "..#..", "...#.", "...#.", "...#.", "..#..", ".#..."],
    "!": ["..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.."],
    "-": [".....", ".....", ".....", ".###.", ".....", ".....", "....."],
    "'": ["..#..", "..#..", ".#...", ".....", ".....", ".....", "....."],
    "/": ["....#", "...#.", "...#.", "..#..", ".#...", ".#...", "#...."],
    "?": [".###.", "#...#", "....#", "...#.", "..#..", ".....", "..#.."],
    "*": [".....", "#.#.#", ".###.", "#####", ".###.", "#.#.#", "....."],
    "_": [".....", ".....", ".....", ".....", ".....", ".....", "#####"],
    ">": ["#....", ".#...", "..#..", "...#.", "..#..", ".#...", "#...."],
    'a': [".....", ".###.", "....#", ".####", "#...#", ".####", "....."],
    'b': ["#....", "#.##.", "##..#", "#...#", "##..#", "#.##.", "....."],
    'c': [".....", ".###.", "#...#", "#....", "#...#", ".###.", "....."],
    'd': ["....#", ".##.#", "#..##", "#...#", "#..##", ".##.#", "....."],
    'e': [".....", ".###.", "#...#", "#####", "#....", ".###.", "....."],
    'f': ["..##.", ".#...", "###..", ".#...", ".#...", ".#...", "....."],
    'g': [".....", ".###.", "#...#", "#...#", ".####", "....#", ".###."],
    'h': ["#....", "#.##.", "##..#", "#...#", "#...#", "#...#", "....."],
    'i': ["..#..", ".....", ".##..", "..#..", "..#..", ".###.", "....."],
    'j': ["...#.", ".....", "..##.", "...#.", "...#.", "#..#.", ".##.."],
    'k': ["#....", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "....."],
    'l': [".##..", "..#..", "..#..", "..#..", "..#..", ".###.", "....."],
    'm': [".....", "##.#.", "#.#.#", "#.#.#", "#.#.#", "#.#.#", "....."],
    'n': [".....", "#.##.", "##..#", "#...#", "#...#", "#...#", "....."],
    'o': [".....", ".###.", "#...#", "#...#", "#...#", ".###.", "....."],
    'p': [".....", "####.", "#...#", "#...#", "####.", "#....", "#...."],
    'q': [".....", ".####", "#...#", "#...#", ".####", "....#", "....#"],
    'r': [".....", "#.##.", "##..#", "#....", "#....", "#....", "....."],
    's': [".....", ".####", "#....", ".###.", "....#", "####.", "....."],
    't': [".#...", "###..", ".#...", ".#...", ".#...", "..##.", "....."],
    'u': [".....", "#...#", "#...#", "#...#", "#..##", ".##.#", "....."],
    'v': [".....", "#...#", "#...#", "#...#", ".#.#.", "..#..", "....."],
    'w': [".....", "#...#", "#...#", "#.#.#", "#.#.#", ".#.#.", "....."],
    'x': [".....", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "....."],
    'y': [".....", "#...#", "#...#", "#...#", ".####", "....#", ".###."],
    'z': [".....", "#####", "...#.", "..#..", ".#...", "#####", "....."],
    ';': [".....", ".##..", ".##..", ".....", ".##..", "..#..", ".#..."],
    '"': [".#.#.", ".#.#.", ".#.#.", ".....", ".....", ".....", "....."],
    '#': [".#.#.", ".#.#.", "#####", ".#.#.", "#####", ".#.#.", ".#.#."],
    '$': ["..#..", ".####", "#.#..", ".###.", "..#.#", "####.", "..#.."],
    '%': ["##..#", "##.#.", "...#.", "..#..", ".#...", ".#.##", "#..##"],
    '&': [".##..", "#..#.", "#.#..", ".#...", "#.#.#", "#..#.", ".##.#"],
    '+': [".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."],
    '<': ["...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#."],
    '=': [".....", ".....", "#####", ".....", "#####", ".....", "....."],
    '@': [".###.", "#...#", "#.###", "#.#.#", "#.##.", "#....", ".####"],
    '[': [".###.", ".#...", ".#...", ".#...", ".#...", ".#...", ".###."],
    '\\': ["#....", ".#...", ".#...", "..#..", "...#.", "...#.", "....#"],
    ']': [".###.", "...#.", "...#.", "...#.", "...#.", "...#.", ".###."],
    '^': ["..#..", ".#.#.", "#...#", ".....", ".....", ".....", "....."],
    '`': [".#...", "..#..", ".....", ".....", ".....", ".....", "....."],
    '{': ["..##.", ".#...", ".#...", "#....", ".#...", ".#...", "..##."],
    '|': ["..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
    '}': [".##..", "...#.", "...#.", "....#", "...#.", "...#.", ".##.."],
    '~': [".....", ".....", ".#...", "#.#.#", "...#.", ".....", "....."],
    "\xc4": [".#.#.", ".###.", "#...#", "#####", "#...#", "#...#", "#...#"],
    "\xc5": ["..#..", ".#.#.", ".###.", "#...#", "#####", "#...#", "#...#"],
    "\xd6": [".#.#.", ".###.", "#...#", "#...#", "#...#", "#...#", ".###."],
    "\xe4": [".#.#.", ".###.", "....#", ".####", "#...#", ".####", "....."],
    "\xe5": ["..#..", ".###.", "....#", ".####", "#...#", ".####", "....."],
    "\xf6": [".#.#.", ".###.", "#...#", "#...#", "#...#", ".###.", "....."],
}


def write_png_rgba(path, px):
    height, width = len(px), len(px[0])
    raw = b"".join(b"\x00" + bytes(c for p in row for c in p) for row in px)

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def name_font_strip(on=(250, 244, 214, 255)):
    """The same font for names floating in the world: light letters with a dark outline on a transparent background."""
    cell_w, cell_h, scale, ox0, oy0 = 24, 32, 4, 2, 2
    clear = (0, 0, 0, 0)
    outline = (20, 22, 28, 255)
    width = cell_w * len(FONT_CHARS)
    mask = [[False] * width for _ in range(cell_h)]
    for i, ch in enumerate(FONT_CHARS):
        rows = FONT.get(ch)
        if rows is None:
            continue
        for gy, row in enumerate(rows):
            for gx, bit in enumerate(row):
                if bit != "#":
                    continue
                for y in range(scale):
                    for x in range(scale):
                        mask[oy0 + gy * scale + y][i * cell_w + ox0 + gx * scale + x] = True
    px = [[clear] * width for _ in range(cell_h)]
    for y in range(cell_h):
        for x in range(width):
            if mask[y][x]:
                px[y][x] = on
                continue
            # Within 2 pixels of a letter pixel (inside the same cell): outline.
            for dy in range(-1, 2):
                for dx in range(-1, 2):
                    yy, xx = y + dy, x + dx
                    if 0 <= yy < cell_h and 0 <= xx < width and mask[yy][xx] and xx // cell_w == x // cell_w:
                        px[y][x] = outline
    return px


def font_strip():
    cell_w, cell_h, scale, ox0, oy0 = 24, 32, 4, 2, 2
    background = (20, 22, 28)
    on = (250, 244, 214)
    px = [[background for _ in range(cell_w * len(FONT_CHARS))] for _ in range(cell_h)]
    for i, ch in enumerate(FONT_CHARS):
        rows = FONT.get(ch)
        if rows is None:
            continue
        for gy, row in enumerate(rows):
            for gx, bit in enumerate(row):
                if bit != "#":
                    continue
                for y in range(scale):
                    for x in range(scale):
                        px[oy0 + gy * scale + y][i * cell_w + ox0 + gx * scale + x] = on
    return px


def main():
    rng = random.Random(20261005)
    out = os.path.join(ROOT, "textures")
    write_png(os.path.join(out, "terrain.png"), terrain(rng))
    write_png(os.path.join(out, "mat_soil.png"), swatch(rng, (138, 98, 62), 40))
    write_png(os.path.join(out, "mat_clay.png"), swatch(rng, (196, 120, 78), 20))
    write_png(os.path.join(out, "mat_rock.png"), swatch(rng, (140, 140, 146), 60))
    # Materials hidden in the ground (their own random stream, so the textures above do not change).
    rng2 = random.Random(20261007)
    write_png(os.path.join(out, "mat_sand.png"), swatch(rng2, (219, 199, 134), 30))
    write_png(os.path.join(out, "mat_gravel.png"), swatch(rng2, (150, 142, 134), 120))
    write_png(os.path.join(out, "mat_coal.png"), ore_swatch(rng2, (96, 96, 100), (24, 24, 28), 90))
    write_png(os.path.join(out, "mat_iron.png"), ore_swatch(rng2, (120, 118, 120), (150, 80, 62), 80))
    write_png(os.path.join(out, "mat_copper.png"), ore_swatch(rng2, (120, 120, 122), (70, 160, 124), 70))
    write_png(os.path.join(out, "mat_gold.png"), ore_swatch(rng2, (124, 122, 120), (240, 196, 60), 50))
    # The metals of Old School RuneScape (a stream of their own again).
    rng3 = random.Random(20261011)
    write_png(os.path.join(out, "mat_tin.png"), ore_swatch(rng3, (122, 122, 124), (184, 188, 180), 60))
    write_png(os.path.join(out, "mat_silver.png"), ore_swatch(rng3, (124, 124, 128), (214, 218, 230), 50))
    write_png(os.path.join(out, "mat_mithril.png"), ore_swatch(rng3, (118, 120, 128), (76, 88, 170), 60))
    write_png(os.path.join(out, "mat_tungstenite.png"), ore_swatch(rng3, (116, 122, 120), (56, 128, 78), 60))
    write_png(os.path.join(out, "mat_astralite.png"), ore_swatch(rng3, (118, 124, 128), (76, 184, 200), 50))
    # Lava (its own stream again).
    write_png(os.path.join(out, "mat_lava.png"), lava_swatch(random.Random(20261010)))
    write_png(os.path.join(out, "hud_digits.png"), digits())
    write_png(os.path.join(out, "hud_font.png"), font_strip())
    write_png_rgba(os.path.join(out, "hud_font_name.png"), name_font_strip())
    # Names of players who kill others get redder: five steps (the first is the plain one).
    for level, colour in enumerate([(244, 150, 130, 255), (240, 96, 80, 255), (228, 50, 44, 255), (200, 16, 20, 255)], start=1):
        write_png_rgba(os.path.join(out, "hud_font_name_r%d.png" % level), name_font_strip(colour))

    print("Wrote terrain.png, mat_soil.png, mat_clay.png, mat_rock.png, hud_digits.png, hud_font.png, hud_font_name.png to", out)


if __name__ == "__main__":
    main()
