"""Checks tower.blend: dimensions against the original, ladder, atlas, UVs, faces.

Usage: blender.exe --background tower.blend --python-exit-code 1 --python check_tower.py
"""
import os
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from dimensions import ATLAS, ATLAS_SIZE, CABIN, FLOOR_Z, FOOT, LEG_TOP, MID_Z, RUNG, TOP, WIN_BOTTOM, leg_center

failures = 0


def ok(text, passed):
    global failures
    failures += not passed
    print(("ok     " if passed else "FAILED ") + text)


ob = {o.name: o for o in bpy.data.objects if o.type == "MESH" and o.parent and o.parent.name == "Tower"}


def points(name):
    return np.array([ob[name].matrix_world @ v.co for v in ob[name].data.vertices])


frame, cabin, roof = points("Frame"), points("Cabin"), points("Roof")
feet = frame[np.abs(frame[:, 2]) < 0.06]
ok(f"Legs at the ground {2 * leg_center(0):.2f} m apart (axes), original {2 * FOOT:.2f} m",
   abs(leg_center(0) - FOOT) < 0.01 and np.abs(feet[:, :2]).max() < FOOT + 0.25)
walls = cabin[cabin[:, 2] > WIN_BOTTOM]
ok(f"Cabin {np.ptp(walls[:, 0]):.2f} x {np.ptp(walls[:, 1]):.2f} m (with corner boards), original {2 * CABIN:.2f} m",
   abs(np.ptp(walls[:, 0]) - 2 * CABIN) < 0.1 and abs(np.ptp(walls[:, 1]) - 2 * CABIN) < 0.1)
ok(f"Top {roof[:, 2].max():.3f} m, original {TOP:.3f} m", abs(roof[:, 2].max() - TOP) < 0.005)
ok(f"Cabin box closed at {cabin[:, 2].min():.2f} m, platform of the original at {FLOOR_Z:.2f} m",
   abs(cabin[:, 2].min() - (LEG_TOP - 0.02)) < 0.01)
print(f"       Middle frame and landing at {MID_Z:.2f} m, rungs every {RUNG:.2f} m")

# the atlas fields must not overlap (bars use four strips of 0.22 m)
boxes = [(n, u0, v0, u0 + w, v0 + h) for n, (u0, v0, w, h) in ATLAS.items()]
overlap = [(a[0], b[0]) for i, a in enumerate(boxes) for b in boxes[i + 1:]
           if a[1] < b[3] and b[1] < a[3] and a[2] < b[4] and b[2] < a[4]]
ok(f"Atlas fields inside {ATLAS_SIZE:.0f} m and apart {overlap}",
   not overlap and all(x[3] <= ATLAS_SIZE and x[4] <= ATLAS_SIZE for x in boxes))

n = 0
for o in ob.values():
    me = o.data
    me.calc_loop_triangles()
    n += len(me.loop_triangles)
    uv = np.array([q.uv for q in me.uv_layers.active.data])
    ok(f"{o.name}: UV inside the image, no empty faces",
       uv.min() >= 0 and uv.max() <= 1 and min(q.area for q in me.polygons) > 1e-7)
ok(f"{n} triangles (limit 3000)", n <= 3000)

# rays from outside must hit front sides only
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
    r[2] = abs(r[2]) * 0.8 - 0.2                  # also from below, toward the floor of the cabin
    start = Vector(r / np.linalg.norm(r) * 40 + np.array((0, 0, 7)))
    if start.z < 0.2:
        continue
    target = Vector(rng.uniform((-FOOT, -FOOT, 0.1), (FOOT, FOOT, TOP)))
    place, normal, _, _ = tree.ray_cast(start, (target - start).normalized())
    if place is not None:
        count += 1
        back += normal.dot(target - start) > 0
ok(f"{count} rays from outside, {back} on back faces", count > 3000 and back <= count // 10000)
print("Failures:", failures)
sys.exit(failures > 0)
