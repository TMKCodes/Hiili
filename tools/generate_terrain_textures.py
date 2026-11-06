#!/usr/bin/env python3
"""Generate original terrain and digging textures for the Tomulo engine (CC0).

textures/terrain.png     detail for the terrain mesh (512x512, tiles seamlessly), the height of the surface
                         of a kind of ground in each channel: red grass, green lumps (soil, clay, gravel),
                         blue cracks (rock, ores), alpha grains (sand, snow, ice; the mesh's uv says which,
                         see shader.frag); the mesh's vertex colors give the material color
textures/mat_soil.png    material swatches (32x32) for dig debris and the HUD material icons
textures/mat_clay.png
textures/mat_rock.png
textures/hud_digits.png  LCD style digits for the HUD counters: 12 cells of 20x32 pixels,
                         0-9, "L" (liters) and blank (see Primitives::flatQuadCell)
textures/hud_font.png    a 5x7 pixel font for HUD messages, one 24x32 cell per character of
                         FONT_CHARS (keep in sync with HudFontChars in src/application.cpp)

Pure Python, no dependencies, deterministic. Run: python3 tools/generate_terrain_textures.py
"""
import math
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


def layered(size, rng, layers):
    """Several tiling noises added up: layers are (cells, weight)."""
    octaves = [(tiling_noise(size, cells, rng), weight) for cells, weight in layers]
    return [[sum(o[y][x] * w for o, w in octaves) for x in range(size)] for y in range(size)]


def worley(size, cells, rng, warp, warp_amount):
    """Stones of a tiling Voronoi pattern: per pixel the distance to the nearest point, to the next one, and a number of that stone."""
    points = [[(rng.random(), rng.random(), rng.random()) for _ in range(cells)] for _ in range(cells)]
    out = []
    for y in range(size):
        row = []
        for x in range(size):
            fx = x * cells / size + (warp[y][x] - 0.5) * warp_amount
            fy = y * cells / size + (warp[(y + size // 3) % size][(x + size // 3) % size] - 0.5) * warp_amount
            cx, cy = math.floor(fx), math.floor(fy)
            near, next_near, mark = 9.0, 9.0, 0.0
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    px, py, m = points[(cy + dy) % cells][(cx + dx) % cells]
                    ddx, ddy = cx + dx + px - fx, cy + dy + py - fy
                    d = ddx * ddx + ddy * ddy
                    if d < near:
                        near, next_near, mark = d, near, m
                    elif d < next_near:
                        next_near = d
            row.append((near ** 0.5, next_near ** 0.5, mark))
        out.append(row)
    return out


def normalized(height, spread):
    """Mean 0.5 and the given standard deviation, within 0..1: every kind is as bright on average, however far off it is seen."""
    values = [v for row in height for v in row]
    mean = sum(values) / len(values)
    deviation = (sum((v - mean) ** 2 for v in values) / len(values)) ** 0.5
    return [[max(0.0, min(1.0, 0.5 + (v - mean) / deviation * spread)) for v in row] for row in height]


def grass_height(size, rng):
    """Blades lying every way, lighter towards the tip: the gaps between them are the dark of the roots."""
    clumps = layered(size, rng, [(5, 0.6), (13, 0.4)])
    lean = layered(size, rng, [(4, 1.0)])
    height = [[0.12 + 0.3 * c for c in row] for row in clumps]
    for _ in range(9000):
        x, y = rng.uniform(0, size), rng.uniform(0, size)
        angle = lean[int(y)][int(x)] * 12.6 + rng.gauss(0.0, 0.55)
        length = rng.randint(14, 38)
        bright = 0.42 + 0.58 * rng.random() * (0.55 + 0.75 * clumps[int(y)][int(x)])
        dx, dy = math.cos(angle), math.sin(angle)
        for step in range(length):
            along = step / length
            # Wide at the foot, a point at the tip.
            half = 2.0 * (1.0 - along) + 0.6
            for across in range(-2, 3):
                edge = 1.0 - min(1.0, abs(across) / half)
                if edge > 0.0:
                    px, py = int(x + dx * step - dy * across) % size, int(y + dy * step + dx * across) % size
                    height[py][px] = bright * (0.45 + 0.55 * along) * (0.7 + 0.3 * edge)
    return normalized(height, 0.2)


def lumps_height(size, rng):
    """Clods and pebbles of two sizes on a fine crumble."""
    warp = layered(size, rng, [(16, 0.7), (41, 0.3)])
    big = worley(size, 11, rng, warp, 1.1)
    small = worley(size, 29, rng, warp, 1.3)
    crumble = layered(size, rng, [(64, 0.45), (128, 0.35), (256, 0.2)])
    height = []
    for y in range(size):
        row = []
        for x in range(size):
            a, _, mark_a = big[y][x]
            b, _, mark_b = small[y][x]
            dome_a = max(0.0, 1.0 - (a / 0.62) ** 2) * (0.35 + 0.65 * mark_a)
            dome_b = max(0.0, 1.0 - (b / 0.6) ** 2) * (0.25 + 0.55 * mark_b)
            row.append(max(dome_a, dome_b) * 0.75 + crumble[y][x] * 0.55)
        height.append(row)
    return normalized(height, 0.2)


def cracks_height(size, rng):
    """Slabs of rock that differ a little, with a net of dark cracks between them and smaller ones across them."""
    warp = layered(size, rng, [(7, 0.55), (19, 0.3), (47, 0.15)])
    slabs = worley(size, 6, rng, warp, 0.9)
    chips = worley(size, 17, rng, warp, 1.1)
    rough = layered(size, rng, [(24, 0.4), (64, 0.35), (160, 0.25)])
    height = []
    for y in range(size):
        row = []
        for x in range(size):
            near, far, mark = slabs[y][x]
            near2, far2, mark2 = chips[y][x]
            crack = min(1.0, (far - near) / 0.07)
            crack2 = min(1.0, (far2 - near2) / 0.11)
            face = 0.45 + 0.3 * mark + 0.14 * mark2 + (rough[y][x] - 0.5) * 0.95
            row.append(face * (0.3 + 0.7 * crack) * (0.72 + 0.28 * crack2))
        height.append(row)
    return normalized(height, 0.2)


def grains_height(size, rng):
    """Low ripples the wind leaves, grain on grain, and now and then a darker or lighter speck."""
    warp = layered(size, rng, [(4, 0.65), (11, 0.35)])
    fine = layered(size, rng, [(128, 0.45), (256, 0.55)])
    height = []
    for y in range(size):
        row = []
        for x in range(size):
            # Faint and bent hard: a clean sine here lined up with itself over a long smooth dune (two scales in
            # shader.frag) as parallel bands.
            wave = math.sin(2.0 * math.pi * ((21 * x + 12 * y) / size + warp[y][x] * 7.0))
            row.append(wave * 0.045 +(fine[y][x] - 0.5) * 0.75 + (rng.random() - 0.5) * 0.3)
        height.append(row)
    for _ in range(2200):
        x, y, shade = rng.randrange(size), rng.randrange(size), rng.choice((-0.55, -0.4, 0.4))
        for dx, dy in ((0, 0), (1, 0), (0, 1), (1, 1)):
            height[(y + dy) % size][(x + dx) % size] += shade
    return normalized(height, 0.17)


def srgb_encoded(linear):
    """The byte a texture read as sRGB (as the game's are) gives back as this value."""
    encoded = 12.92 * linear if linear <= 0.0031308 else 1.055 * linear ** (1.0 / 2.4) - 0.055
    return int(encoded * 255.0 + 0.5)


def terrain(rng):
    size = 512
    grass = grass_height(size, rng)
    lumps = lumps_height(size, rng)
    cracks = cracks_height(size, rng)
    grains = grains_height(size, rng)
    # Alpha is read as it is, and stays above 0.2: shader.frag throws away what is under 0.1 before it knows what it is
    # drawing, and the water is drawn with this texture too.
    return [[(srgb_encoded(grass[y][x]), srgb_encoded(lumps[y][x]), srgb_encoded(cracks[y][x]), int((0.2 + 0.8 * grains[y][x]) * 255.0 + 0.5))
             for x in range(size)] for y in range(size)]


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
    write_png_rgba(os.path.join(out, "terrain.png"), terrain(random.Random(20261102)))
    # (What the terrain's old texture drew from this stream, so the textures below do not change.)
    detail(128, rng, 175, 255, 260)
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
    # Private messages in the chat (/msg, /r): their own colour, a light violet.
    write_png_rgba(os.path.join(out, "hud_font_name_w.png"), name_font_strip((228, 156, 250, 255)))

    print("Wrote terrain.png, mat_soil.png, mat_clay.png, mat_rock.png, hud_digits.png, hud_font.png, hud_font_name.png to", out)


if __name__ == "__main__":
    main()
