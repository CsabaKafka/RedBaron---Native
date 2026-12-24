"""Checks flag.blend: dimensions against the original, atlas, UVs, faces, for both sides.

Usage: blender.exe --background flag.blend --python-exit-code 1 --python check_flag.py
"""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dimensions import (ATLAS, ATLAS_SIZE, DROOP, FLAG_FLY, FLAG_H, FLAG_HOIST, FLAG_L, FLAG_TOP, MOUND_H,
                        MOUND_HALF, POLE_TOP, SIDE_GAP, TRUCK_R)

failures = 0


def ok(text, passed):
    global failures
    failures += not passed
    print(("ok     " if passed else "FAILED ") + text)


# the atlas fields must not overlap
boxes = [(n, u0, v0, u0 + w, v0 + h) for n, (u0, v0, w, h) in ATLAS.items()]
overlap = [(a[0], b[0]) for i, a in enumerate(boxes) for b in boxes[i + 1:]
           if a[1] < b[3] and b[1] < a[3] and a[2] < b[4] and b[2] < a[4]]
ok(f"Atlas fields inside {ATLAS_SIZE:.0f} m and apart {overlap}",
   not overlap and all(x[3] <= ATLAS_SIZE and x[4] <= ATLAS_SIZE for x in boxes))
ok(f"German flag {FLAG_H[0]:.3f} x {FLAG_L:.3f} m = 2:3, British {FLAG_H[1]:.3f} x {FLAG_L:.3f} m = 3:5",
   abs(FLAG_L / FLAG_H[0] - 1.5) < 1e-6 and abs(FLAG_H[1] / FLAG_L - 0.6) < 1e-6)

for side in (0, 1):
    print(f"--- side {side}")
    root = bpy.data.objects[f"Side_{side}"]
    ob = {o.name[:-2]: o for o in bpy.data.objects if o.type == "MESH" and o.parent == root}
    ok(f"Objects {sorted(ob)}", sorted(ob) == ["Flag", "Mound", "Pole"])
    offset = np.array((SIDE_GAP * side, 0, 0))

    def points(name):
        return np.array([ob[name].matrix_world @ v.co for v in ob[name].data.vertices]) - offset

    mound, pole, flag = points("Mound"), points("Pole"), points("Flag")
    ok(f"Mound {2 * np.abs(mound[:, :2]).max():.2f} m wide, {mound[:, 2].max():.2f} m high (ours: "
       f"{2 * MOUND_HALF:.2f} x {MOUND_H:.2f}; the pyramid of the original 3.13 x 3.13)",
       abs(np.abs(mound[:, :2]).max() - MOUND_HALF) < 0.01 and abs(mound[:, 2].max() - MOUND_H) < 0.01
       and mound[:, 2].min() > -0.01)
    top = pole[:, 2].max()
    ok(f"Pole up to {top:.3f} m with the truck, original pole {POLE_TOP:.3f} m",
       POLE_TOP < top < POLE_TOP + 2 * TRUCK_R + 0.01)
    ok(f"Pole stands on the axis, {np.abs(pole[pole[:, 2] > 5][:, :2]).max():.3f} m around it",
       np.abs(pole[pole[:, 2] > 5][:, :2]).max() < 0.1)

    # the cloth: upper corner at the pole, length along the fly, sag of the upper edge as in the original
    hoist = flag[flag[:, 0] < flag[:, 0].min() + 0.01]
    ok(f"Flag at the pole from {hoist[:, 2].min():.3f} to {hoist[:, 2].max():.3f} m: {np.ptp(hoist[:, 2]):.3f} m "
       f"high (side {side} {FLAG_H[side]:.3f}, original {FLAG_HOIST:.3f}), top {FLAG_TOP:.2f}",
       abs(hoist[:, 2].max() - FLAG_TOP) < 0.01 and abs(np.ptp(hoist[:, 2]) - FLAG_H[side]) < 0.01)
    fly = np.ptp(flag[:, 0])
    ok(f"Flag reaches {flag[:, 0].max():.2f} m from the axis ({fly:.2f} m of cloth seen from the side), "
       f"original {FLAG_FLY:.2f} m", abs(flag[:, 0].max() - FLAG_FLY) < 0.3)
    end = flag[flag[:, 0] > flag[:, 0].max() - 0.01]
    sag = math.degrees(math.atan2(FLAG_TOP - end[:, 2].max(), flag[:, 0].max() - hoist[:, 0].mean()))
    ok(f"Upper edge falls {sag:.1f} degrees toward the fly end, original {DROOP:.1f}", abs(sag - DROOP) < 2.5)
    ok(f"Flag between the mound and the top: {flag[:, 2].min():.2f} .. {flag[:, 2].max():.2f} m",
       flag[:, 2].min() > MOUND_H + 5 and flag[:, 2].max() <= POLE_TOP)

    n = 0
    for name, o in ob.items():
        me = o.data
        me.calc_loop_triangles()
        n += len(me.loop_triangles)
        uv = np.array([q.uv for q in me.uv_layers.active.data])
        ok(f"{name}: UV inside the image, no empty faces",
           uv.min() >= 0 and uv.max() <= 1 and min(q.area for q in me.polygons) > 1e-8)
    ok(f"{n} triangles (limit 3000)", n <= 3000)

    # rays from outside must hit front sides only (the cloth has a front and a back of its own)
    corners, faces = [], []
    for o in ob.values():
        i = len(corners)
        corners += [o.matrix_world @ v.co for v in o.data.vertices]
        faces += [[i + k for k in q.vertices] for q in o.data.polygons]
    tree = BVHTree.FromPolygons(corners, faces)
    rng = np.random.default_rng(1 + side)
    back = count = 0
    for _ in range(20000):
        r = rng.normal(size=3)
        r[2] = abs(r[2])
        start = Vector(r / np.linalg.norm(r) * 30 + offset + np.array((1, 0, 5)))
        if start.z < 0.2:
            continue
        target = Vector(rng.uniform((-MOUND_HALF, -MOUND_HALF, 0.05), (FLAG_FLY + 0.4, MOUND_HALF, POLE_TOP)) + offset)
        place, normal, _, _ = tree.ray_cast(start, (target - start).normalized())
        if place is not None:
            count += 1
            back += normal.dot(target - start) > 0
    # a few grazing rays slip into the 4 mm between front and back at the open edges of the cloth
    ok(f"{count} rays from outside, {back} on back faces", count > 3000 and back <= count // 500)

print("Failures:", failures)
sys.exit(failures > 0)
