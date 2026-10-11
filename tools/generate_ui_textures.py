#!/usr/bin/env python3
"""Generate the textures of the login screen (CC0): rounded, translucent panels, input fields and buttons.

textures/ui_panel.png        the form's panel: dark glass with a light border
textures/ui_field.png        an input box; ui_field_focus.png the same with the focus (a gold border)
textures/ui_button.png       the main button (green); ui_button_hot.png under the mouse
textures/ui_button2.png      a quieter button (slate); ui_button2_hot.png under the mouse
textures/ui_check.png        a checkbox; ui_check_on.png ticked
textures/ui_loading.png      the loading screen behind the name of the game: opaque, dark blue at the top to black
Pure Python, no dependencies. Run: python3 tools/generate_ui_textures.py
"""
import math
import os

from generate_terrain_textures import write_png_rgba

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def clamp(v):
    return max(0, min(255, int(round(v))))


def mix(a, b, t):
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def rounded(width, height, radius, top, bottom, border, border_width=2, alpha=255, glow=None):
    """A rounded rectangle with a vertical gradient fill and a border, smooth at the edges."""
    px = []
    for y in range(height):
        row = []
        for x in range(width):
            # Distance outside a rounded rectangle inset by the radius (negative inside).
            dx = max(abs(x + 0.5 - width / 2) - (width / 2 - radius), 0.0)
            dy = max(abs(y + 0.5 - height / 2) - (height / 2 - radius), 0.0)
            distance = math.hypot(dx, dy) - radius
            coverage = max(0.0, min(1.0, 0.5 - distance))
            if coverage <= 0.0:
                row.append((0, 0, 0, 0))
                continue
            t = y / max(1, height - 1)
            color = mix(top, bottom, t)
            # Border: within border_width of the edge.
            edge = -distance
            if edge < border_width:
                blend = max(0.0, min(1.0, border_width - edge))
                color = mix(color, border, blend)
            elif glow is not None and edge < border_width + 3:
                color = mix(color, glow, 0.25 * (1.0 - (edge - border_width) / 3.0))
            # A light line just under the top edge.
            if edge >= border_width and edge < border_width + 1.2 and y < height / 2:
                color = mix(color, (255, 255, 255), 0.10)
            row.append((clamp(color[0]), clamp(color[1]), clamp(color[2]), clamp(alpha * coverage)))
        px.append(row)
    return px


def backdrop(width, height, top, bottom):
    """An opaque vertical gradient, filling the whole image."""
    px = []
    for y in range(height):
        color = mix(top, bottom, y / max(1, height - 1))
        px.append([(clamp(color[0]), clamp(color[1]), clamp(color[2]), 255)] * width)
    return px


def checkbox(on):
    px = rounded(32, 32, 6, (14, 20, 32), (8, 12, 20), (110, 140, 190), 2, 235)
    if on:
        # A tick.
        for t in range(0, 60):
            u = t / 59.0
            if u < 0.4:
                x, y = 8 + u / 0.4 * 6, 17 + u / 0.4 * 6
            else:
                x, y = 14 + (u - 0.4) / 0.6 * 11, 23 - (u - 0.4) / 0.6 * 15
            for ox in (-1, 0, 1):
                for oy in (-1, 0, 1):
                    xi, yi = int(x) + ox, int(y) + oy
                    if 0 <= xi < 32 and 0 <= yi < 32:
                        px[yi][xi] = (120, 230, 140, 255)
    return px


if __name__ == "__main__":
    out = os.path.join(ROOT, "textures")
    os.makedirs(out, exist_ok=True)
    files = {
        "ui_panel.png": rounded(128, 128, 14, (26, 34, 56), (14, 18, 32), (120, 150, 205), 2, 222, glow=(90, 130, 220)),
        "ui_field.png": rounded(288, 32, 8, (10, 14, 24), (6, 9, 16), (72, 92, 128), 2, 240),
        "ui_field_focus.png": rounded(288, 32, 8, (16, 22, 36), (9, 13, 22), (255, 200, 70), 2, 245, glow=(255, 200, 70)),
        "ui_button.png": rounded(192, 32, 10, (84, 190, 112), (40, 132, 74), (170, 240, 190), 2, 255),
        "ui_button_hot.png": rounded(192, 32, 10, (116, 220, 142), (58, 164, 96), (225, 255, 235), 2, 255),
        "ui_button2.png": rounded(192, 32, 10, (84, 100, 130), (46, 58, 82), (150, 170, 205), 2, 255),
        "ui_button2_hot.png": rounded(192, 32, 10, (112, 130, 164), (64, 80, 108), (205, 220, 245), 2, 255),
        "ui_check.png": checkbox(False),
        "ui_check_on.png": checkbox(True),
        "ui_loading.png": backdrop(16, 256, (24, 34, 58), (4, 6, 12)),
    }
    for name, px in files.items():
        write_png_rgba(os.path.join(out, name), px)
    print("wrote", ", ".join(files))
