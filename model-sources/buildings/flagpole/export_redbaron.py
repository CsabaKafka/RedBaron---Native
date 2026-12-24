"""Exports flag.blend for Red Baron Native (RBM, see docs/FORMATS.md).

Usage with the system Python: python export_redbaron.py [target folder]
Result: PTPLANE-8-0.rbm (German) and PTPLANE-8-1.rbm (British).

The game has neither shadows nor normal maps. The relief of turf and paint is baked into the texture as grazing light,
the shade of the collar and of the mound as the share of open sky of every corner (rays over the hemisphere, compared
with the same surface standing free). The cloth keeps the soft normals of its folds, the rest is flat.
"""
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "..", "common")]
from paths import BLENDER, MODELS  # noqa: E402

TEXTURE = 1024       # 128 pixels per meter: the atlas is 8 m wide
RELIEF = 0.8
RAYS = 96
NEAR = 0.03          # hits closer than this are ignored: front and back of the cloth lie 4 mm apart
GROUND_LIGHT = 0.45  # light from the ground outside relative to that of the sky (assumption, as for the wooden hangar)


# ---------------------------------------------------------------- inside Blender
def geometry(side, output):
    import bpy
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    i = np.arange(RAYS) + 0.5
    r, w = np.sqrt(i / RAYS), i * np.pi * (3 - np.sqrt(5))
    hemisphere = np.column_stack([r * np.cos(w), r * np.sin(w), np.sqrt(1 - r * r)])
    root = bpy.data.objects[f"Side_{side}"]
    origin = np.array(root.matrix_world.translation)
    names, pos, fnrm, nrm, uvs, part = [], [], [], [], [], []
    for o in sorted((o for o in bpy.data.objects if o.type == "MESH" and o.parent == root), key=lambda o: o.name):
        me = o.data
        me.calc_loop_triangles()
        mw = np.array(o.matrix_world)
        co = np.array([v.co for v in me.vertices]) @ mw[:3, :3].T + mw[:3, 3] - origin
        uv = np.array([q.uv for q in me.uv_layers.active.data])
        corner = np.array([c.vector for c in me.corner_normals]) @ mw[:3, :3].T   # smooth on the cloth only
        for t in me.loop_triangles:
            pos.append(co[list(t.vertices)])
            fnrm.append(mw[:3, :3] @ np.array(t.normal))
            nrm.append(corner[list(t.loops)])
            uvs.append(uv[list(t.loops)])
            part.append(len(names))
        names.append(o.name[:-2])
    pos, fnrm, nrm, uvs = np.array(pos), np.array(fnrm), np.array(nrm), np.array(uvs)
    tree = BVHTree.FromPolygons(pos.reshape(-1, 3).tolist(), np.arange(len(pos) * 3).reshape(-1, 3).tolist(),
                                all_triangles=True)

    def light(p, n):
        a = np.cross(n, [1, 0, 0] if abs(n[0]) < 0.8 else [0, 1, 0])
        a /= np.linalg.norm(a)
        start = Vector(p + n * 0.01)
        total = free = 0.0
        for d in hemisphere @ np.array([a, np.cross(n, a), n]):
            weight = 1.0 if d[2] > 0 else GROUND_LIGHT
            free += weight
            ray = Vector(d)
            hit = tree.ray_cast(start, ray)
            if hit[0] is not None and hit[3] < NEAR:  # the other side of the cloth, rope ends in the pole
                hit = tree.ray_cast(start + ray * NEAR, ray)
            if hit[0] is None:
                total += weight
        return total / free

    sky = np.ones((len(pos), 3))
    for t in range(len(pos)):
        m = pos[t].mean(axis=0)
        for e in range(3):
            sky[t, e] = light(pos[t, e] + (m - pos[t, e]) * 0.05, fnrm[t])
    np.savez(output, names=np.array(names), pos=pos, nrm=nrm, uv=uvs, part=np.array(part), sky=sky)


# ------------------------------------------------------------- system Python
def texture():
    from PIL import Image
    folder = os.path.join(HERE, "textures")

    def load(file):
        return np.asarray(Image.open(os.path.join(folder, file)).convert("RGB")
                          .resize((TEXTURE, TEXTURE), Image.BOX), np.float32)
    n = load("flag_normal.png") / 127.5 - 1
    light = np.clip(1 + RELIEF * (0.8 * n[..., 0] + 0.6 * n[..., 1]), 0.7, 1.25)
    raw = np.clip(load("flag_color.png") * light[..., None] + 0.5, 0, 255).astype(np.uint8)
    q = Image.fromarray(raw).quantize(256, method=Image.Quantize.MEDIANCUT, kmeans=8, dither=Image.Dither.NONE)
    pal = (q.getpalette() + [0] * 768)[:768]
    q = np.asarray(q)
    error = np.abs(np.array(pal).reshape(-1, 3)[q] - raw.astype(int)).mean()
    print(f"flag_color.png: mean palette error {error:.1f} per channel")
    return bytes(pal) + q.astype(np.uint8).tobytes()


def pack(d, image, target):
    """Axes stay as they are: the original stands unrotated, with its origin on the axis of the pole."""
    names, part = d["names"], d["part"]
    n = d["nrm"].reshape(-1, 3)
    n = n / np.linalg.norm(n, axis=1, keepdims=True)
    corners = np.column_stack([np.round(d["pos"].reshape(-1, 3) * 1e5), np.round(n * 32767),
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
        geometry(int(sys.argv[-2]), sys.argv[-1])
    else:
        target = sys.argv[1] if len(sys.argv) > 1 else MODELS
        image = texture()
        for side in (0, 1):
            with tempfile.TemporaryDirectory() as tmp:
                npz = os.path.join(tmp, "mesh.npz")
                r = subprocess.run([BLENDER, "--background", os.path.join(HERE, "flag.blend"), "--python-exit-code",
                                    "1", "--python", os.path.abspath(__file__), "--", "--geometry", str(side), npz],
                                   capture_output=True, text=True, encoding="utf-8", errors="replace")
                if r.returncode or not os.path.exists(npz):
                    sys.exit(r.stdout[-3000:] + r.stderr[-3000:])
                with np.load(npz) as f:
                    d = {k: f[k] for k in f.files}
            for name in d["names"]:
                s = d["sky"][d["part"] == list(d["names"]).index(name)]
                print(f"Side {side}, open sky {name}: {s.min():.2f} to {s.max():.2f}, mean {s.mean():.2f}")
            pack(d, image, os.path.join(target, f"PTPLANE-8-{side}.rbm"))
