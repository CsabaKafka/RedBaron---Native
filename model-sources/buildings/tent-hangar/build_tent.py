"""Builds the tent hangar for Red Baron Native: tent.blend.

Usage (once before: python paint_textures.py):
    blender.exe --background --python-exit-code 1 --python build_tent.py

Separate objects: Canvas (roof, walls, gables, valances, with inner side), Frame (timber structure),
Ropes (guy ropes and stakes), Curtains (the two gathered door curtains).
"""
import math
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from dimensions import (BAY, BAYS, COLLAR_Z, D, DOOR_H, EAVE_X, FRAME_IN, HEM_X, OPEN_X, RIDGE, ROPE_OUT, SAG_ROOF,
                        SAG_WALL, SL, SLOPE, TIMBER, W, WALL_H, WL, opening_top, roof, uv)

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.unit_settings.system = "METRIC"
collection = bpy.data.collections.new("Tent")
sc.collection.children.link(collection)
root = bpy.data.objects.new("Tent", None)
collection.objects.link(root)


def material():
    m = bpy.data.materials.new("Tent")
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
    tree.links.new(image("tent_color.png", True).outputs["Color"], bsdf.inputs["Base Color"])
    orm = tree.nodes.new("ShaderNodeSeparateColor")
    tree.links.new(image("tent_orm.png", False).outputs["Color"], orm.inputs["Color"])
    tree.links.new(orm.outputs["Green"], bsdf.inputs["Roughness"])
    tree.links.new(orm.outputs["Blue"], bsdf.inputs["Metallic"])
    nm = tree.nodes.new("ShaderNodeNormalMap")
    tree.links.new(image("tent_normal.png", False).outputs["Color"], nm.inputs["Color"])
    tree.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return m


TENT_MATERIAL = material()
INNER = 0.015                     # the inner side of the canvas lies this far inside


def newell(points):
    n = Vector((0, 0, 0))
    for i, p in enumerate(points):
        q = points[(i + 1) % len(points)]
        n += Vector(((p.y - q.y) * (p.z + q.z), (p.z - q.z) * (p.x + q.x), (p.x - q.x) * (p.y + q.y)))
    return n.normalized()


class Mesh:
    """Collects polygons with their atlas position."""

    def __init__(self):
        self.p, self.f, self.uv = [], [], []

    def face(self, points, spots, field, outward=None, inner=False):
        """outward: direction the front side must face; inner: add the inner side of the canvas."""
        points = [Vector(p) for p in points]
        n = newell(points)
        if outward is not None and n.dot(Vector(outward)) < 0:
            points, spots, n = points[::-1], spots[::-1], -n
        i = len(self.p)
        self.p += points
        self.f.append(range(i, i + len(points)))
        self.uv += [uv(field, *q) for q in spots]
        if inner:
            i = len(self.p)
            self.p += [p - n * INNER for p in points[::-1]]
            self.f.append(range(i, i + len(points)))
            self.uv += [uv(field, *q) for q in spots[::-1]]

    def beam(self, a, b, height, width, side, field="wood", ends=False):
        """Rectangular bar from a to b; side = direction of the width."""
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
                self.face([m + e for e in z], [(0, 0), (.1, 0), (.1, .1), (0, .1)], field)

    def rope(self, a, b, radius=0.014):
        """Three-sided rope from a to b."""
        a, b = Vector(a), Vector(b)
        r = (b - a).normalized()
        s = r.cross(Vector((0, 0, 1)))
        s = (s if s.length > 1e-3 else r.cross(Vector((1, 0, 0)))).normalized()
        t = r.cross(s)
        ring = [(s * math.cos(k * 2.0944) + t * math.sin(k * 2.0944)) * radius for k in range(3)]
        l = (b - a).length
        for k in range(3):
            p, q = ring[k], ring[(k + 1) % 3]
            self.face([a + p, a + q, b + q, b + p], [(0, 0), (0, 0.1), (l, 0.1), (l, 0)], "rope", outward=p + q)

    def make_object(self, name):
        me = bpy.data.meshes.new(name)
        me.from_pydata([tuple(p) for p in self.p], [], self.f)
        uv_layer = me.uv_layers.new(name="UVMap")
        uv_layer.data.foreach_set("uv", [w for q in self.uv for w in q])
        me.materials.append(TENT_MATERIAL)
        me.validate()
        o = bpy.data.objects.new(name, me)
        collection.objects.link(o)
        o.parent = root
        return o


def sheet(m, point, field, outward, nu, nv, inner=True):
    """Grid of cells; point(s, t) gives the position and the atlas spot for s, t in 0..1.

    The sagging cells are not flat, so every cell is split into two triangles: outer and inner side then share the
    same diagonal and the inner side cannot show through the outer one.
    """
    for i in range(nu):
        for j in range(nv):
            c = [point(s / nu, t / nv) for s, t in ((i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1))]
            for tri in ((0, 1, 2), (0, 2, 3)):
                m.face([c[k][0] for k in tri], [c[k][1] for k in tri], field, outward, inner)


def bay_sag(s):
    """0 at every frame, 1 in the middle between two frames; s = 0..1 over the whole depth."""
    return math.sin(math.pi * ((s * BAYS) % 1.0))


# ---------------------------------------------------------------- canvas
c = Mesh()
PER_BAY = 4
for v in (-1, 1):                                  # v = -1 left (-X), +1 right
    out_roof = Vector((v * SLOPE, 0, 1)).normalized()
    out_wall = Vector((v * WALL_H, 0, W - EAVE_X)).normalized()

    def roof_point(s, t, v=v, n=out_roof):
        y = -D + 2 * D * s
        p = Vector((v * EAVE_X * (1 - t), y, WALL_H + (RIDGE - WALL_H) * t))
        p -= n * SAG_ROOF * bay_sag(s) * math.sin(math.pi * t)
        return p, ((D + v * y), t * SL)

    def wall_point(s, t, v=v, n=out_wall):
        y = -D + 2 * D * s
        p = Vector((v * (W - (W - EAVE_X) * t), y, WALL_H * t))
        p -= n * SAG_WALL * bay_sag(s) * math.sin(math.pi * t)
        return p, ((D + v * y), t * WL)

    # cut edges of roof and wall at both gables: close the gap between outer and inner side
    for e in (-1, 1):
        for a, b, n, field in (((v * EAVE_X, WALL_H), (0, RIDGE), out_roof, "roof_l" if v < 0 else "roof_r"),
                               ((v * W, 0), (v * EAVE_X, WALL_H), out_wall, "wall_l" if v < 0 else "wall_r")):
            p0, p1 = Vector((a[0], e * D, a[1])), Vector((b[0], e * D, b[1]))
            l = (p1 - p0).length
            c.face([p0, p1, p1 - n * INNER, p0 - n * INNER], [(0, 0), (0, l), (0.01, l), (0.01, 0)], field, (0, e, 0))

    side = "l" if v < 0 else "r"
    sheet(c, roof_point, "roof_" + side, out_roof, BAYS * PER_BAY, 5)
    sheet(c, wall_point, "wall_" + side, out_wall, BAYS * PER_BAY, 2)
    # valance hanging from the eaves, one piece per bay
    xt, xb = v * EAVE_X, v * (EAVE_X + 0.14)     # sewn to the roof edge, hanging clear of the wall
    for i in range(BAYS):
        y0, y1 = -D + i * BAY, -D + (i + 1) * BAY
        c.face([(xb, y0, WALL_H - 0.25), (xb, y1, WALL_H - 0.25), (xt, y1, WALL_H), (xt, y0, WALL_H)],
               [(D + v * y0, 0), (D + v * y1, 0), (D + v * y1, 0.27), (D + v * y0, 0.27)], "valance", (v, 0, 0),
               True)
        k = Vector((v * 0.25, 0, 0.14)).normalized() * INNER      # hem: closes the edge between both sides
        p0, p1 = Vector((xb, y0, WALL_H - 0.25)), Vector((xb, y1, WALL_H - 0.25))
        c.face([p0, p1, p1 - k, p0 - k], [(D + v * y0, 0), (D + v * y1, 0), (D + v * y1, 0.01), (D + v * y0, 0.01)],
               "valance", (v * 0.5, 0, -1))

# front gable around the opening (no sag: the front frame carries it)
xs = [-OPEN_X, -5.5, -4.7, -3.9, -HEM_X, -2.3, -1.55, -0.78, 0.0]
xs = xs + [-x for x in reversed(xs[:-1])]
for v in (-1, 1):
    c.face([(v * W, -D, 0), (v * OPEN_X, -D, 0), (v * OPEN_X, -D, opening_top(OPEN_X)),
            (v * OPEN_X, -D, roof(OPEN_X)), (v * EAVE_X, -D, WALL_H)],
           [(W + v * W, 0), (W + v * OPEN_X, 0), (W + v * OPEN_X, opening_top(OPEN_X)),
            (W + v * OPEN_X, roof(OPEN_X)), (W + v * EAVE_X, WALL_H)], "gable_front", (0, -1, 0), True)
for x0, x1 in zip(xs, xs[1:]):
    c.face([(x0, -D, opening_top(x0)), (x1, -D, opening_top(x1)), (x1, -D, roof(x1)), (x0, -D, roof(x0))],
           [(W + x0, opening_top(x0)), (W + x1, opening_top(x1)), (W + x1, roof(x1)), (W + x0, roof(x0))],
           "gable_front", (0, -1, 0), True)
# rear gable, closed
c.face([(W, D, 0), (-W, D, 0), (-EAVE_X, D, WALL_H), (0, D, RIDGE), (EAVE_X, D, WALL_H)],
       [(0, 0), (2 * W, 0), (W + EAVE_X, WALL_H), (W, RIDGE), (W - EAVE_X, WALL_H)], "gable_back", (0, 1, 0), True)
c.make_object("Canvas")

# ---------------------------------------------------------------- timber frame
h = Mesh()
PX = EAVE_X - 0.12                                 # posts stand inside the wall canvas
UNDER = 0.10                                       # rafters: center line below the canvas
frames = [-D + FRAME_IN] + [-D + i * BAY for i in range(1, BAYS)] + [D - FRAME_IN]
for i, y in enumerate(frames):
    q = (0, 1, 0)
    for v in (-1, 1):
        h.beam((v * PX, y, 0), (v * PX, y, WALL_H - 0.08), TIMBER, TIMBER, q)
        h.beam((v * PX, y, roof(PX) - UNDER), (0, y, RIDGE - UNDER), TIMBER, TIMBER, q)       # rafter
        h.beam((v * PX, y, WALL_H - 0.75), (v * (PX - 0.6), y, roof(PX - 0.6) - UNDER - 0.05), 0.08, 0.08, q)
    z = DOOR_H + 0.10 if i == 0 else COLLAR_Z      # in front the lintel carries the hem
    xc = (RIDGE - UNDER - z) / SLOPE
    h.beam((-xc, y, z), (xc, y, z), 0.10, 0.10, q)
for k in range(len(frames) - 1):                   # wall plates and ridge beam, one piece per bay
    y0, y1 = frames[k], frames[k + 1]
    for v in (-1, 1):
        h.beam((v * PX, y0, WALL_H - 0.08 + TIMBER / 2), (v * PX, y1, WALL_H - 0.08 + TIMBER / 2), TIMBER, TIMBER,
               (1, 0, 0))
    h.beam((0, y0, RIDGE - UNDER - 0.04), (0, y1, RIDGE - UNDER - 0.04), 0.14, 0.10, (1, 0, 0))
h.make_object("Frame")

# ---------------------------------------------------------------- guy ropes and stakes
r = Mesh()


def stake(x, y, lean):
    """Wooden stake, its head 0.30 m above the ground, leaning away from the tent."""
    top = Vector((x, y, 0.30))
    r.beam(top, top + Vector((lean[0] * 0.10, lean[1] * 0.10, -0.40)), 0.05, 0.05, (lean[1], -lean[0], 0),
           ends=True)
    return top + Vector((0, 0, -0.04))


for v in (-1, 1):
    for k in range(2 * BAYS + 1):
        y = -D + k * BAY / 2
        dy = -1.0 if k == 0 else 1.0 if k == 2 * BAYS else 0.0   # corner ropes run diagonally
        foot = stake(v * (W + ROPE_OUT), y + dy, (v, dy * 0.5))
        r.rope((v * (EAVE_X + 0.05), y, WALL_H + 0.01), foot)
foot = stake(0, D + 3.6, (0, 1))
r.rope((0, D + 0.03, RIDGE - 0.02), foot)
r.make_object("Ropes")

# ---------------------------------------------------------------- gathered door curtains
g = Mesh()
LEVELS = [(0.0, 0.20), (1.0, 0.24), (opening_top(OPEN_X) + 0.06, 0.12)]   # height, radius
for v in (-1, 1):
    cx, cy = v * (OPEN_X + 0.30), -D - 0.26
    ring = []
    for z, rad in LEVELS:
        ring.append([Vector((cx + math.cos(a) * rad * f, cy + math.sin(a) * rad * f, z))
                     for a, f in ((k * math.pi / 4, 1.0 if k % 2 == 0 else 0.72) for k in range(8))])
    for j in range(len(ring) - 1):
        for k in range(8):
            p = [ring[j][k], ring[j][(k + 1) % 8], ring[j + 1][(k + 1) % 8], ring[j + 1][k]]
            mid = (p[0] + p[1]) / 2 - Vector((cx, cy, p[0].z))
            g.face(p, [(k * 0.2, LEVELS[j][0]), ((k + 1) * 0.2, LEVELS[j][0]), ((k + 1) * 0.2, LEVELS[j + 1][0]),
                       (k * 0.2, LEVELS[j + 1][0])], "curtain", mid)
    g.face(ring[-1], [(0.8 + 0.1 * math.cos(k * math.pi / 4), 2.1 + 0.08 * math.sin(k * math.pi / 4))
                      for k in range(8)], "curtain", (0, 0, 1))
g.make_object("Curtains")

bpy.context.view_layer.update()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, "tent.blend"), relative_remap=False)
count = 0
for o in collection.objects:
    if o.type == "MESH":
        o.data.calc_loop_triangles()
        n = len(o.data.loop_triangles)
        count += n
        print(f"  {o.name:14} {n:5} triangles")
print(f"Tent built: {count} triangles, ridge {RIDGE:.2f} m, hem {DOOR_H:.2f} m, HEM_X {HEM_X:.2f} m")
