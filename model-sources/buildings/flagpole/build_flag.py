"""Builds the flagpole for Red Baron Native: flag.blend.

Usage (once before: python paint_textures.py):
    blender.exe --background --python-exit-code 1 --python build_flag.py

Two versions with the same geometry, each below its own empty object: "Side_0" (German, at the origin) and "Side_1"
(British, SIDE_GAP to the right). Objects per version: Mound, Pole (with truck, collar, cleat and halyard), Flag.
"""
import math
import os
import sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from dimensions import (ATLAS, CLEAT_Z, DROOP, FLAG_H, FLAG_L, FLAG_TOP, MOUND_H, MOUND_HALF, MOUND_TOP_HALF,
                        POLE_SIDES, POLE_TOP, SIDE_GAP, SLANT, TRUCK_R, WAVE, WAVE_A, pole_radius, uv)

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.unit_settings.system = "METRIC"
collection = bpy.data.collections.new("Flagpole")
sc.collection.children.link(collection)


def material():
    m = bpy.data.materials.new("Flagpole")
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
    tree.links.new(image("flag_color.png", True).outputs["Color"], bsdf.inputs["Base Color"])
    orm = tree.nodes.new("ShaderNodeSeparateColor")
    tree.links.new(image("flag_orm.png", False).outputs["Color"], orm.inputs["Color"])
    tree.links.new(orm.outputs["Green"], bsdf.inputs["Roughness"])
    tree.links.new(orm.outputs["Blue"], bsdf.inputs["Metallic"])
    nm = tree.nodes.new("ShaderNodeNormalMap")
    tree.links.new(image("flag_normal.png", False).outputs["Color"], nm.inputs["Color"])
    tree.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return m


MATERIAL = material()


class Mesh:
    """Collects polygons with their atlas position; corners counterclockwise seen from outside."""

    def __init__(self):
        self.p, self.f, self.uv = [], [], []

    def face(self, points, spots, field):
        i = len(self.p)
        self.p += [Vector(p) for p in points]
        self.f.append(range(i, i + len(points)))
        self.uv += [uv(field, *q) for q in spots]

    def beam(self, a, b, depth, width, facing, field="wood", ends=True):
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
            w, k = (q - p).length, 0.13 * i
            self.face([a + q, a + p, b + p, b + q], [(0, k + w), (0, k), (r.length, k), (r.length, k + w)], field)
        if ends:
            for m, z in ((a, corners), (b, corners[::-1])):
                self.face([m + e for e in z], [(0, 0), (0.1, 0), (0.1, 0.1), (0, 0.1)], field)

    def rope(self, a, b, radius=0.008):
        """Three-sided thin line."""
        a, b = Vector(a), Vector(b)
        axis = (b - a).normalized()
        e1 = axis.cross(Vector((0, 0, 1)) if abs(axis.z) < 0.9 else Vector((1, 0, 0))).normalized()
        e2 = axis.cross(e1)
        ring = [(e1 * math.cos(w) + e2 * math.sin(w)) * radius for w in (0, 2.0944, 4.1888)]
        l = min((b - a).length, ATLAS["rope"][2] - 0.05)   # a long halyard gets its twist stretched to fit the field
        for i in range(3):
            p, q = ring[i], ring[(i + 1) % 3]
            self.face([a + p, a + q, b + q, b + p], [(0, 0.03 * i), (0, 0.03 * i + 0.03), (l, 0.03 * i + 0.03),
                                                       (l, 0.03 * i)], "rope")

    def make_object(self, name, parent, smooth=False):
        me = bpy.data.meshes.new(name)
        me.from_pydata([tuple(p) for p in self.p], [], self.f)
        uv_layer = me.uv_layers.new(name="UVMap")
        uv_layer.data.foreach_set("uv", [w for q in self.uv for w in q])
        me.materials.append(MATERIAL)
        me.validate()
        if smooth:                                    # cloth: shared corners, soft normals over the folds
            import bmesh
            bm = bmesh.new()
            bm.from_mesh(me)
            bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
            bm.to_mesh(me)
            bm.free()
            me.shade_smooth()
        o = bpy.data.objects.new(f"{name}_{parent.name[-1]}", me)
        collection.objects.link(o)
        o.parent = parent
        return o


def mound(m, field):
    """Stump of stacked turf with slightly bulging sides and a flat top."""
    rows = 4
    for k in range(4):
        w = k * math.pi / 2
        c, s = math.cos(w), math.sin(w)

        def at(a, h):
            """a across the face (-1..1 of its half width), h = 0..1 up the face."""
            half = MOUND_HALF + (MOUND_TOP_HALF - MOUND_HALF) * h
            out = half + 0.10 * math.sin(math.pi * h) * (1 - a * a)   # bulge, none at the edges
            x, y = out, a * half
            return (x * c - y * s, x * s + y * c, MOUND_H * h)
        cols = 4
        for r in range(rows):
            h0, h1 = r / rows, (r + 1) / rows
            for q in range(cols):
                a0, a1 = -1 + 2 * q / cols, -1 + 2 * (q + 1) / cols
                # face looks toward +x before the rotation: corners counterclockwise seen from there
                corners = ((a0, h0), (a1, h0), (a1, h1), (a0, h1))
                spots = []
                for (a, h) in corners:
                    half = MOUND_HALF + (MOUND_TOP_HALF - MOUND_HALF) * h
                    spots.append((MOUND_HALF + a * half, h * SLANT))
                m.face([at(a, h) for a, h in corners], spots, field)
    t = MOUND_TOP_HALF
    m.face([(-t, -t, MOUND_H), (t, -t, MOUND_H), (t, t, MOUND_H), (-t, t, MOUND_H)],
           [(MOUND_HALF - t, SLANT), (MOUND_HALF + t, SLANT), (MOUND_HALF + t, SLANT + 2 * t),
            (MOUND_HALF - t, SLANT + 2 * t)], field)


def pole(m):
    """Tapered octagonal pole in two pieces (the field is 5.6 m long), truck, collar, cleat."""
    z0, z1 = MOUND_H - 0.25, POLE_TOP
    cuts = [z0, (z0 + z1) / 2, z1]
    for zi in range(2):
        za, zb = cuts[zi], cuts[zi + 1]
        ra, rb = pole_radius(za), pole_radius(zb)
        v = 0.0
        for i in range(POLE_SIDES):
            w0, w1 = 2 * math.pi * i / POLE_SIDES, 2 * math.pi * (i + 1) / POLE_SIDES
            pa0, pa1 = (ra * math.cos(w0), ra * math.sin(w0)), (ra * math.cos(w1), ra * math.sin(w1))
            pb0, pb1 = (rb * math.cos(w0), rb * math.sin(w0)), (rb * math.cos(w1), rb * math.sin(w1))
            wd = 2 * ra * math.sin(math.pi / POLE_SIDES)
            m.face([(*pa0, za), (*pa1, za), (*pb1, zb), (*pb0, zb)],
                   [(0, v), (0, v + wd), (zb - za, v + wd), (zb - za, v)], "pole")
            v += wd
    # top of the pole and truck: a small ball of eight by four faces
    rows = 4
    zc = POLE_TOP + TRUCK_R * 0.8
    for j in range(rows):
        t0, t1 = -math.pi / 2 + math.pi * j / rows, -math.pi / 2 + math.pi * (j + 1) / rows
        for i in range(POLE_SIDES):
            w0, w1 = 2 * math.pi * i / POLE_SIDES, 2 * math.pi * (i + 1) / POLE_SIDES

            def ball(t, w):
                return (TRUCK_R * math.cos(t) * math.cos(w), TRUCK_R * math.cos(t) * math.sin(w),
                        zc + TRUCK_R * math.sin(t))
            q = [ball(t0, w0), ball(t0, w1), ball(t1, w1), ball(t1, w0)]
            if j == 0:
                q = [q[0], q[2], q[3]]
            elif j == rows - 1:
                q = [q[0], q[1], q[2]]
            m.face(q, [(0.05 * k, 0.05 * (k % 2)) for k in range(len(q))], "metal")
    # wooden collar on the mound, wedges the pole
    c, z = 0.20, MOUND_H + 0.07
    for k in range(4):
        w = k * math.pi / 2
        d = (math.cos(w), math.sin(w))
        e = (-d[1], d[0])
        a = (d[0] * c + e[0] * (c + 0.07), d[1] * c + e[1] * (c + 0.07), z)
        b = (d[0] * c - e[0] * (c + 0.07), d[1] * c - e[1] * (c + 0.07), z)
        m.beam(a, b, 0.14, 0.12, (d[0], d[1], 0))
    # cleat on the side away from the flag
    r = pole_radius(CLEAT_Z)
    m.beam((-r - 0.025, -0.11, CLEAT_Z), (-r - 0.025, 0.11, CLEAT_Z), 0.05, 0.035, (-1, 0, 0), "metal")


def flag_points(side):
    """Cloth: grid of points (s along the fly, t down from the upper edge)."""
    h = FLAG_H[side]
    ns, nt = 14, 6
    x0 = pole_radius(FLAG_TOP) + 0.03
    slope = math.tan(math.radians(DROOP))
    grid = []
    for j in range(nt + 1):
        t = h * j / nt
        row = []
        for i in range(ns + 1):
            s = FLAG_L * i / ns
            f = s / FLAG_L
            phase = 2 * math.pi * s / WAVE - 0.9 * t / h
            y = WAVE_A * f ** 1.3 * math.sin(phase)
            x = x0 + s * (1 - 0.06 * f)                 # folds take up length
            z = FLAG_TOP - t - s * slope - 0.12 * f * f * (t / h)
            row.append(((x, y, z), (s, h - t)))
        grid.append(row)
    return grid


def flag(m, side):
    grid = flag_points(side)
    field = f"flag_{side}"
    for j in range(len(grid) - 1):
        for i in range(len(grid[0]) - 1):
            a, b, c, d = grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]
            # front looks toward -Y: seen from there s runs to the right, t down
            for tri in ((d, c, b), (d, b, a)):
                m.face([p for p, _ in tri], [q for _, q in tri], field)
            # back side, slightly behind, the same picture seen through the cloth
            back = [((p[0], p[1] + 0.004, p[2]), q) for p, q in (a, b, c, d)]
            a2, b2, c2, d2 = back
            for tri in ((b2, c2, d2), (a2, b2, d2)):     # the same diagonal as in front
                m.face([p for p, _ in tri], [q for _, q in tri], field)


def halyard(m, side):
    grid = flag_points(side)
    x = pole_radius(FLAG_TOP) + 0.015
    top, bottom = grid[0][0][0], grid[-1][0][0]
    m.rope((x, 0, POLE_TOP - 0.02), top)
    m.rope(bottom, (-pole_radius(CLEAT_Z) - 0.04, 0.09, CLEAT_Z))
    m.rope((-pole_radius(POLE_TOP) - 0.01, 0, POLE_TOP - 0.02), (-pole_radius(CLEAT_Z) - 0.04, -0.09, CLEAT_Z))


for side in (0, 1):
    root = bpy.data.objects.new(f"Side_{side}", None)
    root.location = (SIDE_GAP * side, 0, 0)
    collection.objects.link(root)
    mo, po, fl = Mesh(), Mesh(), Mesh()
    mound(mo, f"mound_{side}")
    pole(po)
    halyard(po, side)
    flag(fl, side)
    mo.make_object("Mound", root)
    po.make_object("Pole", root)
    fl.make_object("Flag", root, smooth=True)

bpy.context.view_layer.update()
bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, "flag.blend"), relative_remap=False)
for side in (0, 1):
    count = 0
    for o in collection.objects:
        if o.type == "MESH" and o.parent.name == f"Side_{side}":
            o.data.calc_loop_triangles()
            n = len(o.data.loop_triangles)
            count += n
            print(f"  {o.name:10} {n:5} triangles")
    print(f"Side {side}: {count} triangles")
