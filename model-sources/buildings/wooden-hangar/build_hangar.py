"""Builds the wooden hangar for Red Baron Native: hangar.blend.

Usage (once before: python paint_textures.py):
    blender.exe --background --python-exit-code 1 --python build_hangar.py

Separate objects: Walls, Windows, Roof, Trusses, Floor, Rails, Door_1 to Door_3.
The empty object "Hangar" carries the property "Doors_open" (0 = closed, 1 = open).
"""
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from dimensions import (APRON, ATLAS, BAY, DOOR_H, DOOR_L, DOOR_R, DOOR_THICKNESS, FLOOR, L, LD, OVERHANG_FRONT,
                        OVERHANG_GABLE, OVERHANG_REAR, POST, RIDGE, ROOF, SLANT, T, TRACK, WALL, WIN_BOTTOM, WIN_TOP,
                        WIN_Y, roof, uv)

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.unit_settings.system = "METRIC"
collection = bpy.data.collections.new("Hangar")
sc.collection.children.link(collection)
root = bpy.data.objects.new("Hangar", None)
root["Doors_open"] = 1.0
root.id_properties_ui("Doors_open").update(min=0.0, max=1.0, description="0 = doors closed, 1 = doors open")
collection.objects.link(root)


def material():
    m = bpy.data.materials.new("Hangar")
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
    tree.links.new(image("hangar_color.png", True).outputs["Color"], bsdf.inputs["Base Color"])
    orm = tree.nodes.new("ShaderNodeSeparateColor")
    tree.links.new(image("hangar_orm.png", False).outputs["Color"], orm.inputs["Color"])
    tree.links.new(orm.outputs["Green"], bsdf.inputs["Roughness"])
    tree.links.new(orm.outputs["Blue"], bsdf.inputs["Metallic"])
    nm = tree.nodes.new("ShaderNodeNormalMap")
    tree.links.new(image("hangar_normal.png", False).outputs["Color"], nm.inputs["Color"])
    tree.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return m


HANGAR_MATERIAL = material()


class Mesh:
    """Collects polygons with their atlas position; corners counterclockwise seen from outside."""

    def __init__(self):
        self.p, self.f, self.uv = [], [], []

    def face(self, points, spots, field):
        i = len(self.p)
        self.p += points
        self.f.append(range(i, i + len(points)))
        self.uv += [uv(field, *q) for q in spots]

    def beam(self, a, b, height, width, side, field="wood", ends=False):
        """Rectangular bar from a to b; side = direction of the width."""
        from mathutils import Vector
        a, b, s = Vector(a), Vector(b), Vector(side).normalized()
        r = b - a
        n = s.cross(r).normalized() * (height / 2)
        s = s * (width / 2)
        corners = [-s - n, s - n, s + n, -s + n]
        for i in range(4):
            p, q = corners[i], corners[(i + 1) % 4]
            w = min((q - p).length, 0.45)
            self.face([a + q, a + p, b + p, b + q], [(0, w), (0, 0), (r.length, 0), (r.length, w)], field)
        if ends:
            for m, z in ((a, corners), (b, corners[::-1])):
                self.face([m + e for e in z], [(0, 0), (.2, 0), (.2, .2), (0, .2)], field)

    def make_object(self, name):
        me = bpy.data.meshes.new(name)
        me.from_pydata([tuple(p) for p in self.p], [], self.f)
        uv_layer = me.uv_layers.new(name="UVMap")
        uv_layer.data.foreach_set("uv", [w for q in self.uv for w in q])
        me.materials.append(HANGAR_MATERIAL)
        me.validate()
        o = bpy.data.objects.new(name, me)
        collection.objects.link(o)
        o.parent = root
        return o


def bottom(y):
    """Lower edge of the roof skin."""
    return roof(y) - ROOF


# ---------------------------------------------------------------- walls
w = Mesh()


def long_wall(y, front, field, pieces):
    """Vertical rectangles in a plane y; front: the face looks toward -Y."""
    for x0, x1, z0, z1 in pieces:
        p = [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
        if not front:
            p = [(x1, z0), (x0, z0), (x0, z1), (x1, z1)]
        w.face([(x, y, z) for x, z in p], [(x + L if front else L - x, z) for x, z in p], field)


front_pieces = [(-L, DOOR_L, 0, DOOR_H), (-L, DOOR_L, DOOR_H, None), (DOOR_L, DOOR_R, DOOR_H, None),
                (DOOR_R, L, 0, DOOR_H), (DOOR_R, L, DOOR_H, None)]


def inner_pieces(pieces):
    li = L - WALL
    return [(max(a, -li), min(b, li), c, d) for a, b, c, d in pieces]


def with_height(pieces, y):
    return [(a, b, c, bottom(y) if d is None else d) for a, b, c, d in pieces]


long_wall(-T, True, "front", with_height(front_pieces, T))
long_wall(-T + WALL, False, "inner_long", with_height(inner_pieces(front_pieces), T - WALL))
rear = [(-L, L, 0, None)]
long_wall(T, False, "rear", with_height(rear, T))
long_wall(T - WALL, True, "inner_long", with_height(inner_pieces(rear), T - WALL))
# door reveal
for x, y0, y1 in ((DOOR_L, -T, -T + WALL), (DOOR_R, -T + WALL, -T)):
    w.face([(x, y0, 0), (x, y1, 0), (x, y1, DOOR_H), (x, y0, DOOR_H)], [(0, 0), (0, WALL), (DOOR_H, WALL), (DOOR_H, 0)],
           "board")
w.face([(DOOR_L, -T, DOOR_H), (DOOR_L, -T + WALL, DOOR_H), (DOOR_R, -T + WALL, DOOR_H), (DOOR_R, -T, DOOR_H)],
       [(0, 0), (0, WALL), (2 * BAY, WALL), (2 * BAY, 0)], "board")

panes = Mesh()
DEPTH = 0.09                                       # panes behind the wall surface


def gable(x, right, field, depth):
    """Gable wall with a band of windows; right: the face looks toward +X."""
    def put(n, yz, x=x):
        p = yz if right else [(-y, z) for y, z in yz]
        n.face([(x, y, z) for y, z in p], [(y + T, z) for y, z in yz], field)
    u = depth
    for y0, y1 in ((-u, -WIN_Y), (-WIN_Y, 0), (0, WIN_Y), (WIN_Y, u)):
        put(w, [(y0, 0), (y1, 0), (y1, WIN_BOTTOM), (y0, WIN_BOTTOM)])
        if abs(y0 + y1) > 1.5 * WIN_Y:
            put(w, [(y0, WIN_BOTTOM), (y1, WIN_BOTTOM), (y1, WIN_TOP), (y0, WIN_TOP)])
        put(w, [(y0, WIN_TOP), (y1, WIN_TOP), (y1, bottom(y1)), (y0, bottom(y0))])
    return put


for v in (1, -1):
    outer = gable(v * L, v > 0, "gable_a" if v > 0 else "gable_b", T)
    inside = gable(v * (L - WALL), v < 0, "gable_inner", T - WALL)
    band = [(-WIN_Y, WIN_BOTTOM), (WIN_Y, WIN_BOTTOM), (WIN_Y, WIN_TOP), (-WIN_Y, WIN_TOP)]
    outer(panes, band, v * (L - DEPTH))
    inside(panes, band, v * (L - DEPTH - 0.01))
    # window reveal, visible from outside and inside
    for (y0, z0), (y1, z1) in zip(band, band[1:] + band[:1]):
        x0, x1 = (v * (L - WALL), v * L) if v > 0 else (v * L, v * (L - WALL))
        l = abs(y1 - y0) + abs(z1 - z0)
        w.face([(x1, y0, z0), (x1, y1, z1), (x0, y1, z1), (x0, y0, z0)], [(0, 0), (l, 0), (l, WALL), (0, WALL)],
               "board")
w.make_object("Walls")
panes.make_object("Windows")

# ---------------------------------------------------------------- roof
d = Mesh()
G = L + OVERHANG_GABLE
for v, overhang, field in ((-1, OVERHANG_FRONT, "roof_front"), (1, OVERHANG_REAR, "roof_rear")):
    y, l = v * (T + overhang), (T + overhang) * SLANT
    z_top, z_bottom = roof(y), bottom(y)
    r = -v * G                                    # right end, seen from outside
    d.face([(-r, y, z_top), (r, y, z_top), (r, 0, RIDGE), (-r, 0, RIDGE)], [(0, 0), (LD, 0), (LD, l), (0, l)], field)
    d.face([(r, y, z_bottom), (-r, y, z_bottom), (-r, 0, bottom(0)), (r, 0, bottom(0))],
           [(0, 0), (LD, 0), (LD, l), (0, l)], "roof_inner")
    for x0, x1 in ((-r, 0), (0, r)):              # eaves board in two halves (the field is 36 m long)
        d.face([(x0, y, z_bottom), (x1, y, z_bottom), (x1, y, z_top), (x0, y, z_top)],
               [(0, 0), (G, 0), (G, ROOF), (0, ROOF)], "board")
        d.beam((x0, y + v * 0.015, z_bottom - 0.02), (x1, y + v * 0.015, z_bottom - 0.02), 0.16, 0.03,
               (0, 1, 0), "board", True)
    for u in (1, -1):                             # verge
        p = [(u * G, y, z_bottom), (u * G, 0, bottom(0)), (u * G, 0, RIDGE), (u * G, y, z_top)]
        d.face(p if u * v < 0 else p[::-1], [(0, 0), (l, 0), (l, ROOF), (0, ROOF)][::1 if u * v < 0 else -1], "board")
        d.beam((u * (G + 0.015), y, z_bottom + 0.02), (u * (G + 0.015), 0, bottom(0) + 0.02), 0.22, 0.03,
               (1, 0, 0), "board", True)
d.make_object("Roof")

# ---------------------------------------------------------------- trusses
h = Mesh()
B = 0.16                                          # edge length of the truss timbers
ti = T - WALL
tie_z = 3.52
axes = [DOOR_R - BAY / 2 * i for i in range(0, 9)]
axes = [x for x in axes if abs(x) < L - 1.0]
posts = [DOOR_R - BAY, DOOR_R - 2 * BAY]         # between the doors


def top_chord(y):
    return bottom(y) - 0.12 - B / 2                # below the purlins


for x in axes:
    q = (1, 0, 0)
    h.beam((x, -ti, tie_z), (x, ti, tie_z), B, B, q)
    for v in (-1, 1):
        # the top chord meets the bottom chord at the support
        h.beam((x, v * ti, top_chord(ti)), (x, 0, top_chord(0)), B, B, q)
        for y0, y1 in ((3.0, 3.0), (6.0, 6.0)):
            h.beam((x, v * y0, tie_z), (x, v * y1, top_chord(y1)), 0.10, 0.12, q)
        h.beam((x, v * 0.05, tie_z), (x, v * 3.0, top_chord(3.0)), 0.10, 0.10, q)
        h.beam((x, v * 3.0, tie_z), (x, v * 6.0, top_chord(6.0)), 0.10, 0.10, q)
    h.beam((x, 0, tie_z), (x, 0, top_chord(0)), 0.12, 0.14, q)
    h.beam((x, ti - POST / 2, 0), (x, ti - POST / 2, tie_z), POST, POST, q)
    h.beam((x, ti - 0.15, 2.4), (x, ti - 1.25, tie_z), 0.10, 0.10, q)
    if min(abs(x - s) for s in posts) < 0.01 or not DOOR_L < x < DOOR_R - 0.01:
        h.beam((x, -ti + POST / 2, 0), (x, -ti + POST / 2, tie_z), POST, POST, q)
for y in (-6.0, -3.0, 0, 3.0, 6.0):               # purlins
    z = bottom(y) - 0.06
    h.beam((-L + WALL, y, z), (0, y, z), 0.12, 0.10, (0, 1, 0))
    h.beam((0, y, z), (L - WALL, y, z), 0.12, 0.10, (0, 1, 0))
h.make_object("Trusses")

# ---------------------------------------------------------------- floor with apron
b = Mesh()
bx, by0, by1 = L + 0.15, -T - APRON, T - WALL
for x, y0, y1 in ((bx, by0, -T), (L - WALL / 2, -T, by1)):   # apron, hangar floor
    b.face([(-x, y0, FLOOR), (x, y0, FLOOR), (x, y1, FLOOR), (-x, y1, FLOOR)],
           [(bx - x, y0 - by0), (bx + x, y0 - by0), (bx + x, y1 - by0), (bx - x, y1 - by0)], "floor")
for s in (-1, 0):
    b.face([(s * bx, by0, 0), (s * bx + bx, by0, 0), (s * bx + bx, by0, FLOOR), (s * bx, by0, FLOOR)],
           [(0, 0), (bx, 0), (bx, FLOOR), (0, FLOOR)], "wood")
for s in (-1, 1):
    p = [(s * bx, by0, 0), (s * bx, -T, 0), (s * bx, -T, FLOOR), (s * bx, by0, FLOOR)]
    b.face(p[::s], [(0, 0), (APRON, 0), (APRON, FLOOR), (0, FLOOR)][::s], "wood")
b.make_object("Floor")

# ---------------------------------------------------------------- rails and doors
e = Mesh()
sx0, sx1 = DOOR_L - BAY, DOOR_R + 0.05
for i in range(3):
    y = -T - 0.10 - TRACK * i
    xm = (sx0 + sx1) / 2                          # two pieces, the field in the atlas is 36 m long
    for x0, x1 in ((sx0, xm), (xm, sx1)):
        e.beam((x0, y, DOOR_H + 0.05), (x1, y, DOOR_H + 0.05), 0.07, 0.05, (0, 1, 0), "iron", True)
for x in [sx0 + 0.1 + (sx1 - sx0 - 0.2) / 8 * i for i in range(9)]:   # hooks on the wall
    e.beam((x, -T, DOOR_H + 0.115), (x, -T - 0.10 - 2 * TRACK - 0.03, DOOR_H + 0.115), 0.06, 0.05,
           (1, 0, 0), "iron", True)
e.make_object("Rails")

for i in range(3):
    t = Mesh()
    f, k, u0 = BAY / 2, DOOR_THICKNESS / 2, FLOOR + 0.02
    xm = DOOR_L + BAY * (i + 0.5)
    a0 = DOOR_L + L + BAY * i
    t.face([(-f, -k, u0), (f, -k, u0), (f, -k, DOOR_H), (-f, -k, DOOR_H)],
           [(a0, u0), (a0 + BAY, u0), (a0 + BAY, DOOR_H), (a0, DOOR_H)], "front")
    t.face([(f, k, u0), (-f, k, u0), (-f, k, DOOR_H), (f, k, DOOR_H)],
           [(0, u0), (BAY, u0), (BAY, DOOR_H), (0, DOOR_H)], "door_inner")
    t.beam((-f, 0, u0 + 0.05), (f, 0, u0 + 0.05), 0.0999, DOOR_THICKNESS - 0.002, (0, 1, 0), "board")
    t.beam((-f, 0, DOOR_H - 0.05), (f, 0, DOOR_H - 0.05), 0.0999, DOOR_THICKNESS - 0.002, (0, 1, 0), "board")
    for s in (-1, 1):
        p = [(s * f, -k, u0), (s * f, k, u0), (s * f, k, DOOR_H), (s * f, -k, DOOR_H)]
        t.face(p[::s], [(0, 0), (0, DOOR_THICKNESS), (3.3, DOOR_THICKNESS), (3.3, 0)][::s], "board")
    o = t.make_object(f"Door_{i + 1}")
    o.location = (xm, -T - 0.10 - TRACK * i, 0)
    shift = -BAY * (i + 1)                         # open: all three stacked in front of the left wall
    k = o.driver_add("location", 0).driver
    var = k.variables.new()
    var.name = "w"
    var.targets[0].id = root
    var.targets[0].data_path = '["Doors_open"]'
    k.expression = f"{xm:.6f} + w * {shift:.6f}"

bpy.context.view_layer.update()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, "hangar.blend"), relative_remap=False)
count = 0
for o in collection.objects:
    if o.type == "MESH":
        o.data.calc_loop_triangles()
        n = len(o.data.loop_triangles)
        count += n
        print(f"  {o.name:14} {n:5} triangles")
print(f"Hangar built: {count} triangles")
