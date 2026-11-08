#!/usr/bin/env python3
"""Generate Hiili's icons (CC0): a glossy faceted lump of coal, embers glowing in its cracks and under it.

packaging/windows/hiili.ico                 the Windows client's icon, 16 to 256 px (built in through hiili.rc.in);
                                            transparent round the coal, cropped tight, no sparks
packaging/windows/hiili-icon-preview.png    the .ico's sizes on a light and a dark background, to check them
packaging/linux/hiili.png                   256 x 256, the same, for the Linux desktop entry and the AppImage
packaging/discord/hiili-discord-icon.png    512 x 512 on a full square of night blue with sparks rising: Discord crops
                                            it to a circle, and everything that matters is inside it
packaging/discord/hiili-discord-preview.png the Discord icon cropped round at 512, 128, 48 and 32 px
Pure Python, no dependencies; takes a minute or two. Run: python3 tools/generate_icon.py
"""
import math
import os
import random
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from generate_terrain_textures import write_png_rgba  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# The drawing is laid out on a 512 x 512 canvas; each icon looks at a square of it (its middle and width).
CX, CY = 256.0, 270.0  # the lump's middle, a little low so the sparks have room above it
DISCORD_VIEW = (256.0, 256.0, 512.0)
ICON_VIEW = (248.0, 270.0, 330.0)  # just the lump and the glow under it
ICO_SIZES = [16, 24, 32, 48, 64, 128, 256]


def norm(v):
    length = math.sqrt(sum(c * c for c in v))
    return tuple(c / length for c in v)


LIGHT = norm((-0.55, -0.75, 0.65))  # key light from the upper left, toward the viewer
HALF = norm((LIGHT[0], LIGHT[1], LIGHT[2] + 1.0))  # for the glossy highlight
EMBER_DIR = norm((0.15, 1.0, 0.25))  # the embers under the lump light its lower faces


def clamp(v):
    return max(0, min(255, int(round(v))))


def mix(a, b, t):
    t = max(0.0, min(1.0, t))
    return tuple(x + (y - x) * t for x, y in zip(a, b))


def make_planes():
    """The lump is a convex polyhedron: its top surface is the lowest of these planes, each touching an ellipsoid.
    Every plane is one facet, so the facets and their edges come out by themselves."""
    rng = random.Random(11)
    planes = []
    count = 21
    for i in range(count):
        # Directions spread over the upper hemisphere (golden angle), jittered so the rock is not regular.
        h = (i + 0.5) / count
        nz = 0.08 + 0.92 * (1 - h) ** 1.15
        r = math.sqrt(max(0.0, 1 - nz * nz))
        a = i * 2.39996 + rng.uniform(-0.6, 0.6)
        n = norm((r * math.cos(a), r * math.sin(a), nz + rng.uniform(-0.12, 0.12)))
        # Ellipsoid radii: wider than tall, flat toward the viewer; a little jitter in each plane's distance.
        rx, ry, rz = 152.0, 138.0, 115.0
        d = math.sqrt((rx * n[0]) ** 2 + (ry * n[1]) ** 2 + (rz * n[2]) ** 2) * rng.uniform(0.9, 1.04)
        planes.append((n, d))
    return planes


PLANES = make_planes()

# Cracks with embers in them, as polylines (they read as glowing seams across the facets).
CRACKS = [
    [(226, 196), (262, 246), (250, 300), (276, 352), (268, 398)],
    [(262, 246), (318, 262), (352, 246), (390, 262)],
    [(250, 300), (196, 324), (168, 312)],
]
# Sparks rising up and to the right of the lump: (x, y, radius, brightness).
SPARKS = [(352, 92, 5.0, 1.0), (392, 132, 3.6, 0.9), (318, 62, 2.8, 0.75), (410, 84, 2.4, 0.6), (296, 104, 2.2, 0.55),
          (372, 50, 2.0, 0.5)]


def segment_distance(p, a, b):
    ax, ay = b[0] - a[0], b[1] - a[1]
    t = ((p[0] - a[0]) * ax + (p[1] - a[1]) * ay) / (ax * ax + ay * ay)
    t = min(1.0, max(0.0, t))
    return math.hypot(p[0] - (a[0] + ax * t), p[1] - (a[1] + ay * t))


def surface(x, y):
    """(height, index of the facet, gap to the next facet's height) at a point, or None off the lump."""
    dx, dy = x - CX, y - CY
    best, second, index = 1e9, 1e9, -1
    for i, (n, d) in enumerate(PLANES):
        z = (d - n[0] * dx - n[1] * dy) / n[2]
        if z < best:
            best, second, index = z, best, i
        elif z < second:
            second = z
    if best <= 0:
        return None
    return best, index, second - best


def over(dst, rgb, alpha):
    """Lay rgb at alpha over dst (r, g, b, a; straight alpha)."""
    if alpha <= 0:
        return dst
    a = alpha + dst[3] * (1 - alpha)
    return tuple((rgb[k] * alpha + dst[k] * dst[3] * (1 - alpha)) / a for k in range(3)) + (a,)


def night_sky(x, y):
    # Night blue, lighter and warmer in the middle behind the lump, dark at the corners.
    r = math.hypot(x - 256, y - 256) / 362
    colour = mix((34, 44, 70), (8, 10, 18), r ** 1.1)
    # The embers' glow: a warm pool under and behind the lump.
    glow = max(0.0, 1.0 - math.hypot((x - CX) / 1.15, (y - (CY + 120)) * 1.6) / 230)
    colour = mix(colour, (232, 98, 26), glow ** 2 * 0.85)
    halo = max(0.0, 1.0 - math.hypot(x - CX, y - CY) / 250)
    colour = mix(colour, (120, 52, 30), halo ** 2 * 0.45)
    return colour


def lump(x, y, upp):
    """The coal at a point: ((r, g, b), coverage), or None off it. upp: canvas units per pixel of the icon being made,
    so the cracks stay at least about a pixel wide when the icon is small."""
    hit = surface(x, y)
    if hit is None:
        return None
    z, i, gap = hit
    n = PLANES[i][0]

    # Coal: near black, a cool sheen on the faces the light falls on, a gloss, and ember light on the faces below.
    diffuse = max(0.0, sum(a * b for a, b in zip(n, LIGHT)))
    rock = mix((7, 8, 11), (52, 58, 74), 0.1 + 0.9 * diffuse ** 1.5)
    spec = max(0.0, sum(a * b for a, b in zip(n, HALF))) ** 12
    rock = mix(rock, (150, 162, 190), spec * 0.75)
    under = max(0.0, sum(a * b for a, b in zip(n, EMBER_DIR)))
    rock = mix(rock, (200, 70, 20), under ** 3 * 0.85)
    # A faint bright line where two facets meet, so the facets read.
    if gap < 1.6:
        rock = mix(rock, (140, 150, 175), (1 - gap / 1.6) * (0.2 + 0.55 * diffuse))
    # A rim of ember light along the lump's lower edge.
    rim = max(6.0, 1.5 * upp)
    if z < rim and y > CY:
        rock = mix(rock, (255, 120, 40), (1 - z / rim) * 0.7 * min(1.0, (y - CY) / 80))

    crack = min(segment_distance((x, y), p, q) for line in CRACKS for p, q in zip(line, line[1:]))
    glow_w, mid_w, core_w = max(18.0, 2.2 * upp), max(7.0, 1.4 * upp), max(3.0, 0.8 * upp)
    if crack < glow_w:
        rock = mix(rock, (255, 96, 20), ((1 - crack / glow_w) ** 2) * 0.85)
    if crack < mid_w:
        rock = mix(rock, (255, 150, 50), 1 - crack / mid_w)
    if crack < core_w:
        rock = mix(rock, (255, 236, 170), 1 - crack / core_w)

    # Anti-alias the silhouette over the last height unit.
    return rock, min(1.0, z / 1.2)


def colour_at(x, y, discord, upp, sparks):
    if discord:
        px = night_sky(x, y) + (1.0,)
    else:
        # Transparent round the coal: only the embers' glow, under and behind the lump, fading out inside the view.
        glow = max(0.0, 1.0 - math.hypot((x - CX) / 0.85, (y - (CY + 60)) * 2.0) / 185)
        px = over((0.0, 0.0, 0.0, 0.0), (236, 100, 26), glow ** 2 * 0.75)
    if sparks:
        for sx, sy, sr, bright in SPARKS:
            d = math.hypot(x - sx, y - sy)
            if d < sr * 4:
                px = over(px, (255, 130, 40), (1 - d / (sr * 4)) ** 2 * 0.6 * bright)
            if d < sr:
                px = over(px, (255, 228, 150), bright)
    hit = lump(x, y, upp)
    if hit:
        px = over(px, hit[0], hit[1])
    return px


def render(size, view, discord, sparks, samples):
    vx, vy, extent = view
    upp = extent / size
    px = []
    for y in range(size):
        row = []
        for x in range(size):
            total = [0.0, 0.0, 0.0, 0.0]
            for sy in range(samples):
                for sx in range(samples):
                    wx = vx + (x + (sx + 0.5) / samples - size / 2) * upp
                    wy = vy + (y + (sy + 0.5) / samples - size / 2) * upp
                    r, g, b, a = colour_at(wx, wy, discord, upp, sparks)
                    total[0] += r * a
                    total[1] += g * a
                    total[2] += b * a
                    total[3] += a
            if total[3] > 0:
                k = samples * samples
                row.append((clamp(total[0] / total[3]), clamp(total[1] / total[3]), clamp(total[2] / total[3]),
                            clamp(total[3] / k * 255)))
            else:
                row.append((0, 0, 0, 0))
        px.append(row)
    return px


def png_bytes(px):
    raw = b"".join(b"\x00" + bytes(c for p in row for c in p) for row in px)

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", len(px[0]), len(px), 8, 6, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def dib_bytes(px):
    """An icon image as Windows' own 32-bit bitmap (BGRA, bottom up) with its 1-bit mask, read by every Windows."""
    size = len(px)
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    pixels = b"".join(bytes((p[2], p[1], p[0], p[3])) for row in reversed(px) for p in row)
    stride = ((size + 31) // 32) * 4
    mask = bytearray()
    for row in reversed(px):
        bits = bytearray(stride)
        for x, p in enumerate(row):
            if p[3] == 0:
                bits[x // 8] |= 0x80 >> (x % 8)
        mask += bits
    return header + pixels + bytes(mask)


def write_ico(path, images):
    """images: size -> pixels. 256 is stored as a PNG, smaller ones as bitmaps."""
    sizes = sorted(images)
    blobs = [png_bytes(images[s]) if s >= 256 else dib_bytes(images[s]) for s in sizes]
    out = struct.pack("<HHH", 0, 1, len(sizes))
    offset = 6 + 16 * len(sizes)
    for s, blob in zip(sizes, blobs):
        out += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(blob), offset)
        offset += len(blob)
    with open(path, "wb") as f:
        f.write(out + b"".join(blobs))


def paste(sheet, img, x0, y0, bg, round_crop=False):
    s = len(img)
    for y in range(s):
        for x in range(s):
            c = img[y][x]
            t = c[3] / 255
            if round_crop:
                inside = 0
                for sy in range(4):
                    for sx in range(4):
                        u, v = x + (sx + 0.5) / 4 - s / 2, y + (sy + 0.5) / 4 - s / 2
                        inside += u * u + v * v <= (s / 2) ** 2
                t *= inside / 16
            sheet[y0 + y][x0 + x] = tuple(clamp(bg[k] + (c[k] - bg[k]) * t) for k in range(3)) + (255,)


def discord_preview(images):
    """The Discord icon as Discord shows it: cropped round, at 512, 128, 48 and 32 px, on Discord's dark grey."""
    sizes = [512, 128, 48, 32]
    gap = 24
    bg = (49, 51, 56)
    sheet = [[bg + (255,) for _ in range(sum(sizes) + gap * (len(sizes) + 1))] for _ in range(512 + gap * 2)]
    x0 = gap
    for s in sizes:
        paste(sheet, images[s], x0, gap + (512 - s) // 2, bg, round_crop=True)
        x0 += s + gap
    return sheet


def ico_preview(images):
    """The .ico's sizes in a row on Explorer's white and again on the taskbar's near black."""
    gap = 20
    width = sum(ICO_SIZES) + gap * (len(ICO_SIZES) + 1)
    band = 256 + gap * 2
    sheet = []
    for bg in ((243, 243, 243), (32, 32, 32)):
        rows = [[bg + (255,) for _ in range(width)] for _ in range(band)]
        x0 = gap
        for s in ICO_SIZES:
            paste(rows, images[s], x0, gap + (256 - s) // 2, bg)
            x0 += s + gap
        sheet += rows
    return sheet


def main():
    windows_dir = os.path.join(ROOT, "packaging", "windows")
    linux_dir = os.path.join(ROOT, "packaging", "linux")
    discord_dir = os.path.join(ROOT, "packaging", "discord")
    for d in (windows_dir, linux_dir, discord_dir):
        os.makedirs(d, exist_ok=True)

    icons = {s: render(s, ICON_VIEW, False, False, 4 if s < 128 else 3) for s in ICO_SIZES}
    ico = os.path.join(windows_dir, "hiili.ico")
    write_ico(ico, icons)
    print("wrote", ico)
    write_png_rgba(os.path.join(windows_dir, "hiili-icon-preview.png"), ico_preview(icons))
    print("wrote", os.path.join(windows_dir, "hiili-icon-preview.png"))
    write_png_rgba(os.path.join(linux_dir, "hiili.png"), icons[256])
    print("wrote", os.path.join(linux_dir, "hiili.png"))

    discord = {512: render(512, DISCORD_VIEW, True, True, 3)}
    for s in (128, 48, 32):
        discord[s] = render(s, DISCORD_VIEW, True, s >= 48, 4)
    write_png_rgba(os.path.join(discord_dir, "hiili-discord-icon.png"), discord[512])
    print("wrote", os.path.join(discord_dir, "hiili-discord-icon.png"))
    write_png_rgba(os.path.join(discord_dir, "hiili-discord-preview.png"), discord_preview(discord))
    print("wrote", os.path.join(discord_dir, "hiili-discord-preview.png"))


if __name__ == "__main__":
    main()
