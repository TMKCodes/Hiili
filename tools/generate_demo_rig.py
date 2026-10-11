#!/usr/bin/env python3
"""Generate models/demo_rig.gltf, an original (CC0) smoke-test asset for Tomulo's glTF import
(see docs/adding-3d-models-and-animations.md and src/Client/rig.hpp).

Two unrelated pieces of content live in the one file, each a self-contained example of one of the two
animation paths Tomulo::Rig supports:

  - Post -> Board: a 2-node rigid hierarchy. The "Swing" clip rotates Board (a plank on top of Post)
    back and forth -- Rig moves it by assigning GameObject::transform every frame, no re-skinning.
  - ReedRoot -> ReedTip (two joints) skinning a single vertical strip mesh. The "Wave" clip rotates
    ReedTip back and forth -- Rig re-skins the strip's vertices on the CPU every frame, so it visibly
    bends instead of moving as a rigid piece.

Both clips exist in the same file; a Tomulo::Rig instance plays one clip at a time (see Rig::play), so
the tutorial spawns two Rig instances of this file, one on "Swing" and one on "Wave".

Everything here (geometry, skin and animation) is written by hand with the standalone `struct` module,
not exported from a 3D tool: this is deliberately the simplest possible well-formed glTF for the engine
to read, not an example of a real art workflow. Run: python3 tools/generate_demo_rig.py
"""
import base64
import json
import math
import os
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


class GltfBuilder:
    """Accumulates one binary buffer plus the bufferViews/accessors that slice it."""

    def __init__(self):
        self.blob = bytearray()
        self.buffer_views = []
        self.accessors = []

    def _pad(self):
        while len(self.blob) % 4 != 0:
            self.blob.append(0)

    def _add_view(self, data):
        self._pad()
        offset = len(self.blob)
        self.blob.extend(data)
        index = len(self.buffer_views)
        self.buffer_views.append({"buffer": 0, "byteOffset": offset, "byteLength": len(data)})
        return index

    def add_floats(self, flat, gltf_type, with_bounds=False):
        """flat: a flat list of floats, gltf_type: 'SCALAR'/'VEC2'/'VEC3'/'VEC4'/'MAT4'."""
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[gltf_type]
        count = len(flat) // width
        view = self._add_view(struct.pack("<%df" % len(flat), *flat))
        accessor = {"bufferView": view, "componentType": 5126, "count": count, "type": gltf_type}
        if with_bounds:
            cols = [flat[i::width] for i in range(width)]
            accessor["min"] = [min(c) for c in cols]
            accessor["max"] = [max(c) for c in cols]
        index = len(self.accessors)
        self.accessors.append(accessor)
        return index

    def add_indices(self, indices):
        view = self._add_view(struct.pack("<%dI" % len(indices), *indices))
        index = len(self.accessors)
        self.accessors.append({"bufferView": view, "componentType": 5125, "count": len(indices), "type": "SCALAR"})
        return index

    def add_joints(self, joint_tuples):
        flat = [c for tup in joint_tuples for c in tup]
        view = self._add_view(struct.pack("<%dH" % len(flat), *flat))
        index = len(self.accessors)
        self.accessors.append({"bufferView": view, "componentType": 5123, "count": len(joint_tuples), "type": "VEC4"})
        return index


def box(center, half, uv_scale=1.0):
    """An axis-aligned box: 24 vertices (4 per face, its own normal and 0..uv_scale UV), 12 triangles."""
    cx, cy, cz = center
    hx, hy, hz = half
    faces = [
        # (normal, 4 corners CCW seen from outside)
        ((0, 0, 1), [(-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)]),
        ((0, 0, -1), [(1, -1, -1), (-1, -1, -1), (-1, 1, -1), (1, 1, -1)]),
        ((1, 0, 0), [(1, -1, 1), (1, -1, -1), (1, 1, -1), (1, 1, 1)]),
        ((-1, 0, 0), [(-1, -1, -1), (-1, -1, 1), (-1, 1, 1), (-1, 1, -1)]),
        ((0, 1, 0), [(-1, 1, 1), (1, 1, 1), (1, 1, -1), (-1, 1, -1)]),
        ((0, -1, 0), [(-1, -1, -1), (1, -1, -1), (1, -1, 1), (-1, -1, 1)]),
    ]
    positions, normals, uvs, indices = [], [], [], []
    for normal, corners in faces:
        base = len(positions)
        for corner in corners:
            positions.append((cx + corner[0] * hx, cy + corner[1] * hy, cz + corner[2] * hz))
            normals.append(normal)
        uvs += [(0, 0), (uv_scale, 0), (uv_scale, uv_scale), (0, uv_scale)]
        indices += [base, base + 1, base + 2, base, base + 2, base + 3]
    return positions, normals, uvs, indices


def reed_strip(x, height, half_width, segments):
    """A thin vertical ribbon from y=0 to y=height, two vertices per cross-section (left/right), skinned
    between joint 0 (root, weight 1 at y=0) and joint 1 (tip, weight 1 at y=height)."""
    positions, normals, uvs, joints, weights, indices = [], [], [], [], [], []
    for i in range(segments + 1):
        y = height * i / segments
        t = i / segments
        for side in (-1, 1):
            positions.append((x + side * half_width, y, 0.0))
            normals.append((0.0, 0.0, 1.0))
            uvs.append((0.5 + 0.5 * side, t))
            joints.append((0, 1, 0, 0))
            weights.append((1.0 - t, t, 0.0, 0.0))
    for i in range(segments):
        base = i * 2
        indices += [base, base + 1, base + 2, base + 1, base + 3, base + 2]
    return positions, normals, uvs, joints, weights, indices


def flatten(vectors):
    return [c for v in vectors for c in v]


def quat_z(degrees):
    half = math.radians(degrees) * 0.5
    return (0.0, 0.0, math.sin(half), math.cos(half))


def identity_mat4_translate(x, y, z):
    # Column-major, as glTF matrices are stored.
    return [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1]


def main():
    g = GltfBuilder()

    # --- Post + Board: a rigid 2-node hierarchy ("Swing" rotates Board). ---
    post_pos, post_norm, post_uv, post_idx = box((0.0, 0.5, 0.0), (0.025, 0.5, 0.025))
    board_pos, board_norm, board_uv, board_idx = box((0.0, 0.0, 0.0), (0.3, 0.025, 0.08))
    post_position_accessor = g.add_floats(flatten(post_pos), "VEC3", with_bounds=True)
    post_normal_accessor = g.add_floats(flatten(post_norm), "VEC3")
    post_uv_accessor = g.add_floats(flatten(post_uv), "VEC2")
    post_index_accessor = g.add_indices(post_idx)
    board_position_accessor = g.add_floats(flatten(board_pos), "VEC3", with_bounds=True)
    board_normal_accessor = g.add_floats(flatten(board_norm), "VEC3")
    board_uv_accessor = g.add_floats(flatten(board_uv), "VEC2")
    board_index_accessor = g.add_indices(board_idx)

    swing_times = [0.0, 0.5, 1.0, 1.5, 2.0]
    swing_values = flatten(quat_z(a) for a in (0.0, 25.0, 0.0, -25.0, 0.0))
    swing_time_accessor = g.add_floats(swing_times, "SCALAR", with_bounds=True)
    swing_value_accessor = g.add_floats(swing_values, "VEC4")

    # --- ReedRoot -> ReedTip: a 2-joint skin on one strip mesh ("Wave" rotates ReedTip). ---
    reed_x = 1.5
    reed_height = 1.0
    reed_pos, reed_norm, reed_uv, reed_joints, reed_weights, reed_idx = reed_strip(reed_x, reed_height, 0.03, 5)
    reed_position_accessor = g.add_floats(flatten(reed_pos), "VEC3", with_bounds=True)
    reed_normal_accessor = g.add_floats(flatten(reed_norm), "VEC3")
    reed_uv_accessor = g.add_floats(flatten(reed_uv), "VEC2")
    reed_joints_accessor = g.add_joints(reed_joints)
    reed_weights_accessor = g.add_floats(flatten(reed_weights), "VEC4")
    reed_index_accessor = g.add_indices(reed_idx)

    inverse_bind = identity_mat4_translate(-reed_x, 0.0, 0.0) + identity_mat4_translate(-reed_x, -reed_height * 0.5, 0.0)
    inverse_bind_accessor = g.add_floats(inverse_bind, "MAT4")

    wave_times = [0.0, 0.4, 0.8, 1.2, 1.6]
    wave_values = flatten(quat_z(a) for a in (0.0, 20.0, 0.0, -20.0, 0.0))
    wave_time_accessor = g.add_floats(wave_times, "SCALAR", with_bounds=True)
    wave_value_accessor = g.add_floats(wave_values, "VEC4")

    gltf = {
        "asset": {"version": "2.0", "generator": "tools/generate_demo_rig.py (Tomulo, CC0)"},
        "scene": 0,
        "scenes": [{"nodes": [0, 2, 4]}],
        "nodes": [
            {"name": "Post", "mesh": 0, "children": [1]},
            {"name": "Board", "mesh": 1, "translation": [0.0, 1.0, 0.0]},
            {"name": "ReedRoot", "translation": [reed_x, 0.0, 0.0], "children": [3]},
            {"name": "ReedTip", "translation": [0.0, reed_height * 0.5, 0.0]},
            {"name": "ReedMesh", "mesh": 2, "skin": 0},
        ],
        "meshes": [
            {"name": "Post", "primitives": [{"attributes": {"POSITION": post_position_accessor, "NORMAL": post_normal_accessor, "TEXCOORD_0": post_uv_accessor}, "indices": post_index_accessor, "mode": 4}]},
            {"name": "Board", "primitives": [{"attributes": {"POSITION": board_position_accessor, "NORMAL": board_normal_accessor, "TEXCOORD_0": board_uv_accessor}, "indices": board_index_accessor, "mode": 4}]},
            {"name": "ReedStrip", "primitives": [{"attributes": {"POSITION": reed_position_accessor, "NORMAL": reed_normal_accessor, "TEXCOORD_0": reed_uv_accessor, "JOINTS_0": reed_joints_accessor, "WEIGHTS_0": reed_weights_accessor}, "indices": reed_index_accessor, "mode": 4}]},
        ],
        "skins": [{"joints": [2, 3], "inverseBindMatrices": inverse_bind_accessor}],
        "animations": [
            {"name": "Swing", "channels": [{"sampler": 0, "target": {"node": 1, "path": "rotation"}}],
             "samplers": [{"input": swing_time_accessor, "output": swing_value_accessor, "interpolation": "LINEAR"}]},
            {"name": "Wave", "channels": [{"sampler": 0, "target": {"node": 3, "path": "rotation"}}],
             "samplers": [{"input": wave_time_accessor, "output": wave_value_accessor, "interpolation": "LINEAR"}]},
        ],
        "buffers": [{"byteLength": len(g.blob), "uri": "data:application/octet-stream;base64," + base64.b64encode(bytes(g.blob)).decode("ascii")}],
        "bufferViews": g.buffer_views,
        "accessors": g.accessors,
    }

    models = os.path.join(ROOT, "models")
    os.makedirs(models, exist_ok=True)
    with open(os.path.join(models, "demo_rig.gltf"), "w", newline="\n") as f:
        json.dump(gltf, f, indent=1)
    print("wrote models/demo_rig.gltf")


if __name__ == "__main__":
    main()
