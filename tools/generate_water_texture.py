#!/usr/bin/env python3
"""Generate the water material texture (CC0): the cube of water in the bag counter and the splashes.

textures/mat_water.png   a 64 x 64 blue tile with lighter ripples
Pure Python, no dependencies. Run: python3 tools/generate_water_texture.py
"""
import math
import os

from generate_terrain_textures import write_png_rgba

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def clamp(v):
    return max(0, min(255, int(round(v))))


def tile(size=64):
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            u = x / size * 2.0 * math.pi
            v = y / size * 2.0 * math.pi
            ripple = 0.5 + 0.25 * math.sin(2 * u + 3 * v) + 0.15 * math.sin(3 * u - 2 * v) + 0.1 * math.sin(5 * u + v)
            shade = 0.55 + 0.45 * ripple
            row.append((clamp(30 + 70 * shade), clamp(95 + 90 * shade), clamp(150 + 85 * shade), 255))
        px.append(row)
    return px


if __name__ == "__main__":
    out = os.path.join(ROOT, "textures")
    os.makedirs(out, exist_ok=True)
    write_png_rgba(os.path.join(out, "mat_water.png"), tile())
    print("wrote mat_water.png")
