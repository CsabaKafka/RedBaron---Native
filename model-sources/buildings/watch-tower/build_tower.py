"""Builds the watch tower for Red Baron Native: tower.blend.

Usage (once before: python paint_textures.py):
    blender.exe --background --python-exit-code 1 --python build_tower.py

Separate objects below the empty object "Tower": Frame (legs, frames, braces, landing), Ladder, Cabin (walls, floor),
Windows, Roof.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from dimensions import (CABIN, EAVE_FRONT, HATCH, LADDER_SLOPE, LADDER_W, LANDING, LEG, LEG_TOP, MID_Z, OVERHANG,
                        PLANK, RAIL, ROOF, RUNG, SILL_Z, WALL, WALL_Z0, WIN_BOTTOM, WIN_DEPTH, WIN_GAP, WIN_TOP, WIN_W,
                        leg_center, outer, roof_top, uv)

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.unit_settings.system = "METRIC"
collection = bpy.data.collections.new("Tower")
sc.collection.children.link(collection)
root = bpy.data.objects.new("Tower", None)
collection.objects.link(root)


def material():
    m = bpy.data.materials.new("Tower")
    m.use_nodes = True
    tree = m.node_tree
    bsdf = tree.nodes["Principled BSDF"]

    def image(file, color):
        n = tree.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.join(HERE, "textures", file))
        n.image.filepath = "//textures/" + file
        if not color:
            n.image.colorspace_settings.name = "Non-Color"
        return n
    tree.links.new(image("tower_color.png", True).outputs["Color"], bsdf.inputs["Base Color"])
    orm = tree.nodes.new("ShaderNodeSeparateColor")
    tree.links.new(image("tower_orm.png", False).outputs["Color"], orm.inputs["Color"])
    tree.links.new(orm.outputs["Green"], bsdf.inputs["Roughness"])
    tree.links.new(orm.outputs["Blue"], bsdf.inputs["Metallic"])
    nm = tree.nodes.new("ShaderNodeNormalMap")
    tree.links.new(image("tower_normal.png", False).outputs["Color"], nm.inputs["Color"])
    tree.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return m


TOWER_MATERIAL = material()


class Mesh:
    """Collects polygons with their atlas position; corners counterclockwise seen from outside."""

    def __init__(self):
        self.p, self.f, self.uv = [], [], []

    def face(self, points, spots, field):
        i = len(self.p)
        self.p += [Vector(p) for p in points]
        self.f.append(range(i, i + len(points)))
        self.uv += [uv(field, *q) for q in spots]

    def beam(self, a, b, depth, width, facing, field="timber", ends=True):
        """Bar from a to b. depth is measured along facing (made square to the axis), width across it."""
        a, b = Vector(a), Vector(b)
        r = b - a
        axis = r.normalized()
        n = Vector(facing)
        n = (n - axis * n.dot(axis)).normalized()
        s = axis.cross(n)
        n, s = n * (depth / 2), s * (width / 2)
        corners = [-s - n, s - n, s + n, -s + n]
        for i in range(4):
            p, q = corners[i], corners[(i + 1) % 4]
            w = (q - p).length
            k = 0.22 * i                              # four strips side by side, so the grain does not repeat
            self.face([a + q, a + p, b + p, b + q], [(0, k + w), (0, k), (r.length, k), (r.length, k + w)], field)
        if ends:
            for m, z in ((a, corners), (b, corners[::-1])):
                self.face([m + e for e in z], [(0, 0), (0.2, 0), (0.2, 0.2), (0, 0.2)], field)

    def make_object(self, name):
        me = bpy.data.meshes.new(name)
        me.from_pydata([tuple(p) for p in self.p], [], self.f)
        uv_layer = me.uv_layers.new(name="UVMap")
        uv_layer.data.foreach_set("uv", [w for q in self.uv for w in q])
        me.materials.append(TOWER_MATERIAL)
        me.validate()
        o = bpy.data.objects.new(name, me)
        collection.objects.link(o)
        o.parent = root
        return o


# The four faces of the tower, each as (along, outward): a point at a along the face, d outside the legs, height z.
SIDES = {"front": ((1, 0), (0, -1)), "right": ((0, 1), (1, 0)), "rear": ((-1, 0), (0, 1)), "left": ((0, -1), (-1, 0))}


def on_face(side, a, z, d=0.0):
    (ax, ay), (nx, ny) = SIDES[side]
    w = outer(z) + d
    return (a * ax + w * nx, a * ay + w * ny, z)


def lean(side):
    """Outward normal of a face of the tower (it leans inward)."""
    _, (nx, ny) = SIDES[side]
    k = (outer(0) - outer(LEG_TOP)) / LEG_TOP
    return Vector((nx, ny, k)).normalized()


# ---------------------------------------------------------------- frame
fr = Mesh()
for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
    c0, c1 = leg_center(0), leg_center(LEG_TOP)
    fr.beam((sx * c0, sy * c0, -0.05), (sx * c1, sy * c1, LEG_TOP), LEG, LEG, (sx, 0, 0))

PANELS = ((SILL_Z, MID_Z), (MID_Z, LEG_TOP - 0.20))
for side in SIDES:
    n = lean(side)
    # braces lie on the legs, the frames on top of the ends of the braces
    for z0, z1 in PANELS:
        for s in (1, -1):
            a0, a1 = s * (outer(z0) - 0.20), -s * (outer(z1) - 0.20)
            d = PLANK[0] / 2 + (0.0 if s > 0 else PLANK[0])
            fr.beam(on_face(side, a0, z0 + 0.08, d), on_face(side, a1, z1 - 0.08, d), PLANK[0], PLANK[1], n, "plank")
    for z in (SILL_Z, MID_Z):
        d = 2 * PLANK[0] + RAIL[0] / 2
        w = outer(z) + 0.12
        fr.beam(on_face(side, -w, z, d), on_face(side, w, z, d), RAIL[0], RAIL[1], n)

# beams below the cabin from leg top to leg top, and two joists across
cz = LEG_TOP - 0.09
c = CABIN - LEG / 2
for side in SIDES:
    (ax, ay), (nx, ny) = SIDES[side]
    fr.beam((-c * ax + c * nx, -c * ay + c * ny, cz), (c * ax + c * nx, c * ay + c * ny, cz), 0.16, 0.18, (nx, ny, 0))
for x in (-1.10, 1.10):
    fr.beam((x, -c + 0.08, cz - 0.01), (x, c - 0.08, cz - 0.01), 0.14, 0.16, (1, 0, 0))

# landing at the middle frame with two joists from the front to the rear frame
x0, x1, y0, y1, lz = LANDING
for x in (x0 + 0.06, x1 - 0.06):
    yy = outer(MID_Z) + 2 * PLANK[0]
    fr.beam((x, -yy, lz - 0.11), (x, yy, lz - 0.11), 0.10, 0.16, (1, 0, 0))
for k, (p, q) in enumerate((((x0, y0), (x1, y0)), ((x1, y0), (x1, y1)), ((x1, y1), (x0, y1)), ((x0, y1), (x0, y0)))):
    lo, hi = lz - 0.04, lz
    fr.face([(p[0], p[1], lo), (q[0], q[1], lo), (q[0], q[1], hi), (p[0], p[1], hi)],
            [(0, 0), (abs(q[0] - p[0]) + abs(q[1] - p[1]), 0), (abs(q[0] - p[0]) + abs(q[1] - p[1]), 0.04), (0, 0.04)],
            "board")
fr.face([(x0, y0, lz), (x1, y0, lz), (x1, y1, lz), (x0, y1, lz)],
        [(0, 0), (x1 - x0, 0), (x1 - x0, y1 - y0), (0, y1 - y0)], "landing")
fr.face([(x0, y1, lz - 0.04), (x1, y1, lz - 0.04), (x1, y0, lz - 0.04), (x0, y0, lz - 0.04)],
        [(0, 0), (x1 - x0, 0), (x1 - x0, y1 - y0), (0, y1 - y0)], "landing")
fr.make_object("Frame")

# ---------------------------------------------------------------- ladder: ground to landing, landing to the trap door
la = Mesh()
run = 1 / math.tan(math.radians(LADDER_SLOPE))


def ladder(x, y_top, z_bottom, z_top, toward):
    """Ladder climbing toward -toward*Y; y_top is where it reaches z_top."""
    y_bottom = y_top + toward * (z_top - z_bottom) * run
    a, b = Vector((0, y_bottom, z_bottom)), Vector((0, y_top, z_top))
    up = (b - a).normalized()
    for s in (-1, 1):
        o = Vector((x + s * LADDER_W / 2, 0, 0))
        la.beam(o + a, o + b, 0.12, 0.05, (0, -toward, 0), "ladder")
        if z_top < LEG_TOP - 0.5:                  # the rails reach above the landing to hold on to
            la.beam(o + b, o + b + Vector((0, 0, 0.95)), 0.12, 0.05, (0, -toward, 0), "ladder")
    k = RUNG
    while k < (b - a).length - 0.05:
        p = a + up * k
        la.beam((x - LADDER_W / 2, p.y, p.z), (x + LADDER_W / 2, p.y, p.z), 0.04, 0.05, (0, 0, 1), "ladder", False)
        k += RUNG


ladder(0.50, y0 - 0.07, 0.0, MID_Z, -1)                  # foot in front of the landing, toward +Y
ladder(-0.50, -0.05, MID_Z, LEG_TOP, 1)           # from the rear part of the landing up to the trap door
la.make_object("Ladder")

# ---------------------------------------------------------------- cabin: box with two windows per side
cb, gl = Mesh(), Mesh()


def wall(side, field):
    """Outer face of one cabin wall; a runs from left to right seen from outside."""
    (ax, ay), (nx, ny) = SIDES[side]

    def at(a, z, d=0.0):
        a -= CABIN
        w = CABIN - d
        return (a * ax + w * nx, a * ay + w * ny, z)

    def top(a):
        p = at(a, 0)
        return roof_top(p[1]) - ROOF

    left = CABIN - WIN_GAP / 2 - WIN_W
    holes = [(left, left + WIN_W), (CABIN + WIN_GAP / 2, CABIN + WIN_GAP / 2 + WIN_W)]
    cuts = [0.0] + [e for h in holes for e in h] + [2 * CABIN]
    for i in range(len(cuts) - 1):
        a0, a1 = cuts[i], cuts[i + 1]
        window = i % 2 == 1
        bands = [(WALL_Z0, WIN_BOTTOM), (WIN_TOP, None)] if window else [(WALL_Z0, None)]
        for z0, z1 in bands:
            p = [(a0, z0), (a1, z0), (a1, z1 if z1 else top(a1)), (a0, z1 if z1 else top(a0))]
            cb.face([at(a, z) for a, z in p], [(a, z - WALL_Z0) for a, z in p], field)
    for a0, a1 in holes:
        rim = [(a0, WIN_BOTTOM), (a1, WIN_BOTTOM), (a1, WIN_TOP), (a0, WIN_TOP)]
        gl.face([at(a, z, WIN_DEPTH) for a, z in rim], [(a, z - WALL_Z0) for a, z in rim], field)
        for (p0, q0), (p1, q1) in zip(rim, rim[1:] + rim[:1]):
            l = abs(p1 - p0) + abs(q1 - q0)
            cb.face([at(p0, q0), at(p1, q1), at(p1, q1, WIN_DEPTH), at(p0, q0, WIN_DEPTH)],
                    [(0, 0), (l, 0), (l, WIN_DEPTH), (0, WIN_DEPTH)], "board")
        # sill board below the window
        sl = WIN_BOTTOM - 0.03
        cb.beam(at(a0 - 0.08, sl, -0.03), at(a1 + 0.08, sl, -0.03), 0.06, 0.06, (nx, ny, 0), "board")


for side in SIDES:
    wall(side, "wall_" + side)
# corner boards cover the joints of the walls
for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
    x, y, z1 = sx * (CABIN - 0.04), sy * (CABIN - 0.04), roof_top(sy * CABIN) - ROOF
    cb.beam((x, y, WALL_Z0 - 0.02), (x, y, z1), 0.12, 0.12, (sx, 0, 0), "board", False)
k = CABIN
cb.face([(-k, k, WALL_Z0), (k, k, WALL_Z0), (k, -k, WALL_Z0), (-k, -k, WALL_Z0)],
        [(0, 2 * k), (2 * k, 2 * k), (2 * k, 0), (0, 0)], "floor_under")
cb.make_object("Cabin")
gl.make_object("Windows")

# ---------------------------------------------------------------- roof: slab with overhang, falling toward the rear
rf = Mesh()
c = CABIN + OVERHANG
corners = [(-c, -c), (c, -c), (c, c), (-c, c)]
rf.face([(x, y, roof_top(y)) for x, y in corners], [(x + c, y + c) for x, y in corners], "roof_top")
rf.face([(x, y, roof_top(y) - ROOF) for x, y in corners[::-1]], [(c - x, y + c) for x, y in corners[::-1]], "roof_under")
for (xa, ya), (xb, yb) in zip(corners, corners[1:] + corners[:1]):
    l = 2 * c
    rf.face([(xa, ya, roof_top(ya) - ROOF), (xb, yb, roof_top(yb) - ROOF), (xb, yb, roof_top(yb)),
             (xa, ya, roof_top(ya))], [(0, 0), (l, 0), (l, ROOF), (0, ROOF)], "board")
rf.make_object("Roof")

bpy.context.view_layer.update()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, "tower.blend"), relative_remap=False)
count = 0
for o in collection.objects:
    if o.type == "MESH":
        o.data.calc_loop_triangles()
        n = len(o.data.loop_triangles)
        count += n
        print(f"  {o.name:10} {n:5} triangles")
print(f"Tower built: {count} triangles, top {EAVE_FRONT:.2f} m")
