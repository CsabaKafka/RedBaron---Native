"""Exports fokker_e3.blend for Red Baron Native (file format RBM, see docs/FORMATS.md).

Usage with the system Python (Pillow, numpy):
    python export_redbaron.py [target file]
The script starts Blender itself for the geometry, then packs mesh and texture together.

Axes in the file: x right, y toward the nose, z up, meters, origin as in the Blender model.
Rigging wires and control cables become lines because they are thinner than a pixel in the game.
"""
import math
import os
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "common"))
from paths import BLENDER, MODELS  # noqa: E402

TARGET = os.path.join(MODELS, "FOKE3.rbm")
TEXTURE = 2048      # edge length per atlas; in the file they form a 2 x 2 grid (fourth field empty)
WIRE_MAX_R = 0.012  # m: thinner long tubes become lines (0.0113 = wire with turnbuckle)
RELIEF = 3.0        # strength of ribs and seams in the color
# Atlas -> (column, row from the top, colors of the shared palette). The cockpit gets its own colors,
# otherwise the large covering would crowd out the small dials.
ATLAS = {"covering": (0, 0, 176), "parts": (1, 0, 176), "cockpit": (0, 1, 80)}
TEXTURED = {"Covering": "covering", "Parts": "parts", "Propeller_wood": "parts",
            **{f"Cockpit_{n}": "cockpit" for n in ("Fabric", "Sheet", "Leather", "Wood", "Panel", "Dial")}}
# Occlusion (share of open sky per corner) only in the interior; outside it stays 1.
INTERIOR_PARTS = ("Cockpit", "Needle", "Stick", "Rudder_bar", "Warping_shaft")
INTERIOR_MATERIALS = ("Cockpit_", "Interior", "Sheet_interior")
RAYS = 48
# End poses for the controls in the game: (name in the file, property of Fokker_E3, value)
POSES = [(e + v, e, w) for e in ("Warp", "Elevator", "Rudder") for v, w in (("+", 1.0), ("-", -1.0))]
EYE = "Pilot_eye"  # empty object; becomes a part without faces, its pivot is the eye point


def srgb(c):
    c = np.clip(np.asarray(c, float), 0, 1)
    return np.where(c <= 0.0031308, 12.92 * c, 1.055 * c ** (1 / 2.4) - 0.055)


# ---------------------------------------------------------------- inside Blender
def sky():
    """Evenly distributed directions of the hemisphere around +z, cosine weighted."""
    i = np.arange(RAYS) + 0.5
    r, w = np.sqrt(i / RAYS), i * np.pi * (3 - np.sqrt(5))
    return np.column_stack([r * np.cos(w), r * np.sin(w), np.sqrt(1 - r * r)])


def wire_sky(tree, a, b):
    """Open sky at the middle of a wire (all directions above the horizontal)."""
    from mathutils import Vector
    o = Vector((np.asarray(a) + b) / 2)
    return sum(tree.ray_cast(o + Vector(v) * 0.01, Vector(v), 4.0)[0] is None for v in sky()) / RAYS


def occlusion(tree, co, nr, lv, tri, mask, is_dial):
    """Open sky per triangle corner (0..1), averaged over corners with the same position and normal."""
    from mathutils import Vector
    ao = np.ones(tri.shape)
    if not mask.any():
        return ao
    t = tri[mask]
    p = co[lv[t]]
    n = nr[t] / np.maximum(np.linalg.norm(nr[t], axis=2, keepdims=True), 1e-9)
    # Start slightly inside the face and in front of it, otherwise the rays hit the neighboring faces.
    # Dials: in front of the glass, otherwise their own rim darkens the whole dial.
    z = is_dial[mask][:, None, None]
    start = p + (p.mean(axis=1, keepdims=True) - p) * np.where(z, 0.5, 0.12) + n * np.where(z, 0.012, 0.002)
    key = np.column_stack([lv[t].ravel(), np.round(n.reshape(-1, 3) * 100)]).astype(np.int64)
    unique, inverse = np.unique(key, axis=0, return_inverse=True)
    inverse = inverse.ravel()
    total, count = np.zeros(len(unique)), np.zeros(len(unique))
    directions = sky()
    for s, m, k in zip(start.reshape(-1, 3), n.reshape(-1, 3), inverse):
        if count[k] >= 2:                        # two samples per corner are enough
            continue
        a = np.cross(m, [1, 0, 0] if abs(m[0]) < 0.8 else [0, 1, 0])
        a /= np.linalg.norm(a)
        o = Vector(s)
        d = directions @ np.array([a, np.cross(m, a), m])
        total[k] += sum(tree.ray_cast(o, Vector(v), 4.0)[0] is None for v in d) / RAYS
        count[k] += 1
    ao[mask] = (total / count)[inverse].reshape(-1, 3)
    return ao


def positions(o):
    """Vertex positions of an evaluated object in world coordinates."""
    me = o.to_mesh()
    co = np.empty(len(me.vertices) * 3, np.float64)
    me.vertices.foreach_get("co", co)
    mw = np.array(o.matrix_world)
    o.to_mesh_clear()
    return co.reshape(-1, 3) @ mw[:3, :3].T + mw[:3, 3]


def geometry(output):
    import bpy
    from mathutils.bvhtree import BVHTree
    dg = bpy.context.evaluated_depsgraph_get()
    materials, parts = [], []
    mat_index = {}
    data = {}
    for o in sorted((o for o in bpy.data.objects if o.type == "MESH"), key=lambda o: o.name):
        me = o.evaluated_get(dg).to_mesh()
        me.calc_loop_triangles()
        mw = np.array(o.matrix_world)
        nr = np.empty(len(me.loops) * 3, np.float32)
        me.corner_normals.foreach_get("vector", nr)
        nr = nr.reshape(-1, 3) @ np.linalg.inv(mw[:3, :3])
        uv = np.empty(len(me.loops) * 2, np.float32)
        me.uv_layers.active.data.foreach_get("uv", uv)
        uv = uv.reshape(-1, 2)
        n = len(me.loop_triangles)
        corners = np.empty(n * 3, np.int32)
        me.loop_triangles.foreach_get("loops", corners)
        slot = np.empty(n, np.int32)
        me.loop_triangles.foreach_get("material_index", slot)
        lv = np.empty(len(me.loops), np.int32)
        me.loops.foreach_get("vertex_index", lv)
        numbers = []
        for s in o.material_slots:
            m = s.material
            if m.name not in mat_index:
                mat_index[m.name] = len(materials)
                color = m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value
                materials.append((m.name, [float(c) for c in color[:3]]))
            numbers.append(mat_index[m.name])
        i = len(parts)
        parts.append((o.name, [float(c) for c in o.matrix_world.translation], list(o.get("Axis", (0, 0, 0))),
                      math.radians(o.get("Travel", 0.0))))
        data[f"co{i}"], data[f"nr{i}"], data[f"uv{i}"] = positions(o.evaluated_get(dg)), nr, uv
        data[f"tri{i}"], data[f"lv{i}"] = corners.reshape(-1, 3), lv
        data[f"mat{i}"] = np.array(numbers)[slot]
    corners, faces, n = [], [], 0
    for i in range(len(parts)):
        corners.append(data[f"co{i}"])
        faces.append(data[f"lv{i}"][data[f"tri{i}"]] + n)
        n += len(corners[-1])
    tree = BVHTree.FromPolygons(np.concatenate(corners).tolist(), np.concatenate(faces).tolist(), all_triangles=True)
    inner = np.array([m[0].startswith(INTERIOR_MATERIALS) for m in materials])
    dial = np.array([m[0] == "Cockpit_Dial" for m in materials])
    for i, (name, *_) in enumerate(parts):
        mat = data[f"mat{i}"]
        data[f"ao{i}"] = occlusion(tree, data[f"co{i}"], data[f"nr{i}"], data[f"lv{i}"], data[f"tri{i}"],
                                   np.ones(len(mat), bool) if name.startswith(INTERIOR_PARTS) else inner[mat],
                                    dial[mat])
        if name.startswith(INTERIOR_PARTS):
            _, wires = split_wires(data[f"co{i}"], data[f"lv{i}"][data[f"tri{i}"]])
            data[f"dl{i}"] = np.array([wire_sky(tree, a, b) for _, a, b, _ in wires])
    # end poses: the same meshes again, only the vertex positions
    root = bpy.data.objects["Fokker_E3"]
    for name, control, value in POSES:
        root[control] = value
        root.update_tag()
        bpy.context.view_layer.update()
        dg = bpy.context.evaluated_depsgraph_get()
        for i, (part, *_) in enumerate(parts):
            data[f"{name}{i}"] = positions(bpy.data.objects[part].evaluated_get(dg))
        root[control] = 0.0
    parts.append((EYE, [float(c) for c in bpy.data.objects[EYE].matrix_world.translation], [0, 0, 0], 0))
    np.savez(output, parts=np.array([t[0] for t in parts]), pivots=np.array([t[1] for t in parts]),
             axis=np.array([t[2] for t in parts], float), travel=np.array([t[3] for t in parts], float),
             mat=np.array([m[0] for m in materials]), color=np.array([m[1] for m in materials]), **data)


# ------------------------------------------------------------- system Python
def components(tri, n):
    """Component number per vertex (smallest vertex number of the component)."""
    k = np.arange(n)
    while True:
        m = k[tri].min(axis=1)
        new = k.copy()
        for s in range(3):
            np.minimum.at(new, tri[:, s], m)
        new = new[new]
        if np.array_equal(new, k):
            return k
        k = new


def axis_ends(p):
    center = p.mean(axis=0)
    axis = np.linalg.svd(p - center, full_matrices=False)[2][0]
    t = (p - center) @ axis
    r = np.linalg.norm(p - center - np.outer(t, axis), axis=1).max()
    return center + axis * t.min(), center + axis * t.max(), r


def split_wires(co, tri):
    """Long thin tubes as lines: (mask of the remaining triangles, [(first triangle, start, end, vertices)])."""
    k = components(tri, len(co))
    keep = np.ones(len(tri), bool)
    lines = []
    for nr in np.unique(k[tri[:, 0]]):
        corners = np.flatnonzero(k == nr)
        a, b, r = axis_ends(co[corners])
        if r > WIRE_MAX_R or np.linalg.norm(b - a) < 50 * r:
            continue
        own = k[tri[:, 0]] == nr
        lines.append((np.argmax(own), a, b, corners))
        keep &= ~own
    return keep, lines


def wire_motion(old, new, a, b, corners):
    """Shifts of both wire ends when the vertices move from old to new."""
    p, q, _ = axis_ends(new[corners])
    if np.dot(q - p, b - a) < 0:
        p, q = q, p
    return p - a, q - b


def to_game(p):
    """Blender (nose -y) -> game (nose +y): half turn about the vertical axis."""
    return np.asarray(p) * [-1, -1, 1]


def texture():
    """All atlases in one image with a shared palette: (768 bytes of palette, color numbers, edge length)."""
    from PIL import Image
    Image.MAX_IMAGE_PIXELS = None
    folder = os.path.join(HERE, "textures")

    def load(a, kind):
        return np.asarray(Image.open(os.path.join(folder, f"{a}_{kind}.png")).convert("RGB")
                          .resize((TEXTURE, TEXTURE), Image.BOX), np.float32)

    def image(a):
        ao, n = load(a, "orm")[..., 0] / 255, load(a, "normal") / 127.5 - 1
        # The game has no normal maps: ribs and seams are baked into the color as grazing light.
        f = load(a, "color") * (ao * np.clip(1 + RELIEF * (0.8 * n[..., 0] + 0.6 * n[..., 1]), 0.6, 1.3))[..., None]
        return np.clip(f + 0.5, 0, 255).astype(np.uint8)

    side = 2 * TEXTURE
    numbers, palette = np.zeros((side, side), np.uint8), []
    for colors in dict.fromkeys(f for _, _, f in ATLAS.values()):
        group = [a for a, v in ATLAS.items() if v[2] == colors]
        raw = np.hstack([image(a) for a in group])
        q = Image.fromarray(raw).quantize(colors, method=Image.Quantize.MEDIANCUT, kmeans=8, dither=Image.Dither.NONE)
        pal = (q.getpalette() + [0] * 768)[:colors * 3]
        q = np.asarray(q)
        failures = np.abs(np.array(pal).reshape(-1, 3)[q] - raw.astype(int)).mean()
        print(f"Palette {'+'.join(group)}: {colors} colors, mean error {failures:.1f} per channel")
        for i, a in enumerate(group):
            x, y = ATLAS[a][0] * TEXTURE, ATLAS[a][1] * TEXTURE
            numbers[y:y + TEXTURE, x:x + TEXTURE] = q[:, i * TEXTURE:(i + 1) * TEXTURE] + len(palette) // 3
        palette += pal
    assert len(palette) <= 768
    return bytes((palette + [0] * 768)[:768]), numbers.tobytes(), side


def pack(npz, target, image):
    d = np.load(npz)
    names, pivots = d["parts"], to_game(d["pivots"])
    mats = [str(m) for m in d["mat"]]
    pos, nrm, uvs, light, idx, groups, lines = [], [], [], [], [], [], []
    pose = {name: ([], []) for name, *_ in POSES}      # name -> (vertices, wires)
    base = 0
    for i, name in enumerate(names):
        if name == EYE:
            continue
        co, tri, lv, mat, ao = (d[f"{a}{i}"] for a in ("co", "tri", "lv", "mat", "ao"))
        keep, ends = split_wires(co, lv[tri])
        bright = d[f"dl{i}"] if f"dl{i}" in d else np.ones(len(ends))
        shift = {n: d[f"{n}{i}"] - co for n in pose}
        for (t, p, q, corners), h in zip(ends, bright):
            for n, (_, moved) in pose.items():
                if np.abs(shift[n][corners]).max() > 1e-5:
                    u, v = wire_motion(co, d[f"{n}{i}"], p, q, corners)
                    moved.append((len(lines), to_game(u), to_game(v)))
            lines.append((i, int(mat[t]), to_game(p), to_game(q), round(255 * float(h))))
        tri, mat, ao = tri[keep], mat[keep], np.round(ao[keep] * 255)
        n = d[f"nr{i}"] * [-1, -1, 1]
        n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        uv = d[f"uv{i}"]
        raw = np.column_stack([lv, np.round(n * 32767), np.zeros((len(lv), 3))]).astype(np.int64)
        for m in np.unique(mat):
            t = tri[mat == m]
            key = raw[t.ravel()]
            if mats[m] in TEXTURED:   # move into the field of the atlas (v up)
                column, row, _ = ATLAS[TEXTURED[mats[m]]]
                q = (np.clip(uv[t.ravel()], 0, 1) + [column, 1 - row]) / 2
                key[:, 4:6] = np.round(q * 65535)
            key[:, 6] = ao[mat == m].ravel()
            # merge corners with the same position, normal, UV and occlusion
            unique, inverse = np.unique(key, axis=0, return_inverse=True)
            pos.append(to_game(co[unique[:, 0]]))
            nrm.append(unique[:, 1:4])
            uvs.append(unique[:, 4:6])
            light.append(unique[:, 6])
            start = sum(len(x) for x in idx)
            idx.append(inverse.ravel() + base)
            groups.append((i, int(m), start, len(idx[-1])))
            for n, (moved, _) in pose.items():
                w = to_game(shift[n][unique[:, 0]])
                nr = np.flatnonzero(np.abs(w).max(axis=1) > 1e-5)
                moved += [(base + int(j), w[j]) for j in nr]
            base += len(unique)
    pos, nrm, uvs, light, idx = (np.concatenate(x) for x in (pos, nrm, uvs, light, idx))
    palette, pixel, side = image
    color = np.round(srgb(d["color"]) * 255).astype(int)
    out = bytearray(b"RBM1")
    out += struct.pack("<11I", len(names), len(mats), len(groups), len(lines), len(pos), len(idx),
                       side, side, len(pose), sum(len(e) for e, _ in pose.values()),
                       sum(len(l) for _, l in pose.values()))
    for n, p, a, w in zip(names, pivots, to_game(d["axis"]), d["travel"]):
        out += str(n).encode("ascii").ljust(24, b"\0") + struct.pack("<7f", *p, *a, w)
    for m, c in zip(mats, color):
        out += struct.pack("<4B", *c, 1 if m in TEXTURED else 0)
    for g in groups:
        out += struct.pack("<4I", *g)
    for t, m, a, b, h in lines:
        out += struct.pack("<2I6fI", t, m, *a, *b, h)
    out += pos.astype("<f4").tobytes() + nrm.astype("<i2").tobytes() + uvs.astype("<u2").tobytes()
    out += light.astype("u1").tobytes()
    out += idx.astype("<u4").tobytes()
    for n, (e, l) in pose.items():
        out += n.encode("ascii").ljust(24, b"\0") + struct.pack("<2I", len(e), len(l))
    for e, _ in pose.values():
        out += b"".join(struct.pack("<I3f", nr, *w) for nr, w in e)
    for _, l in pose.values():
        out += b"".join(struct.pack("<I6f", nr, *u, *v) for nr, u, v in l)
    out += palette + pixel
    print("Poses:", {n: (len(e), len(l)) for n, (e, l) in pose.items()})
    print("Rotating:", {str(n): round(math.degrees(w)) for n, a, w in zip(names, d["axis"], d["travel"]) if np.any(a)})
    os.makedirs(os.path.dirname(target), exist_ok=True)
    with open(target, "wb") as f:
        f.write(out)
    print("Lines from:", sorted({str(names[t]) for t, *_ in lines}))
    e = [pos[:, a].max() - pos[:, a].min() for a in range(3)]
    print(f"{target}: {len(out) / 1e6:.1f} MB, {len(names)} parts, {len(idx) // 3} triangles, {len(pos)} vertices, "
          f"{len(lines)} wires, span {e[0]:.3f} m, length {e[1]:.3f} m, height {e[2]:.3f} m")


if __name__ == "__main__":
    if "--geometry" in sys.argv:
        geometry(sys.argv[-1])
    else:
        target = sys.argv[1] if len(sys.argv) > 1 else TARGET
        with ThreadPoolExecutor(1) as side_task, tempfile.TemporaryDirectory() as tmp:
            image = side_task.submit(texture)      # while Blender is working
            npz = os.path.join(tmp, "mesh.npz")
            r = subprocess.run([BLENDER, "--background", os.path.join(HERE, "fokker_e3.blend"),
                                "--python-exit-code", "1", "--python", os.path.abspath(__file__),
                                "--", "--geometry", npz],
                               capture_output=True, text=True, encoding="utf-8", errors="replace")
            if r.returncode or not os.path.exists(npz):
                sys.exit(r.stdout[-3000:] + r.stderr[-3000:])
            pack(npz, target, image.result())
