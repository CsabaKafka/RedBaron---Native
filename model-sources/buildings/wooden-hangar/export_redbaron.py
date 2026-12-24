"""Exports hangar.blend for Red Baron Native (RBM, see docs/FORMATS.md).

Usage with the system Python: python export_redbaron.py [target folder]
Result: PTPLANE-5-0.rbm (German) and PTPLANE-5-1.rbm (Allied), doors open.

The game has neither shadows inside the building nor normal maps. Both are therefore baked into the
texture: the grazing light on the battens and, on the inner surfaces, the share of the sky visible
through the doors. Beams share one texture field and get their occlusion per corner.
"""
import os
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "..", "common")]
from dimensions import ATLAS, ATLAS_SIZE  # noqa: E402
from paths import BLENDER, MODELS  # noqa: E402

TEXTURE = 2048       # 32 pixels per meter
RELIEF = 1.0
GRID = 0.5        # m: distance of the light samples on the inner surfaces
INTERIOR = ("floor", "inner_long", "gable_inner", "roof_inner", "door_inner")
RAYS = 96
GROUND_LIGHT = 0.45   # light from the ground outside relative to that of the sky (assumption)


# ---------------------------------------------------------------- inside Blender
def geometry(output):
    import bpy
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    i = np.arange(RAYS) + 0.5
    r, w = np.sqrt(i / RAYS), i * np.pi * (3 - np.sqrt(5))
    hemisphere = np.column_stack([r * np.cos(w), r * np.sin(w), np.sqrt(1 - r * r)])
    bpy.data.objects["Hangar"]["Doors_open"] = 1.0
    bpy.data.objects["Hangar"].update_tag()
    bpy.context.view_layer.update()
    names, pos, nrm, uvs, part = [], [], [], [], []
    for o in sorted((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: o.name):
        me = o.data
        me.calc_loop_triangles()
        mw = np.array(o.matrix_world)
        co = np.array([v.co for v in me.vertices]) @ mw[:3, :3].T + mw[:3, 3]
        uv = np.array([q.uv for q in me.uv_layers.active.data])
        for t in me.loop_triangles:
            pos.append(co[list(t.vertices)])
            nrm.append(mw[:3, :3] @ np.array(t.normal))
            uvs.append(uv[list(t.loops)])
            part.append(len(names))
        names.append(o.name)
    pos, nrm, uvs = np.array(pos), np.array(nrm), np.array(uvs)
    tree = BVHTree.FromPolygons(pos.reshape(-1, 3).tolist(), np.arange(len(pos) * 3).reshape(-1, 3).tolist(),
                                all_triangles=True)

    def light(p, n):
        a = np.cross(n, [1, 0, 0] if abs(n[0]) < 0.8 else [0, 1, 0])
        a /= np.linalg.norm(a)
        start = Vector(p + n * 0.01)
        total = 0.0
        for d in hemisphere @ np.array([a, np.cross(n, a), n]):
            if tree.ray_cast(start, Vector(d))[0] is None:
                total += 1.0 if d[2] > 0 else GROUND_LIGHT
        return total / RAYS

    def field_of(uv):
        u, v = uv.mean(axis=0) * ATLAS_SIZE
        return next((f for f, (u0, v0, b, h, k) in ATLAS.items()
                     if u0 <= u <= u0 + b * k and v0 <= v <= v0 + h * k), "")
    fields = np.array([field_of(q) for q in uvs])
    # inner surfaces: samples in the grid of the texture field, averaged for fields used more than once
    light_maps = {}
    for f in INTERIOR:
        u0, v0, b, h, k = ATLAS[f]
        nx, ny = int(np.ceil(b / GRID)), int(np.ceil(h / GRID))
        x, y = np.meshgrid((np.arange(nx) + 0.5) * b / nx, (np.arange(ny) + 0.5) * h / ny)
        total, count = np.zeros((ny, nx)), np.zeros((ny, nx))
        for t in np.flatnonzero(fields == f):
            q = (uvs[t] * ATLAS_SIZE - [u0, v0]) / k
            m = np.array([q[1] - q[0], q[2] - q[0]]).T
            g = np.linalg.solve(m, np.stack([x.ravel() - q[0, 0], y.ravel() - q[0, 1]]))
            for j in np.flatnonzero((g[0] >= 0) & (g[1] >= 0) & (g.sum(axis=0) <= 1)):
                p = pos[t, 0] + g[0, j] * (pos[t, 1] - pos[t, 0]) + g[1, j] * (pos[t, 2] - pos[t, 0])
                total.flat[j] += light(p, nrm[t])
                count.flat[j] += 1
        # places without a face (door opening): mean of the filled neighbors
        value = np.where(count > 0, total / np.maximum(count, 1), np.nan)
        while np.isnan(value).any():
            p = np.pad(value, 1, constant_values=np.nan)
            n = np.stack([p[1:-1, :-2], p[1:-1, 2:], p[:-2, 1:-1], p[2:, 1:-1]])
            valid = ~np.isnan(n)
            medium = np.where(valid, n, 0).sum(axis=0) / np.maximum(valid.sum(axis=0), 1)
            value = np.where(np.isnan(value) & valid.any(axis=0), medium, value)
        light_maps["light_" + f] = value
    sky = np.ones((len(pos), 3))
    for t in np.flatnonzero(np.isin(fields, ("wood", "iron", "board"))):
        m = pos[t].mean(axis=0)
        for e in range(3):
            sky[t, e] = light(pos[t, e] + (m - pos[t, e]) * 0.05, nrm[t])
    np.savez(output, names=np.array(names), pos=pos, nrm=nrm, uv=uvs, part=np.array(part), sky=sky, **light_maps)


# ------------------------------------------------------------- system Python
def texture(color_file, d):
    from PIL import Image
    folder = os.path.join(HERE, "textures")

    def load(file):
        return np.asarray(Image.open(os.path.join(folder, file)).convert("RGB")
                          .resize((TEXTURE, TEXTURE), Image.BOX), np.float32)
    n = load("hangar_normal.png") / 127.5 - 1
    light = np.clip(1 + RELIEF * (0.8 * n[..., 0] + 0.6 * n[..., 1]), 0.6, 1.3)
    for f in INTERIOR:
        u0, v0, b, h, k = ATLAS[f]
        px = TEXTURE / ATLAS_SIZE
        rim = 4                                    # pixels beyond the field border
        x0, x1 = round(u0 * px) - rim, round((u0 + b * k) * px) + rim
        y0, y1 = TEXTURE - round((v0 + h * k) * px) - rim, TEXTURE - round(v0 * px) + rim
        light_map = Image.fromarray(d["light_" + f][::-1].astype(np.float32)).resize((x1 - x0, y1 - y0), Image.BICUBIC)
        # assumption, judged by eye: the dark keeps a remainder, in between the square root as in the cockpit
        light[y0:y1, x0:x1] *= 0.22 + 0.60 * np.sqrt(np.clip(np.asarray(light_map), 0, 1))
    raw = np.clip(load(color_file) * light[..., None] + 0.5, 0, 255).astype(np.uint8)
    q = Image.fromarray(raw).quantize(256, method=Image.Quantize.MEDIANCUT, kmeans=8, dither=Image.Dither.NONE)
    pal = (q.getpalette() + [0] * 768)[:768]
    q = np.asarray(q)
    error = np.abs(np.array(pal).reshape(-1, 3)[q] - raw.astype(int)).mean()
    print(f"{color_file}: mean palette error {error:.1f} per channel")
    return bytes(pal) + q.astype(np.uint8).tobytes()


def pack(d, image, target):
    turn = np.array([-1, -1, 1])                    # door side toward +y as in the original
    names, part = d["names"], d["part"]
    n = np.repeat(d["nrm"] * turn, 3, axis=0)
    corners = np.column_stack([np.round((d["pos"] * turn).reshape(-1, 3) * 1e5), np.round(n * 32767),
                               np.round(np.clip(d["uv"].reshape(-1, 2), 0, 1) * 65535),
                               np.round(d["sky"].reshape(-1) * 255)]).astype(np.int64)
    unique, idx = np.unique(corners, axis=0, return_inverse=True)
    out = bytearray(b"RBM1") + struct.pack("<11I", len(names), 1, len(names), 0, len(unique), len(part) * 3,
                                           TEXTURE, TEXTURE, 0, 0, 0)
    for name in names:
        out += str(name).encode("ascii").ljust(24, b"\0") + struct.pack("<7f", *[0.0] * 7)
    out += struct.pack("<4B", 128, 128, 128, 1)
    for i in range(len(names)):
        t = np.flatnonzero(part == i)
        assert np.array_equal(t, np.arange(t[0], t[-1] + 1))
        out += struct.pack("<4I", i, 0, int(t[0]) * 3, len(t) * 3)
    out += (unique[:, :3] / 1e5).astype("<f4").tobytes() + unique[:, 3:6].astype("<i2").tobytes()
    out += unique[:, 6:8].astype("<u2").tobytes() + unique[:, 8].astype("u1").tobytes()
    out += idx.ravel().astype("<u4").tobytes() + image
    with open(target, "wb") as f:
        f.write(out)
    print(f"{target}: {len(out) / 1e6:.1f} MB, {len(part)} triangles, {len(unique)} vertices")


if __name__ == "__main__":
    if "--geometry" in sys.argv:
        geometry(sys.argv[-1])
    else:
        target = sys.argv[1] if len(sys.argv) > 1 else MODELS
        with tempfile.TemporaryDirectory() as tmp:
            npz = os.path.join(tmp, "mesh.npz")
            r = subprocess.run([BLENDER, "--background", os.path.join(HERE, "hangar.blend"), "--python-exit-code", "1",
                                "--python", os.path.abspath(__file__), "--", "--geometry", npz],
                               capture_output=True, text=True, encoding="utf-8", errors="replace")
            if r.returncode or not os.path.exists(npz):
                sys.exit(r.stdout[-3000:] + r.stderr[-3000:])
            with np.load(npz) as f:
                d = {k: f[k] for k in f.files}
        for f in INTERIOR:
            k = d["light_" + f]
            print(f"Light {f}: {k.min():.2f} to {k.max():.2f}, mean {k.mean():.2f}")
        with ThreadPoolExecutor() as pool:          # both versions at the same time
            list(pool.map(lambda a: pack(d, texture(a[0], d), os.path.join(target, a[1])),
                          (("hangar_color.png", "PTPLANE-5-0.rbm"), ("hangar_allied_color.png", "PTPLANE-5-1.rbm"))))
