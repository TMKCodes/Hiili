#!/usr/bin/env python3
"""Generate original scene textures for the Tomulo engine (CC0).

textures/ground.png  256x256 seamless grass with a faint grid line on the tile border,
                     meant to be repeated across the ground plane.
textures/crate.png   256x256 wooden crate with planks, a frame and a diagonal brace.
Pure Python, no dependencies. Run: python3 tools/generate_scene_textures.py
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


def tileable_value_noise(size, cells, seed):
    """Smooth value noise that wraps around the edges, so the texture tiles seamlessly."""
    rng = random.Random(seed)
    grid = [[rng.random() for _ in range(cells)] for _ in range(cells)]
    out = [[0.0] * size for _ in range(size)]
    for y in range(size):
        fy = y * cells / size
        y0 = int(fy) % cells
        y1 = (y0 + 1) % cells
        ty = fy - int(fy)
        ty = ty * ty * (3 - 2 * ty)
        for x in range(size):
            fx = x * cells / size
            x0 = int(fx) % cells
            x1 = (x0 + 1) % cells
            tx = fx - int(fx)
            tx = tx * tx * (3 - 2 * tx)
            top = grid[y0][x0] * (1 - tx) + grid[y0][x1] * tx
            bottom = grid[y1][x0] * (1 - tx) + grid[y1][x1] * tx
            out[y][x] = top * (1 - ty) + bottom * ty
    return out


def clamp(v):
    return max(0, min(255, int(round(v))))


def ground(size=256):
    rng = random.Random(7)
    coarse = tileable_value_noise(size, 4, 1)
    fine = tileable_value_noise(size, 16, 2)
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            n = 0.55 * coarse[y][x] + 0.35 * fine[y][x] + 0.10 * rng.random()
            r, g, b = 52 + 40 * n, 96 + 70 * n, 38 + 26 * n
            # Faint grid line on the tile border, one texture repeat = one grid cell.
            if x < 2 or y < 2:
                r, g, b = r * 0.78, g * 0.78, b * 0.78
            row.append((clamp(r), clamp(g), clamp(b)))
        px.append(row)
    return px


def crate(size=256):
    rng = random.Random(11)
    grain = tileable_value_noise(size, 8, 3)
    frame = size // 10
    planks = 4
    plank_h = (size - 2 * frame) / planks
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            # Wood grain runs horizontally: stretch the noise along x.
            g = grain[y][(x // 4) % size]
            stripe = 0.5 + 0.5 * math.sin((y + 6 * g) * 0.55)
            base = 0.75 + 0.15 * stripe + 0.10 * rng.random()
            r, gg, b = 150 * base, 104 * base, 58 * base
            in_frame = x < frame or x >= size - frame or y < frame or y >= size - frame
            inner_x, inner_y = x - frame, y - frame
            brace = abs(inner_x - inner_y) < frame * 0.55 and not in_frame
            if in_frame or brace:
                r, gg, b = r * 0.78, gg * 0.74, b * 0.70
            elif inner_y >= 0 and (inner_y % plank_h) < 2:
                r, gg, b = r * 0.45, gg * 0.42, b * 0.40  # gap between planks
            # Dark outline around the frame and brace.
            edge = (abs(x - frame) < 2 or abs(x - (size - frame)) < 2 or abs(y - frame) < 2 or abs(y - (size - frame)) < 2
                    or x < 2 or y < 2 or x >= size - 2 or y >= size - 2)
            if edge:
                r, gg, b = r * 0.5, gg * 0.48, b * 0.45
            # Nail heads in the frame corners.
            for cx in (frame // 2, size - frame // 2):
                for cy in (frame // 2, size - frame // 2):
                    if (x - cx) ** 2 + (y - cy) ** 2 < 25:
                        r, gg, b = 70, 70, 75
            row.append((clamp(r), clamp(gg), clamp(b)))
        px.append(row)
    return px


if __name__ == "__main__":
    textures = os.path.join(ROOT, "textures")
    os.makedirs(textures, exist_ok=True)
    write_png(os.path.join(textures, "ground.png"), ground())
    write_png(os.path.join(textures, "crate.png"), crate())
    print("wrote textures/ground.png and textures/crate.png")
