#!/usr/bin/env python3
"""Generate the sky texture for the Tomulo engine (CC0).

textures/sky.png  1024x512 equirectangular sky: u = azimuth (0 = +X, towards +Z), v from the zenith
                  (top) to straight down (bottom). A blue gradient to a pale horizon (the horizon
                  color is also the fog color in shaders/shader.frag), a sun where the world's light
                  comes from (shaders/shader.frag lightDirection) and soft clouds.
Pure Python, no dependencies. Run: python3 tools/generate_sky_texture.py
"""
import math
import os

from generate_scene_textures import ROOT, clamp, write_png

WIDTH, HEIGHT = 1024, 512
# Keep in sync with shaders/shader.frag.
LIGHT = (0.4, 1.0, 0.6)
HORIZON = (0.74, 0.85, 0.96)
ZENITH = (0.17, 0.40, 0.79)


def normalize(v):
    length = math.sqrt(sum(c * c for c in v))
    return tuple(c / length for c in v)


def lerp(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def smoothstep(lo, hi, x):
    t = max(0.0, min(1.0, (x - lo) / (hi - lo)))
    return t * t * (3 - 2 * t)


def lattice(ix, iy):
    h = (ix * 374761393 + iy * 668265263) & 0xFFFFFFFF
    h = ((h ^ (h >> 13)) * 1274126177) & 0xFFFFFFFF
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0


def noise(x, y):
    ix, iy = math.floor(x), math.floor(y)
    fx, fy = x - ix, y - iy
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    top = lattice(ix, iy) * (1 - fx) + lattice(ix + 1, iy) * fx
    bottom = lattice(ix, iy + 1) * (1 - fx) + lattice(ix + 1, iy + 1) * fx
    return top * (1 - fy) + bottom * fy


def fbm(x, y):
    total, amplitude, norm = 0.0, 0.5, 0.0
    for octave in range(4):
        total += amplitude * noise(x, y)
        norm += amplitude
        x, y, amplitude = x * 2.03 + 17.0, y * 2.03 - 9.0, amplitude * 0.5
    return total / norm


def sky(width=WIDTH, height=HEIGHT):
    sun = normalize(LIGHT)
    px = []
    for j in range(height):
        v = (j + 0.5) / height
        phi = math.pi / 2 - math.pi * v
        sin_phi, cos_phi = math.sin(phi), math.cos(phi)
        row = []
        for i in range(width):
            theta = 2 * math.pi * (i + 0.5) / width
            d = (cos_phi * math.cos(theta), sin_phi, cos_phi * math.sin(theta))
            if sin_phi >= 0:
                color = lerp(HORIZON, ZENITH, math.pow(sin_phi, 0.55))
            else:
                # Below the horizon only haze shows (the ground covers it): a little darker.
                color = lerp(HORIZON, (0.56, 0.65, 0.74), min(1.0, -sin_phi * 3.0))
            # Sun: a bright disc, a tight halo and a wide warm glow.
            cos_a = max(-1.0, min(1.0, sum(a * b for a, b in zip(d, sun))))
            angle = math.degrees(math.acos(cos_a))
            glow = math.exp(-angle / 9.0) * 0.30 + math.exp(-angle / 2.2) * 0.35
            color = tuple(min(1.0, c + g) for c, g in zip(color, (glow * 1.0, glow * 0.92, glow * 0.7)))
            if angle < 2.6:
                color = lerp((1.0, 0.97, 0.85), (1.0, 1.0, 0.95), 1 - angle / 2.6) if angle < 2.2 else lerp(color, (1.0, 0.97, 0.85), (2.6 - angle) / 0.4)
            # Clouds on a flat layer above: the plane projection keeps them from pinching at the zenith.
            if sin_phi > 0.02:
                k = 1.0 / (sin_phi + 0.12)
                cx, cy = d[0] * k * 1.6, d[2] * k * 1.6
                density = fbm(cx + 3.1, cy - 1.7)
                cover = smoothstep(0.50, 0.74, density) * smoothstep(0.02, 0.22, sin_phi)
                if cover > 0:
                    shade = fbm(cx * 1.7 + 40.0, cy * 1.7 + 11.0)
                    cloud = lerp((1.0, 1.0, 1.0), (0.80, 0.84, 0.90), min(1.0, max(0.0, (shade - 0.35) * 1.4)) * cover)
                    # Clouds near the sun glow.
                    color = lerp(color, cloud, cover * 0.92)
            row.append((clamp(color[0] * 255), clamp(color[1] * 255), clamp(color[2] * 255)))
        px.append(row)
    return px


if __name__ == "__main__":
    textures = os.path.join(ROOT, "textures")
    os.makedirs(textures, exist_ok=True)
    write_png(os.path.join(textures, "sky.png"), sky())
    print("wrote textures/sky.png")
