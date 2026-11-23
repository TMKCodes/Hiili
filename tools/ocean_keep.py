"""Write src/Terrain/oceankeep.inc: the 256 m squares of the world the oceans keep as land.

The oceans (Terrain, makeColumn) came after people had built all over the world of the default seed. So that nothing
built there ends up under the sea, the generator keeps land round every square that holds something a world save
knows of: an object put down, where a player last stood, a land parcel, and every region of the terrain file with
edits (those chunks are saved whole, so the ground under them must not move). Only the default seed's world uses
the list.

Run it on the live server's data before building the release that brings the oceans, so the list has everything:

    python tools/ocean_keep.py <save folder> [<save folder> ...]

A save folder holds world.txt, world.txt.parcels and world.terrain.regions/ (any of them may be missing).
"""
import datetime
import math
import os
import sys

CELL = 256.0
HALF = 524288.0
REGION = 512.0


def gather(folder, cells):
    def add(x, z):
        if abs(x) < HALF and abs(z) < HALF:
            cells.add((math.floor(x / CELL), math.floor(z / CELL)))

    world = os.path.join(folder, "world.txt")
    if os.path.exists(world):
        with open(world, encoding="utf-8", errors="replace") as f:
            for line in f:
                if line.startswith("object "):
                    p = line.split()
                    add(float(p[3]), float(p[5]))
                elif line.startswith("player "):
                    p = line.split()
                    add(float(p[1]), float(p[3]))
    parcels = os.path.join(folder, "world.txt.parcels")
    if os.path.exists(parcels):
        with open(parcels, encoding="utf-8", errors="replace") as f:
            for line in f:
                if line.startswith("parcel "):
                    p = line.split()
                    r, x, z = float(p[3]), float(p[5]), float(p[6])
                    for dz in (-1, 0, 1):
                        for dx in (-1, 0, 1):
                            add(x + dx * r, z + dz * r)
    regions = os.path.join(folder, "world.terrain.regions")
    if os.path.isdir(regions):
        for name in os.listdir(regions):
            if not name.endswith(".region"):
                continue
            rx, rz = (int(v) for v in name[:-len(".region")].split("_"))
            x0, z0 = rx * REGION - HALF, rz * REGION - HALF
            for dz in (0, 1):
                for dx in (0, 1):
                    add(x0 + dx * CELL + 1.0, z0 + dz * CELL + 1.0)


def main():
    folders = sys.argv[1:]
    if not folders:
        print(__doc__)
        return 1
    cells = set()
    for folder in folders:
        before = len(cells)
        gather(folder, cells)
        print(f"{folder}: {len(cells) - before} new squares")
    ordered = sorted(cells, key=lambda c: (c[1], c[0]))
    here = os.path.dirname(os.path.abspath(__file__))
    out = os.path.join(here, "..", "src", "Terrain", "oceankeep.inc")
    with open(out, "w", newline="\r\n") as f:
        f.write(f"// Written by tools/ocean_keep.py on {datetime.date.today().isoformat()} (don't edit by hand): the 256 m squares of the\n")
        f.write("// default seed's world that hold something a save knows of, kept as land by the oceans (makeColumn).\n")
        f.write("// Each is {x, z}: the square from x * 256 m to (x + 1) * 256 m, and the same along z.\n")
        f.write(f"constexpr int OceanKeepCount = {len(ordered)};\n")
        f.write("const int16_t OceanKeepCells[OceanKeepCount][2] = {\n")
        for i in range(0, len(ordered), 12):
            f.write("    " + ", ".join(f"{{{x}, {z}}}" for x, z in ordered[i:i + 12]) + ",\n")
        f.write("};\n")
    print(f"{len(ordered)} squares -> {os.path.normpath(out)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
