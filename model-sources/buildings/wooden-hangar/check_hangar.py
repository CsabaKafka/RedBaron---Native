"""Checks hangar.blend: dimensions against the original, clearance of the E.III, doors, UVs, faces.

Usage: blender.exe --background hangar.blend --python-exit-code 1 --python check_hangar.py
"""
import os
import sys

import bpy
import numpy as np
from mathutils.bvhtree import BVHTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dimensions import FLOOR, BAY, POST, T, DOOR_H, DOOR_L, DOOR_R, WALL
from render_views import fokker

failures = 0


def ok(text, passed):
    global failures
    failures += not passed
    print(("ok     " if passed else "FAILED ") + text)


def points(o):
    return np.array([o.matrix_world @ v.co for v in o.data.vertices])


def tree(o):
    me = o.data
    return BVHTree.FromPolygons([o.matrix_world @ v.co for v in me.vertices], [p.vertices[:] for p in me.polygons])


ob = {o.name: o for o in bpy.data.objects if o.type == "MESH" and o.parent and o.parent.name == "Hangar"}
doors = [ob[f"Door_{i}"] for i in (1, 2, 3)]
w, d = points(ob["Walls"]), points(ob["Roof"])
for text, actual, expected in (("Length", np.ptp(w[:, 0]), 2916 / 64), ("Depth", np.ptp(w[:, 1]), 1164 / 64),
                               ("Height", d[:, 2].max(), 418 / 64), ("Door width", DOOR_R - DOOR_L, 2004 / 64)):
    ok(f"{text} {actual:.2f} m, original {expected:.2f} m", abs(actual - expected) < 0.03)

aircraft, m = fokker()
p = np.array([m @ o.matrix_world @ v.co for o in aircraft.objects if o.type == "MESH" for v in o.data.vertices])
width, length, height = np.ptp(p, axis=0)
free = BAY - POST
ok(f"Clearance per door {free:.2f} m, E.III {width:.2f} m wide", free > width + 0.3)
ok(f"Door height {DOOR_H - FLOOR:.2f} m, E.III {height:.2f} m high", DOOR_H - FLOOR > height + 0.3)
ok(f"Hangar depth {2 * T - 2 * WALL:.2f} m, E.III {length:.2f} m long", 2 * T - 2 * WALL > length + 2)

root = bpy.data.objects["Hangar"]
for open_ in (0.0, 0.5, 1.0):
    root["Doors_open"] = open_
    root.update_tag()
    bpy.context.view_layer.update()
    hits = [f"{t.name}/{n}" for t in doors for n in ("Walls", "Roof", "Trusses", "Floor", "Rails")
            if tree(t).overlap(tree(ob[n]))]
    hits += [f"{a.name}/{b.name}" for a in doors for b in doors if a.name < b.name and tree(a).overlap(tree(b))]
    ok(f"Doors_open {open_}: no intersections {hits}", not hits)
    x = sorted((points(t)[:, 0].min(), points(t)[:, 0].max()) for t in doors)
    if open_ == 0:
        ok("closed: doors leave no gap", abs(x[0][0] - DOOR_L) < 1e-3 and abs(x[2][1] - DOOR_R) < 1e-3
           and all(abs(a[1] - b[0]) < 1e-3 for a, b in zip(x, x[1:])))
    if open_ == 1:
        ok("open: opening completely clear", max(b for _, b in x) < DOOR_L + 1e-3)

n = 0
for o in ob.values():
    me = o.data
    me.calc_loop_triangles()
    n += len(me.loop_triangles)
    uv = np.array([q.uv for q in me.uv_layers.active.data])
    ok(f"{o.name}: UV inside the image, no empty faces",
       uv.min() >= 0 and uv.max() <= 1 and min(q.area for q in me.polygons) > 1e-5)
ok(f"{n} triangles (limit 3000)", n <= 3000)

# outer faces: rays from outside must hit a front side first
root["Doors_open"] = 0.0
root.update_tag()
bpy.context.view_layer.update()
corners, faces = [], []
for o in ob.values():
    i = len(corners)
    corners += [o.matrix_world @ v.co for v in o.data.vertices]
    faces += [[i + k for k in q.vertices] for q in o.data.polygons]
everything = BVHTree.FromPolygons(corners, faces)
rng = np.random.default_rng(1)
back = count = 0
from mathutils import Vector
for _ in range(20000):
    r = rng.normal(size=3)
    r[2] = abs(r[2])
    start = Vector(r / np.linalg.norm(r) * 80)
    target = Vector(rng.uniform((-22, -9, 0.1), (22, 9, 6)))
    place, normal, _, _ = everything.ray_cast(start, (target - start).normalized())
    if place is not None:
        count += 1
        back += normal.dot(target - start) > 0
ok(f"{count} rays from outside, {back} on back faces", count > 15000 and back == 0)
print("Failures:", failures)
sys.exit(failures > 0)
