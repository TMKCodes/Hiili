#!/usr/bin/env python3
"""Generate the game's icon (CC0): a faceted lump of coal with embers in its cracks, on a dark rounded square.

packaging/linux/hiili.png    256 x 256, for the Linux desktop entry and the AppImage (package-linux-client.sh)
Pure Python, no dependencies. Run: python3 tools/generate_icon.py
"""
import math
import os

from generate_terrain_textures import write_png_rgba

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SIZE = 256
SAMPLES = 4  # per axis, for smooth edges

# The lump's outline (clockwise from the top) and the point its facets meet at, up and to the left of the middle.
OUTLINE = [(112, 50), (166, 60), (208, 104), (204, 160), (170, 204), (104, 214), (58, 182), (46, 126), (70, 76)]
APEX = (114, 118)
LIGHT = (-0.55, -0.75)  # from the upper left
CRACKS = [[(114, 118), (132, 150), (126, 182), (140, 204)], [(132, 150), (170, 160), (198, 150)]]


def clamp(v):
    return max(0, min(255, int(round(v))))


def mix(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def inside_rounded(x, y, radius=48, margin=8):
    lo, hi = margin + radius, SIZE - margin - radius
    cx, cy = min(max(x, lo), hi), min(max(y, lo), hi)
    return (x - cx) ** 2 + (y - cy) ** 2 <= radius * radius and margin <= x <= SIZE - margin and margin <= y <= SIZE - margin


def in_triangle(p, a, b, c):
    def side(p1, p2, p3):
        return (p1[0] - p3[0]) * (p2[1] - p3[1]) - (p2[0] - p3[0]) * (p1[1] - p3[1])

    d1, d2, d3 = side(p, a, b), side(p, b, c), side(p, c, a)
    neg = d1 < 0 or d2 < 0 or d3 < 0
    pos = d1 > 0 or d2 > 0 or d3 > 0
    return not (neg and pos)


def segment_distance(p, a, b):
    ax, ay = b[0] - a[0], b[1] - a[1]
    t = ((p[0] - a[0]) * ax + (p[1] - a[1]) * ay) / (ax * ax + ay * ay)
    t = min(1.0, max(0.0, t))
    dx, dy = p[0] - (a[0] + ax * t), p[1] - (a[1] + ay * t)
    return math.hypot(dx, dy)


def facet_shades():
    """How light each facet is: the outward direction of its outer edge against the light."""
    shades = []
    for i in range(len(OUTLINE)):
        a, b = OUTLINE[i], OUTLINE[(i + 1) % len(OUTLINE)]
        mx, my = (a[0] + b[0]) / 2 - APEX[0], (a[1] + b[1]) / 2 - APEX[1]
        length = math.hypot(mx, my)
        facing = (mx * LIGHT[0] + my * LIGHT[1]) / length
        shades.append(0.35 + 0.65 * max(0.0, facing) + 0.08 * (i % 2))
    return shades


def colour_at(x, y, shades):
    """One sample: (r, g, b, a)."""
    if not inside_rounded(x, y):
        return (0, 0, 0, 0)
    t = y / SIZE
    colour = mix((30, 40, 58), (10, 13, 20), t)
    # The embers' glow behind and under the lump.
    glow = max(0.0, 1.0 - math.hypot(x - 128, (y - 170) * 1.4) / 120)
    colour = mix(colour, (220, 96, 28), glow * glow * 0.55)

    for i in range(len(OUTLINE)):
        a, b = OUTLINE[i], OUTLINE[(i + 1) % len(OUTLINE)]
        if in_triangle((x, y), APEX, a, b):
            shade = shades[i]
            colour = mix((8, 9, 12), (66, 70, 82), min(1.0, shade))
            # A sheen along the facet's edges toward the apex.
            edge = min(segment_distance((x, y), APEX, a), segment_distance((x, y), APEX, b))
            if edge < 2.2:
                colour = mix(colour, (150, 158, 176), (1 - edge / 2.2) * 0.6 * shade)
            # Embers in the cracks, brightest at their middle.
            crack = min(segment_distance((x, y), p, q) for line in CRACKS for p, q in zip(line, line[1:]))
            if crack < 7:
                heat = (1 - crack / 7) ** 2
                colour = mix(colour, (255, 120, 30), heat * 0.85)
                if crack < 1.6:
                    colour = mix(colour, (255, 214, 120), 1 - crack / 1.6)
            break
    return colour + (255,)


def main():
    shades = facet_shades()
    px = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            total = [0.0, 0.0, 0.0, 0.0]
            for sy in range(SAMPLES):
                for sx in range(SAMPLES):
                    r, g, b, a = colour_at(x + (sx + 0.5) / SAMPLES, y + (sy + 0.5) / SAMPLES, shades)
                    total[0] += r * a
                    total[1] += g * a
                    total[2] += b * a
                    total[3] += a
            alpha = total[3] / (SAMPLES * SAMPLES)
            if total[3] > 0:
                row.append((clamp(total[0] / total[3]), clamp(total[1] / total[3]), clamp(total[2] / total[3]), clamp(alpha)))
            else:
                row.append((0, 0, 0, 0))
        px.append(row)
    out = os.path.join(ROOT, "packaging", "linux", "hiili.png")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    write_png_rgba(out, px)
    print("wrote", out)


if __name__ == "__main__":
    main()
