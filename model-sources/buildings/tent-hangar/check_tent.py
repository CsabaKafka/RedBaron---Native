"""Checks tent.blend: footprint against the original, clearance for an Albatros D.III, UVs, faces.

Usage: blender.exe --background tent.blend --python-exit-code 1 --python check_tent.py
"""
import os
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dimensions import COLLAR_Z, D, DOOR_H, OPEN_X, RIDGE, SAG_HEM, W, opening_top

# Albatros D.III, published dimensions: span 9.04 m, length 7.33 m, height 2.98 m
SPAN, LENGTH, HEIGHT = 9.04, 7.33, 2.98
failures = 0


def ok(text, passed):
    global failures
    failures += not passed
    print(("ok     " if passed else "FAILED ") + text)


ob = {o.name: o for o in bpy.data.objects if o.type == "MESH" and o.parent and o.parent.name == "Tent"}
canvas = np.array([ob["Canvas"].matrix_world @ v.co for v in ob["Canvas"].data.vertices])
for text, actual, expected in (("Width at the ground", np.ptp(canvas[canvas[:, 2] < 0.01][:, 0]), 920 / 64),
                               ("Depth", np.ptp(canvas[:, 1]), 996 / 64)):
    ok(f"{text} {actual:.2f} m, original {expected:.2f} m", abs(actual - expected) < 0.05)
print(f"       Ridge {canvas[:, 2].max():.2f} m (original {280 / 64:.2f} m, raised on purpose)")

edge = opening_top(SPAN / 2)
ok(f"Opening {2 * OPEN_X:.2f} m wide, Albatros span {SPAN:.2f} m", 2 * OPEN_X > SPAN + 1.5)
ok(f"Opening {edge:.2f} m high at the wing tips (x = {SPAN / 2:.2f}), Albatros {HEIGHT:.2f} m", edge > HEIGHT + 0.15)
ok(f"Opening {DOOR_H - SAG_HEM:.2f} m high in the middle", DOOR_H - SAG_HEM > HEIGHT + 0.8)
ok(f"Collar ties at {COLLAR_Z:.2f} m, above the Albatros", COLLAR_Z - 0.05 > HEIGHT + 0.5)
ok(f"Two aircraft one behind the other: {2 * LENGTH:.2f} m in {2 * D - 0.3:.2f} m", 2 * LENGTH < 2 * D - 0.3)

# frame and canvas must leave the space of two Albatros free
box_hit = [v for n in ("Frame", "Canvas") for v in (ob[n].matrix_world @ p.co for p in ob[n].data.vertices)
           if abs(v.x) < SPAN / 2 and abs(v.y) < D - 0.15 and 0.05 < v.z < HEIGHT]
ok(f"No timber or canvas inside the space of the aircraft ({len(box_hit)} points)", not box_hit)

n = 0
for o in ob.values():
    me = o.data
    me.calc_loop_triangles()
    n += len(me.loop_triangles)
    uv = np.array([q.uv for q in me.uv_layers.active.data])
    ok(f"{o.name}: UV inside the image, no empty faces",
       uv.min() >= 0 and uv.max() <= 1 and min(q.area for q in me.polygons) > 1e-6)
ok(f"{n} triangles (limit 3000)", n <= 3000)

# rays from outside and through the opening must hit front sides only
corners, faces = [], []
for o in ob.values():
    i = len(corners)
    corners += [o.matrix_world @ v.co for v in o.data.vertices]
    faces += [[i + k for k in q.vertices] for q in o.data.polygons]
tree = BVHTree.FromPolygons(corners, faces)
rng = np.random.default_rng(1)
back = count = 0
for _ in range(20000):
    r = rng.normal(size=3)
    r[2] = abs(r[2])
    start = Vector(r / np.linalg.norm(r) * 60)
    target = Vector(rng.uniform((-W, -D, 0.1), (W, D, RIDGE)))
    place, normal, _, _ = tree.ray_cast(start, (target - start).normalized())
    if place is not None:
        count += 1
        back += normal.dot(target - start) > 0
# A ray that grazes an edge shared by the inner side and a closing strip may report either face: allow one in 10000.
ok(f"{count} rays from outside, {back} on back faces", count > 15000 and back <= count // 10000)
print("Failures:", failures)
sys.exit(failures > 0)
