"""Fokker E.III - exterior and cockpit model with UVs, fabric covering and markings.

Usage:   python paint_covering.py       (only after changing a texture)
         python paint_parts.py          (likewise)
         python paint_cockpit.py        (likewise)
         blender.exe --background --python build_fokker_e3.py

Coordinates (meters, 1:1):
    -Y = direction of flight (nose), +X = left wing (as seen by the pilot), +Z = up
    Origin = propeller axis at the station of the wing leading edge

Controls: the empty object "Fokker_E3" carries the properties Warp, Elevator and
Rudder (-1..1). Drivers use them to move the wing, the control surfaces and every
wire attached to them, plus the stick and rudder bar in the cockpit. Rotor (Y) and
wheels (local X axis) are rotated directly.

All tables below are pixels of the drawing "Fokker-E.III_.png" (line centers), so
every value can be checked against it.
"""
import math
import os
import sys

import bmesh
import bpy
from mathutils import Euler, Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import atlas  # noqa: E402
from atlas import DIAL_FACE, COCKPIT, NEEDLES  # noqa: E402
import propeller_shape as pf  # noqa: E402
from propeller_shape import smoothed  # noqa: E402

# ---------------------------------------------------------------- Parameters
PX_PER_M = 330.0  # scale of the drawing: 2376 px = 7.20 m
SPAN = 9.85       # taken from the drawing, see MEASUREMENTS.md
CHORD = 1.80
SIDE_X0 = 767.5  # wing leading edge in the side view
PLAN_X0 = 759.5  # same place in the plan view (8 px offset)


def y_side(x):
    return (x - SIDE_X0) / PX_PER_M


def z_side(x, y):
    """Height above the propeller axis; the scan is rotated by 0.1 degrees."""
    return (1613.5 + 0.00175 * (x - 560) - y) / PX_PER_M


def y_plan(x):
    return (x - PLAN_X0) / PX_PER_M


def interp(x, tab):
    if x <= tab[0][0]:
        return tab[0][1]
    for (x0, v0), (x1, v1) in zip(tab, tab[1:]):
        if x <= x1:
            return v0 + (v1 - v0) * (x - x0) / (x1 - x0)
    return tab[-1][1]


# ---------------------------------------------------------------- Measured tables
# Side view: x -> y
FUSELAGE_TOP = [(690, 1487), (1300, 1486.5), (1400, 1487.5), (1475, 1490.5),
                (1550, 1492), (1650, 1498.5), (1715, 1503), (1800, 1509),
                (1900, 1517.5), (2000, 1526.5), (2100, 1535), (2200, 1546),
                (2300, 1558.5), (2400, 1572), (2500, 1586.5), (2540, 1593.5),
                (2620, 1605), (2648, 1609)]
FUSELAGE_BOTTOM = [(690, 1695), (700, 1698), (720, 1716), (740, 1727.5),
                   (760, 1736), (780, 1742.5), (800, 1746.5), (830, 1750),
                   (860, 1752), (1100, 1753.5), (1200, 1753.5), (1300, 1752),
                   (1400, 1747.5), (1475, 1744), (1550, 1739.5), (1650, 1733),
                   (1715, 1728), (1800, 1721.5), (1900, 1714.5), (2000, 1706),
                   (2100, 1697), (2200, 1687.5), (2300, 1677), (2400, 1666),
                   (2500, 1654), (2540, 1647.5), (2580, 1642), (2620, 1635),
                   (2648, 1631)]
# Fuselage spine ahead of the cockpit: 1 = full arc (section AA), 0 = flat
SPINE = [(690, 1.0), (965, 1.0), (980, 0.72), (1000, 0.3), (1020, 0.08),
         (1035, 0.0)]
# Plan view: x (converted to the side view) -> half box width
FUSELAGE_WIDTH = [(690, 115), (1008, 115), (1240, 111.5), (1310, 111),
                  (1410, 110), (1610, 105), (1810, 99.5), (2010, 95),
                  (2210, 89), (2410, 84), (2510, 82), (2550, 80), (2648, 79)]
RADIUS_AA = 174.0
# Side fairing behind the cowling: height above axis -> rear end x
CHEEK_END = [(-46, 855), (-31, 851), (-6, 842), (23, 826), (57, 802),
             (83, 780), (113, 745), (127, 715)]
# ... and its lower edge: x -> height above axis (side view)
CHEEK_BOTTOM = [(690, -81), (700, -81), (720, -79), (760, -75), (800, -67),
                (840, -55), (860, -46)]
# Height rows of the fuselage side (0 = top, 1 = kink row), denser at the bottom
ROWS = [0, 0.09, 0.19, 0.30, 0.42, 0.54, 0.64, 0.72, 0.79, 0.85, 0.90, 0.94,
        0.97, 1]
STATIONS = [690, 700, 710, 720, 730, 740, 750, 760, 770, 780, 790, 800, 815,
            830, 845, 860, 900, 965, 980, 1000, 1020, 1035, 1100, 1210, 1300,
            1400, 1475, 1550, 1650, 1715, 1800, 1900, 2000, 2100, 2200, 2300,
            2400, 2500, 2540, 2580, 2620, 2648]

# Section DD: x, y top, y bottom (outer edges, the 8 px line width is subtracted)
SECTION_DD = [(2374, 4802, 4810), (2380, 4793, 4814), (2385, 4789, 4817),
              (2390, 4787, 4818), (2400, 4785, 4817), (2420, 4779, 4815),
              (2450, 4774, 4812), (2500, 4769, 4809), (2550, 4767, 4807),
              (2600, 4767, 4806), (2650, 4769, 4808), (2700, 4774, 4809),
              (2750, 4781, 4812), (2800, 4788, 4816), (2850, 4794, 4817),
              (2900, 4801, 4819), (2940, 4807, 4820), (2973, 4812, 4820)]
WING_LE_Z = 37.0   # leading edge above axis (px)
WING_TE_Z = -22.0  # trailing edge above axis (px)
TIP_RISE = 10.0    # trailing edge rises toward the tip (front view)
TIP_START = 1320.0
WING_ROOT = 112.0  # just inside the fuselage side wall
FRONT_SPAR = 0.14  # share of the chord, from the wire attachments
# Tip curve, plan view: distance from the center line -> x
_CENTER_Y = 3931.5
TIP_LE = [(_CENTER_Y - y, x) for x, y in
          [(757, 2580), (757.5, 2562), (760, 2546), (770, 2521), (780, 2507),
           (800, 2482), (820, 2464.5), (850, 2445.5), (880, 2433.5),
           (950, 2407), (1050, 2369.5), (1150, 2332.5), (1200, 2313),
           (1220, 2307.5), (1240, 2305)]]
TIP_TE = [(_CENTER_Y - y, x) for x, y in
          [(1353.5, 2440), (1352, 2405), (1345, 2375), (1335, 2355.5),
           (1320, 2337), (1300, 2321), (1280, 2311.5), (1260, 2306.5),
           (1240, 2305)]]

# Tailplane, plan view: x, distance from the center (mean of both sides)
TAILPLANE = [(2560, 81), (2549, 86), (2541, 96), (2537, 112), (2537, 372),
             (2540, 392), (2549, 402), (2562, 409), (2580, 416), (2620, 431.5),
             (2660, 446.5), (2700, 462), (2720, 469.5), (2740, 473.5), (2760, 469.5),
             (2780, 453.5), (2790, 434), (2796, 408), (2797, 380), (2797, 126),
             (2790, 101), (2780, 90), (2760, 74), (2740, 65), (2720, 56),
             (2700, 47), (2681, 38), (2653, 81)]
TAILPLANE_AXIS_X = 2645.0    # cross tube (side view)

# Rudder, side view: angle (degrees, downward in the image) -> radius
FIN_CENTER = (2690, 1560)
FIN = [(0, 149), (10, 150.5), (20, 153), (30, 153), (40, 153.5), (50, 155),
       (60, 156), (70, 157.5), (80, 160.5), (90, 165), (99, 170)]
FIN2 = [(170, 108.5), (180, 130), (190, 149.5), (200, 167), (210, 180),
        (220, 186.5), (230, 187), (240, 183), (250, 178.5), (260, 173.5),
        (270, 169), (280, 165.5), (290, 162), (300, 160), (310, 157),
        (320, 153.5), (330, 150), (340, 149), (350, 148.5)]
FIN_AXIS_X = 2655.0    # center of the front rudder tube (leading edge 2652)

# Landing gear
WHEEL_CENTER = (816, 2003)       # side view
WHEEL_RADIUS = 104.75
WHEEL_TRACK = 336.0               # half track, front view
WHEEL_CAMBER = math.radians(5.4)  # top leaning outward
WHEEL_WIDTH = 26.0


# Attachment points of the rigging (x side view, z above axis)
REAR_APEX = (1113, -357.0)
FRONT_APEX = (806, -358.0)   # hidden by the wheel in the drawing, inferred
PYLON = (868, 291.0)
WIRE_DISTANCE = (641.0, 1191.5)  # from the center, plan view
WIRE_CHORD = (0.141, 0.734)      # front/rear spar, share of the wing chord
WIRE_R = 0.0025                  # radius; thicker later for printing

# Controls: full travel in degrees (assumptions, see MEASUREMENTS.md)
# +1 = roll right / pull elevator / rudder right
TRAVEL = {'Warp': 8.0, 'Elevator': 25.0, 'Rudder': 25.0}

# Cockpit: x and z from the factory photo of the open frame, see MEASUREMENTS.md
STICK = (975.0, -118.0)      # joint on the longitudinal shaft
STICK_HEAD = (989.0, 78.0)   # center of the grip ring
STICK_TRAVEL = (14.0, 11.0)  # degrees lateral / longitudinal at full travel
RUDDER_BAR = (782.0, -72.0)
RUDDER_BAR_TRAVEL = 18.0
CASE_X = (908.0, 935.0)         # cartridge case box and instrument panel
PILOT_EYE = (1130.0, 206.0)


# ---------------------------------------------------------------- Helpers
MATERIAL = {}


def material(name, color, metal=0.0, rough=0.7):
    m = bpy.data.materials.new(name)
    m.diffuse_color = (*color, 1)
    m.metallic, m.roughness = metal, rough
    m.use_nodes = True
    b = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    b.inputs['Base Color'].default_value = (*color, 1)
    b.inputs['Metallic'].default_value = metal
    b.inputs['Roughness'].default_value = rough
    MATERIAL[name] = m


def movement(bm, *names):
    """Prepare a mesh for shape keys; call it before the first point.

    Every control value gets two keys (+ and -) with point offsets.
    """
    for n in names:
        for v in '+-':
            bm.verts.layers.float_vector.new(f'key_{n}{v}')


def displace(bm, first, key, mapping):
    """Move the points from number "first" on to mapping(p) in the shape key."""
    layer = bm.verts.layers.float_vector[f'key_{key}']
    for v in list(bm.verts)[first:]:
        v[layer] = mapping(v.co) - v.co


def add_driver(curve, control, expression):
    d = curve.driver
    d.type = 'SCRIPTED'
    w = d.variables.new()
    w.name = 'w'
    w.targets[0].id = ROOT
    w.targets[0].data_path = f'["{control}"]'
    d.expression = expression


def add_shape_keys(ob):
    me = ob.data
    names = [a.name for a in me.attributes if a.name.startswith('key_')]
    if not names:
        return
    ob.shape_key_add(name='Basis')
    for n in names:
        shift = [Vector(d.vector) for d in me.attributes[n].data]
        k = ob.shape_key_add(name=n[4:])
        for v, p, d in zip(me.vertices, k.data, shift):
            p.co = v.co + d
        add_driver(k.driver_add('value'), n[4:-1],
                   'max(0, w)' if n[-1] == '+' else 'max(0, -w)')
    for n in names:
        me.attributes.remove(me.attributes[n])
    ob.active_shape_key_index = 0


def rotated(p, axis, center, angle):
    m = Vector(center)
    return Matrix.Rotation(math.radians(angle), 3, axis) @ (Vector(p) - m) + m


def make_object(name, bm, mat, pivot=(0, 0, 0), edge=35.0, parent=None,
                lines=None):
    """Create an object from a mesh (world coordinates) with its origin at the pivot.

    Edges above the limit angle "edge" are sharp. With "lines" (sets of rounded
    points) only the edges along these lines are, plus nearly right-angled ones
    like those at end faces.
    """
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.normal_update()
    for f in bm.faces:
        f.smooth = True
    for e in bm.edges:
        e.smooth = len(e.link_faces) == 2 and \
            e.calc_face_angle(math.pi) < math.radians(80 if lines else edge)
    if lines:
        for e in bm.edges:
            k = [tuple(round(c, 4) for c in v.co) for v in e.verts]
            if any(k[0] in l and k[1] in l for l in lines):
                e.smooth = False
    p = Vector(pivot)
    bmesh.ops.translate(bm, verts=bm.verts, vec=-p)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    for m in (mat if isinstance(mat, (list, tuple)) else [mat]):
        me.materials.append(MATERIAL[m])
    ob = bpy.data.objects.new(name, me)
    ob.parent = parent or ROOT
    ob.location = p - (parent.location if parent else Vector())
    bpy.context.collection.objects.link(ob)
    add_shape_keys(ob)
    return ob


def loft(bm, rings, caps=True):
    vs = [[bm.verts.new(p) for p in r] for r in rings]
    n = len(rings[0])
    for a, b in zip(vs, vs[1:]):
        for i in range(n):
            j = (i + 1) % n
            bm.faces.new((a[i], a[j], b[j], b[i]))
    if caps:
        bm.faces.new(vs[0])
        bm.faces.new(vs[-1])


def tube(bm, a, b, r_across, r_along=None, n=10):
    """Strut from a to b; r_along = radius in the direction of flight."""
    a, b = Vector(a), Vector(b)
    r_along = r_along or r_across
    d = (b - a).normalized()
    u = Vector((0, 1, 0)) - d * d.y
    u = u.normalized() if u.length > 0.2 else d.orthogonal().normalized()
    v = d.cross(u)
    w = [2 * math.pi * i / n for i in range(n)]
    loft(bm, [[p + u * r_along * math.cos(t) + v * r_across * math.sin(t)
               for t in w] for p in (a, b)])


def P(q, x, z):
    """Pixel measures (across, along in the side view, height above axis) -> m."""
    return Vector((q / PX_PER_M, y_side(x), z / PX_PER_M))


def zpx(x, y):
    return z_side(x, y) * PX_PER_M


def tube_path(bm, pts, r, n=8, closed=False):
    """Tube along a polyline; r = radius or list of radii."""
    pts = [Vector(p) for p in pts]
    k = len(pts)
    rs = r if isinstance(r, (list, tuple)) else [r] * k
    rings, u = [], None
    for i, p in enumerate(pts):
        a = pts[i - 1] if (i or closed) else p
        b = pts[(i + 1) % k] if (i < k - 1 or closed) else p
        d = (b - a).normalized()
        u = (u - d * u.dot(d)) if u else d.orthogonal()
        u.normalize()
        v = d.cross(u)
        rings.append([p + (u * math.cos(2 * math.pi * j / n)
                           + v * math.sin(2 * math.pi * j / n)) * rs[i]
                      for j in range(n)])
    loft(bm, rings + ([rings[0]] if closed else []), caps=not closed)


def lathe(bm, a, direction, prof, n=16):
    """Solid of revolution: prof = [(distance from a, radius), ...] in meters."""
    a, d = Vector(a), Vector(direction).normalized()
    u = d.orthogonal().normalized()
    v = d.cross(u)
    loft(bm, [[a + d * s + (u * math.cos(2 * math.pi * j / n)
                            + v * math.sin(2 * math.pi * j / n)) * max(r, 4e-4)
               for j in range(n)] for s, r in prof])


def cuboid(bm, q0, q1, x0, x1, z0, z1):
    loft(bm, [[P(q0, x, z0), P(q1, x, z0), P(q1, x, z1), P(q0, x, z1)]
              for x in (x0, x1)])


def inset_outline(pts, d):
    """Move a closed 2D outline inward by d (mitered)."""
    n = len(pts)
    signed_area = sum(pts[i].x * pts[(i + 1) % n].y - pts[(i + 1) % n].x * pts[i].y
                      for i in range(n))
    s = 1 if signed_area > 0 else -1
    out = []
    for i, p in enumerate(pts):
        a, b = (p - pts[i - 1]).normalized(), (pts[(i + 1) % n] - p).normalized()
        na, nb = Vector((-a.y, a.x)) * s, Vector((-b.y, b.x)) * s
        m = na + nb
        out.append(p + m * d / max(m.dot(na), 0.45))
    return out


def plate(bm, outline, place, rim, thickness, inset):
    """Tail surface with a round edge tube (diameter rim).

    outline: 2D points in m; place(u, v, h) puts them into space.
    """
    pts = [Vector(p) for p in outline]
    r = rim / 2
    steps = [(inset * 1.5, thickness / 2), (inset, thickness / 2)]
    steps += [(r * (1 - math.cos(w)), r * math.sin(w))
              for w in [math.pi / 2 * i / 2 for i in (2, 1, 0)]]
    steps += [(d, -h) for d, h in steps[-2::-1]]
    loft(bm, [[place(p.x, p.y, h) for p in inset_outline(pts, d)] for d, h in steps])


# ---------------------------------------------------------------- Fuselage
def fuselage():
    S = PX_PER_M
    bm = bmesh.new()
    rings = []
    sharp = {(n, s): [] for n in ('spine', 'outer', 'inner', 'floor')
             for s in (1, -1)}
    for x in STATIONS:
        zt = z_side(x, interp(x, FUSELAGE_TOP)) * S
        zb = z_side(x, interp(x, FUSELAGE_BOTTOM)) * S
        w = interp(x, FUSELAGE_WIDTH)
        k = interp(x, SPINE)
        half = []
        # Spine: arc from section AA, flattens out behind the cockpit
        for i in range(6):
            q = w * i / 6
            arc = math.sqrt(RADIUS_AA ** 2 - q * q) \
                - math.sqrt(RADIUS_AA ** 2 - w * w)
            half.append((q, zt + arc * k))  # see spine_z()
        # Side: box plus fairing that blends softly into the box.
        # Kink row = lower edge of the fairing, same ratio further back
        zk = interp(x, CHEEK_BOTTOM) if x < 860 else zb + (zt - zb) * 0.348
        for a in ROWS:
            z = zt + (zk - zt) * a
            h = w
            if x < 860:
                u = (x - 690) / (interp(z, CHEEK_END) - 690)
                circle = math.sqrt(max(RADIUS_AA ** 2 - z * z, 0))
                if u < 1 and circle > w:
                    h = w + (circle - w) * (1 - u ** 3) ** 2
            half.append((h, z))
        edge_h = half[-1][0]
        half += [(w, zk + (zb - zk) * i / 4) for i in range(5)]
        for s in (1, -1):
            if x >= 740:
                sharp['spine', s].append((s * w, x, zt))
            if edge_h - w > 0.5:
                sharp['outer', s].append((s * edge_h, x, zk))
                sharp['inner', s].append((s * w, x, zk))
            sharp['floor', s].append((s * w, x, zb))
        # underside
        hb = half[-1][0]
        half += [(hb * 0.5, zb), (0, zb)]
        ring = half + [(-q, z) for q, z in half[-2:0:-1]]
        rings.append([(q / S, y_side(x), z / S) for q, z in ring])
    loft(bm, rings)
    lines = [{tuple(round(c, 4) for c in P(*q)) for q in l}
             for l in sharp.values()]
    ob = make_object('Fuselage', bm, 'Covering', edge=50, lines=lines)

    # Hollow out the interior, then cut the opening (round in front, straight behind)
    bm = bmesh.new()
    loft(bm, [interior(x) for x in (722, 740, 760, 780, 800, 830, 860, 900, 940,
                                    965, 980, 1000, 1020, 1031, 1100, 1210)])
    hollow = make_object('_Interior', bm, 'Interior')
    bm = bmesh.new()
    center_x, front, rear, b = 1068, 966, 1207, 102
    outline = [(b * math.sin(t), center_x - (center_x - front) * math.cos(t))
               for t in [math.pi * i / 16 - math.pi / 2 for i in range(17)]]
    outline += [(b, rear), (-b, rear)]
    loft(bm, [[(q / S, y_side(x), z) for q, x in outline]
              for z in (0.30, 0.75)])
    blade_section = make_object('_Cockpit', bm, 'Interior')
    ob.data.materials.append(MATERIAL['Interior'])
    for tool in (hollow, blade_section):
        mod = ob.modifiers.new(tool.name, 'BOOLEAN')
        mod.operation, mod.object, mod.solver = 'DIFFERENCE', tool, 'EXACT'
        mod.material_mode = 'TRANSFER'
    bpy.context.view_layer.update()
    dg = bpy.context.evaluated_depsgraph_get()
    new = bpy.data.meshes.new_from_object(ob.evaluated_get(dg),
                                          depsgraph=dg)
    ob.modifiers.clear()
    old, ob.data = ob.data, new
    new.name = 'Fuselage'
    for m in ('Cockpit_Fabric', 'Cockpit_Sheet'):
        new.materials.append(MATERIAL[m])
    inner = new.materials.find('Interior')
    # Keep the cut edges of the cockpit opening sharp
    bm = bmesh.new()
    bm.from_mesh(new)
    for e in bm.edges:
        if len({f.material_index for f in e.link_faces}) > 1 or \
                e.calc_face_angle(0) > math.radians(80):
            e.smooth = False
    # Inner wall: sheet metal up to the frame at 1031, fabric behind it
    for f in bm.faces:
        m = f.calc_center_median()
        if f.material_index == inner and m.y > y_side(722.5) and m.z < 0.36 \
                and (abs(f.normal.z) < 0.5 or f.normal.z > 0):
            f.material_index = inner + (1 if m.y > y_side(1031) else 2)
    bm.to_mesh(new)
    bm.free()
    bpy.data.meshes.remove(old)
    for tool in (hollow, blade_section):
        bpy.data.objects.remove(tool)
    return ob


def interior(x):
    """Clear cross-section of the fuselage at x (closed outline, m)."""
    w = interp(x, FUSELAGE_WIDTH) - 4.0       # covers the wing root (WING_ROOT)
    bottom = zpx(x, interp(x, FUSELAGE_BOTTOM)) + 3
    top = [(w * i / 5, spine_z(x, w * i / 5) - 3) for i in range(5, -6, -1)]
    return [P(q, x, z) for q, z in [(-w, bottom), (w, bottom)] + top]


def cowling():
    S = PX_PER_M
    R, r_corner, inner, sheet = 176.0, 32.0, 112.0, 2.0
    front, rear, bottom = 539.0, 696.0, -80.0

    def rim(x):
        """Lower edge of the cowling, rounded up at the front as in the side view."""
        if x >= front + r_corner:
            return bottom
        return bottom + r_corner - math.sqrt(
            max(r_corner ** 2 - (front + r_corner - x) ** 2, 0))

    def arc(r0, offset):
        rr = r_corner - offset
        return [(front + offset + rr * (1 - math.sin(w)),
                 R - offset - rr * (1 - math.cos(w)))
                for w in [math.pi / 2 * i / 6 for i in range(7)]]

    outer = [(rear, R), (694, R), (693, R + 2.5), (683, R + 2.5), (682, R)]
    outer += arc(R, 0)
    # rolled edge of the front opening
    curl = [(front - 1.5, inner + 6), (front - 1.5, inner + 1), (front + 2, inner - 2),
            (front + 6, inner), (front + 6, inner + 4)]
    prof = outer + curl + arc(R, sheet)[::-1] + [(rear, R - sheet)]
    n = 56
    rings = []
    for i in range(n + 1):
        a = -1 + 2 * i / n
        ring = []
        for x, r in prof:
            w = a * math.acos(max(-1, rim(x) / r))
            ring.append((r * math.sin(w) / S, y_side(x), r * math.cos(w) / S))
        rings.append(ring)
    bm = bmesh.new()
    loft(bm, rings)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:                  # inside and cut edges: bare metal
        m = f.calc_center_median()
        radial = f.normal.dot(Vector((m.x, 0, m.z)).normalized())
        f.material_index = 0 if len(f.verts) == 4 and (
            radial > 0.3 or f.normal.y < -0.3) else 1
    return make_object('Cowling', bm, ['Parts', 'Sheet_interior'])


# ---------------------------------------------------------------- Wing
def section():
    """Normalized DD: s -> (camber line, half thickness), share of the chord."""
    x0, x1 = SECTION_DD[0][0], SECTION_DD[-1][0]
    c = x1 - x0
    y0 = sum(SECTION_DD[0][1:]) / 2
    y1 = sum(SECTION_DD[-1][1:]) / 2
    skeleton, thickness = [], []
    for x, o, u in SECTION_DD:
        s = (x - x0) / c
        chord = y0 + (y1 - y0) * s
        skeleton.append((s, (chord - (o + u) / 2) / c))
        thickness.append((s, max(u - o - 8, 1.5) / 2 / c))
    return skeleton, thickness


def wing(side):
    """side: +1 left, -1 right."""
    S = PX_PER_M
    skeleton, thickness = section()
    depth_px = 1353.5 - 757.0
    zv, zh = WING_LE_Z / S, WING_TE_Z / S
    dy = math.sqrt(CHORD ** 2 - (zv - zh) ** 2)
    chord = Vector((0, dy, zh - zv)) / CHORD
    upright = Vector((0, -chord.z, chord.y))
    le = Vector((0, 0, zv))

    d_tip, d_corner = TIP_LE[-1][0], TIP_LE[0][0]
    extra = SPAN / 2 * S - d_tip       # difference goes into the rectangular part only

    # Sections: evenly spaced in the rectangular part (for warping), dense at the tip
    ds = [WING_ROOT + (d_corner - WING_ROOT) * i / 22 for i in range(23)]
    rim = sorted({d for d, _ in TIP_LE[1:-1] + TIP_TE[:-1]})
    for d in rim + [d_tip - 0.15]:
        if d - ds[-1] > 6 or d > d_tip - 1:
            ds.append(d)
    m = 14
    us = [(1 - math.cos(math.pi * i / m)) / 2 for i in range(m + 1)]
    rings = []
    for d in ds:
        s0 = (interp(d, TIP_LE) - 757.0) / depth_px
        s1 = (interp(d, TIP_TE) - 757.0) / depth_px
        x = (d + extra * min(1, (d - WING_ROOT) / (d_corner - WING_ROOT))) / S
        top, bottom = [], []
        for u in us:
            s = s0 + (s1 - s0) * u
            # camber and thickness shrink with the local chord
            m0 = interp(u, skeleton) * (s1 - s0)
            t = interp(u, thickness) * (s1 - s0)
            foot = le + (chord * s + upright * m0) * CHORD
            foot.z += s * TIP_RISE / S * \
                max(0, (d - TIP_START) / (d_tip - TIP_START))
            for surface, vz in ((top, 1), (bottom, -1)):
                p = foot + upright * vz * t * CHORD
                surface.append((side * x, p.y, p.z))
        rings.append(top + bottom[::-1])
    bm = bmesh.new()
    movement(bm, 'Warp')
    loft(bm, rings)
    for v, w in (('+', 1), ('-', -1)):
        displace(bm, 0, 'Warp' + v, lambda p: warped(p, w))
    turn = front_spar()
    turn.x = side * FUSELAGE_WIDTH[0][1] / S
    return make_object('Wing_left' if side > 0 else 'Wing_right',
                       bm, 'Covering', turn, edge=50)


def front_spar():
    """Point on the warping axis (parallel to X)."""
    zv, zh = WING_LE_Z / PX_PER_M, WING_TE_Z / PX_PER_M
    dy = math.sqrt(CHORD ** 2 - (zv - zh) ** 2)
    return Vector((0, dy * FRONT_SPAR, zv + (zh - zv) * FRONT_SPAR))


def warped(p, value):
    """Wing warping: rotation about the front spar, growing evenly from the root (0)
    to the tip (full), opposite on the left and right."""
    inner = WING_ROOT / PX_PER_M
    a = min(max((abs(p.x) - inner) / (SPAN / 2 - inner), 0), 1)
    left = 1 if p.x > 0 else -1
    # +1 = roll right: left trailing edge down, right one up
    return rotated(p, 'X', front_spar(), -left * value * a * TRAVEL['Warp'])


def wing_point(side, d, s, top):
    """Point on the upper/lower surface in the rectangular part (d px from the center)."""
    S = PX_PER_M
    skeleton, thickness = section()
    zv, zh = WING_LE_Z / S, WING_TE_Z / S
    dy = math.sqrt(CHORD ** 2 - (zv - zh) ** 2)
    chord = Vector((0, dy, zh - zv)) / CHORD
    upright = Vector((0, -chord.z, chord.y))
    h = interp(s, skeleton) + (1 if top else -1) * interp(s, thickness)
    p = Vector((0, 0, zv)) + (chord * s + upright * h) * CHORD
    extra = SPAN / 2 * S - TIP_LE[-1][0]
    d += extra * (d - WING_ROOT) / (TIP_LE[0][0] - WING_ROOT)
    p.x = side * d / S
    return p


# ---------------------------------------------------------------- Tail
def smooth_polar(tab, step=4):
    """Refine a polar table with Catmull-Rom."""
    out = []
    for i in range(len(tab) - 1):
        p = [tab[max(i - 1, 0)], tab[i], tab[i + 1],
             tab[min(i + 2, len(tab) - 1)]]
        n = max(1, round((p[2][0] - p[1][0]) / step))
        for k in range(n):
            u = k / n
            out.append(tuple(
                0.5 * (2 * b + (c - a) * u + (2 * a - 5 * b + 4 * c - d) * u ** 2
                       + (3 * b - a - 3 * c + d) * u ** 3)
                for a, b, c, d in zip(*p)))
    return out + [tab[-1]]


def second_material(bm, n, nr=1):
    """Assign material nr to all faces created from face n on."""
    bm.faces.ensure_lookup_table()
    for f in bm.faces[n:]:
        f.material_index = nr


def tail():
    S = PX_PER_M
    z0 = 0.0
    axis_y = y_side(TAILPLANE_AXIS_X)
    bm = bmesh.new()
    tailplane = [(d / S, y_plan(x)) for x, d in
                 [tuple(p) for p in smoothed(TAILPLANE, 11, corners=(0, 26, 27))]]
    for side in (1, -1):
        plate(bm, tailplane, lambda u, v, h: Vector((side * u, v, z0 + h)),
              0.018, 0.036, 0.025)
    fabric = len(bm.faces)
    tube(bm, (-0.27, axis_y, z0), (0.27, axis_y, z0), 0.014)
    for q in (-58, 58):                         # control horns
        tube(bm, P(q, 2642, -46), P(q, 2642, 46), 0.007, 0.012, n=8)
    second_material(bm, fabric)
    ob = make_object('Tailplane', bm, ['Covering', 'Steel'], (0, axis_y, z0),
                     edge=50)
    add_driver(ob.driver_add('rotation_euler', 0), 'Elevator',
               f"w * {math.radians(TRAVEL['Elevator']):.5f}")

    mx, my = FIN_CENTER

    def point(w, r):
        return (mx + r * math.cos(math.radians(w)),
                my + r * math.sin(math.radians(w)))
    outline = [point(*p) for p in smooth_polar(FIN)]
    outline += [(2652, 1727), (2652, 1602), (2625, 1599), (2602, 1591)]
    outline += [point(*p) for p in smooth_polar(FIN2 + [(360, 149)])[:-1]]
    bm = bmesh.new()
    plate(bm, [(y_side(x), z_side(x, y)) for x, y in outline],
          lambda u, v, h: Vector((h, u, v)), 0.018, 0.036, 0.025)
    fabric = len(bm.faces)
    tube(bm, P(-53, FIN_AXIS_X, 27), P(53, FIN_AXIS_X, 27), 0.008, 0.012, n=8)
    second_material(bm, fabric)
    ob = make_object('Vertical_tail', bm, ['Covering', 'Steel'],
                     (0, y_side(FIN_AXIS_X), 0), edge=50)
    add_driver(ob.driver_add('rotation_euler', 2), 'Rudder',
               f"w * {math.radians(TRAVEL['Rudder']):.5f}")


# ---------------------------------------------------------------- Landing gear
def landing_gear():
    S = PX_PER_M
    hub_y = y_side(WHEEL_CENTER[0])
    hub_z = z_side(*WHEEL_CENTER)
    tip = P(0, *REAR_APEX)
    front_apex = P(0, *FRONT_APEX)
    bm = bmesh.new()
    tube(bm, front_apex, tip, 0.012)
    lathe(bm, tip - Vector((0, 0, 0.03)), (0, 0, 1),
          [(0, 0.02), (0, 0.035), (0.05, 0.035), (0.05, 0.02)], 12)
    for s in (1, -1):
        hub = Vector((s * 312 / S, hub_y, hub_z + 0.012))
        # main strut: hub -> fuselage side
        top = Vector((s * 113 / S, y_side(847), z_side(847, 1700)))
        tube(bm, hub, top, 0.020, 0.030)
        for v in bm.verts:              # end inside the fuselage wall, not in the cockpit
            if (v.co - top).length < 0.04 and abs(v.co.x) < 113 / S:
                v.co.x = top.x
        # middle strut: apex -> rear lower edge of the fuselage
        tube(bm, tip, (s * 108 / S, y_side(1170), z_side(1170, 1750)),
             0.018, 0.027)
        # diagonal: hub -> rear apex; half axle: hub -> front apex
        tube(bm, hub, tip, 0.018, 0.022)
        tube(bm, hub, front_apex, 0.018, 0.022)
        # stub axle in the wheel
        q = Vector((math.cos(WHEEL_CAMBER), 0, -s * math.sin(WHEEL_CAMBER))) * s
        center = Vector((s * WHEEL_TRACK / S, hub_y, hub_z))
        tube(bm, hub, center + q * 0.02, 0.020)
    make_object('Landing_gear', bm, 'Steel')

    # Wheel: solid of revolution about the local X axis, +X = outside
    R, b = WHEEL_RADIUS / S, WHEEL_WIDTH / S
    tire = b / 2
    prof = [(0.105, 0.0), (0.105, 0.030), (0.080, 0.038)]
    prof += [(tire, R - 2.4 * tire)]
    prof += [(tire * math.cos(t), R - tire + tire * math.sin(t))
             for t in [math.pi * i / 10 for i in range(11)]]
    prof += [(-tire, R - 2.4 * tire), (-0.045, 0.035), (-0.045, 0.0)]
    n = 40
    for s, name in ((1, 'Wheel_left'), (-1, 'Wheel_right')):
        bm = bmesh.new()
        loft(bm, [[(s * x, r * math.sin(2 * math.pi * i / n),
                    r * math.cos(2 * math.pi * i / n)) for x, r in prof]
                  for i in list(range(n)) + [0]], caps=False)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
        bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
        for f in [f for f in bm.faces if f.calc_area() < 1e-9]:
            bm.faces.remove(f)
        for e in [e for e in bm.edges if not e.link_faces]:
            bm.edges.remove(e)
        ob = make_object(name, bm, 'Parts')
        ob.location = (s * WHEEL_TRACK / S, hub_y, hub_z)
        ob.rotation_euler = (0, s * WHEEL_CAMBER, 0)


# ---------------------------------------------------------------- Engine, propeller
PROP_AXIS = Vector((0.645, 0, 0.764)).normalized()
PROP_ACROSS = Vector((PROP_AXIS.z, 0, -PROP_AXIS.x))


def rotor():
    """Rotary engine: cylinders and propeller share the same pivot.

    To spin them it is enough to rotate the empty object "Rotor" about the Y axis.
    """
    S = PX_PER_M
    turn = bpy.data.objects.new('Rotor', None)
    turn.empty_display_type = 'CIRCLE'
    turn.empty_display_size = 0.45
    turn.parent = ROOT
    turn.location = P(0, 622, 0)
    bpy.context.collection.objects.link(turn)

    # Engine: 9 cylinders, one pointing straight down. Crankcase and rods bright,
    # cylinders black so the engine stands out from the cowling
    bm = bmesh.new()
    lathe(bm, P(0, 528, 0), (0, 1, 0),
          [((x - 528) / S, r / S) for x, r in
           [(528, 0), (528, 14), (560, 16), (566, 30), (578, 48), (585, 55),
            (660, 55), (668, 45), (668, 0)]], 27)
    foot = [(44, 17), (68, 17)]
    ribs = [p for i in range(8) for p in ((70 + 7.5 * i, 19), (74 + 7.5 * i, 24))]
    head = [(130, 21), (133, 12), (138, 8), (139, 0)]
    for i in range(9):
        w = math.pi + 2 * math.pi * i / 9
        d = Vector((math.sin(w), 0, math.cos(w)))
        q = Vector((math.cos(w), 0, -math.sin(w)))
        first = len(bm.faces)
        lathe(bm, P(0, 622, 0), d,
              [(a / S, r / S) for a, r in foot + ribs + head], 12)
        second_material(bm, first)
        # push rod and rocker arm in front of the cylinder
        a = P(0, 590, 0) + d * 46 / S
        b = P(0, 596, 0) + d * 135 / S
        tube(bm, a, b, 0.006, n=6)
        tube(bm, b, P(0, 628, 0) + d * 136 / S, 0.008, n=6)
    engine = make_object('Engine', bm, ['Engine_steel', 'Cylinder'], P(0, 622, 0), parent=turn)

    # Propeller: shape see propeller_shape.py; sections denser toward the tip
    radii = [12 + 365.5 * math.sin(math.pi / 2 * i / 40) for i in range(41)]
    axis, across = PROP_AXIS, PROP_ACROSS
    bm = bmesh.new()
    m = 9
    for s in (1, -1):
        rings = []
        for r in radii:
            c0, c1, t, tan = (float(w) for w in pf.blade_section(r))
            front, rear = [], []
            for i in range(m + 1):
                u = (1 - math.cos(math.pi * i / m)) / 2
                c = c0 + (c1 - c0) * u
                h = t * (math.sin(math.pi * u ** 0.75) ** 0.6 if 0 < u < 1 else 0)
                foot = (axis * r + across * c) * s / S
                y = y_side(pf.CENTER_X) + c * tan / S
                front.append(foot + Vector((0, y - (h * 0.7 + 0.5) / S, 0)))
                rear.append(foot + Vector((0, y + (h * 0.3 + 0.5) / S, 0)))
            rings.append(front + rear[::-1])
        loft(bm, rings)
    lathe(bm, P(0, 480, 0), (0, 1, 0),
          [(0, 0), (0, 34 / S), (4 / S, 37 / S), (42 / S, 37 / S),
           (45 / S, 34 / S), (45 / S, 0)], 28)
    wood = len(bm.faces)
    lathe(bm, P(0, 463, 0), (0, 1, 0),
          [((x - 463) / S, r / S) for x, r in
           [(463, 0), (463, 12), (470, 14), (470, 27), (480.5, 28),
            (480.5, 0)]], 24)
    screws = len(bm.faces)
    for i in range(8):
        w = 2 * math.pi * i / 8
        lathe(bm, P(21 * math.sin(w), 467, 21 * math.cos(w)), (0, 1, 0),
              [(0, 0), (0, 0.008), (0.012, 0.008), (0.012, 0)], 6)
    second_material(bm, wood)
    for f in bm.faces[screws:]:
        f.material_index = 2
    prop = make_object('Propeller', bm, ['Propeller_wood', 'Engine_steel', 'Cylinder'], P(0, 512, 0), parent=turn)
    for ob in (engine, prop):            # turns clockwise as seen by the pilot
        ob['Axis'] = [0.0, -1.0, 0.0]


# ---------------------------------------------------------------- Machine gun
def spine_z(x, q):
    """Height of the fuselage spine (px) at x, across q."""
    zt = zpx(x, interp(x, FUSELAGE_TOP))
    w = interp(x, FUSELAGE_WIDTH)
    return zt + interp(x, SPINE) * (
        math.sqrt(RADIUS_AA ** 2 - q * q) - math.sqrt(RADIUS_AA ** 2 - w * w))


def jacket(bm, q, x0, x1, z, ra, ri, rows=10, holes=9):
    """Tube with staggered longitudinal slots, 9 per row as in the drawing."""
    part = (x1 - x0) / holes
    long = 0.70 * part
    cuts = sorted({round(k * part + o, 6) for k in range(holes)
                   for o in (0, long - part / 2, part / 2, long)} |
                  {x1 - x0})
    # edge web: slots begin half a web behind the ring
    offset = (part - long) / 2
    xs = [0.0] + [s + offset for s in cuts[:-1]] + [x1 - x0]
    n = 2 * rows

    def open_(i, j):
        if j % 2 or i in (0, len(xs) - 2):
            return False
        m = (xs[i] + xs[i + 1]) / 2 - offset
        if j % 4 == 2:                      # every other row is staggered
            m -= part / 2
            if m < 0 or m > (holes - 1) * part:
                return False
        return m % part < long
    v = {(i, j, k): bm.verts.new(P(q + r * math.cos(2 * math.pi * (j - 0.5) / n),
                                   x0 + x,
                                   z + r * math.sin(2 * math.pi * (j - 0.5) / n)))
         for i, x in enumerate(xs) for j in range(n)
         for k, r in enumerate((ra, ri))}
    for i in range(len(xs) - 1):
        for j in range(n):
            if open_(i, j):
                continue
            jj = (j + 1) % n
            for k in (0, 1):
                bm.faces.new([v[i, j, k], v[i, jj, k], v[i + 1, jj, k],
                              v[i + 1, j, k]])
            for di, dj, e in ((-1, 0, ((i, j), (i, jj))),
                              (1, 0, ((i + 1, j), (i + 1, jj))),
                              (0, -1, ((i, j), (i + 1, j))),
                              (0, 1, ((i, jj), (i + 1, jj)))):
                ni = i + di
                if not 0 <= ni < len(xs) - 1 or open_(ni, (j + dj) % n):
                    a, b = e
                    bm.faces.new([v[a + (0,)], v[b + (0,)], v[b + (1,)],
                                  v[a + (1,)]])
    for w in [w for w in v.values() if not w.link_faces]:
        bm.verts.remove(w)


def armament():
    """LMG 08/15, slightly offset to the right (plan and front view)."""
    S = PX_PER_M
    q = -14.0
    bm = bmesh.new()
    # barrel, end rings and the perforated cooling jacket between them
    lathe(bm, P(q, 630, 197), (0, 1, 0),
          [(0, 0), (0, 7 / S), (178 / S, 7 / S), (178 / S, 0)], 12)
    for x, prof in ((624, [(0, 0), (0, 18), (2, 21), (12, 21), (14, 19.2),
                           (15, 19.2), (15, 0)]),
                    (797, [(0, 0), (0, 19.2), (2, 21), (15, 21), (16, 0)])):
        lathe(bm, P(q, x, 197), (0, 1, 0),
              [(a / S, r / S) for a, r in prof], 20)
    jacket(bm, q, 638, 798, 197, 19.5, 17.5)
    lathe(bm, P(q, 600, 185), (0, 1, 0),
          [(a / S, r / S) for a, r in
           [(0, 0), (0, 7), (3, 8), (26, 8), (26, 0)]], 12)
    cuboid(bm, q - 13, q + 13, 812, 948, 174, 208)  # receiver
    cuboid(bm, q - 15, q + 15, 822, 850, 172, 212)  # feed block
    tube(bm, P(q - 13, 925, 192), P(q - 24, 925, 192), 0.012, n=8)
    tube(bm, P(q - 21, 880, 188), P(q - 21, 928, 194), 0.008, n=8)
    for x in (700, 900):                                    # mounts
        for s in (-1, 1):
            tube(bm, P(q + s * 22, x, spine_z(x, q + s * 22) - 4),
                 P(q + s * 8, x, 190), 0.008, n=6)
    make_object('MG', bm, 'Gunmetal')

    # ammunition box: arch across the fuselage spine
    bm = bmesh.new()
    rings = []
    for i in range(17):
        a = -94 + 188 * i / 16
        bottom, top = spine_z(835, a) - 3, spine_z(835, a) + 20
        rings.append([P(a, 823, bottom), P(a, 847, bottom),
                      P(a, 847, top), P(a, 823, top)])
    loft(bm, rings)
    make_object('Ammunition_box', bm, 'Sheet')


# ---------------------------------------------------------------- Pylon
def pylon():
    S = PX_PER_M
    x, z = PYLON
    bm = bmesh.new()
    for s in (1, -1):
        tube(bm, P(s * 92, x - 2, spine_z(x, 92) - 3), P(s * 3, x, z - 2),
             0.017, 0.027, n=12)
    lathe(bm, P(0, 856, z), (0, 1, 0),
          [(a / S, r / S) for a, r in
           [(0, 0), (0, 7), (2, 10), (9, 10), (11, 6), (14, 6), (16, 10),
            (23, 10), (25, 7), (25, 0)]], 16)
    make_object('Pylon', bm, 'Steel')


# ---------------------------------------------------------------- Rigging
def wire(bm, a, b, turnbuckle=None, targets=()):
    """Wire from a to b; turnbuckle = distance of the turnbuckle from a (m).

    targets: (key, new a, new b). Only the middle of the wire gets longer or
    shorter, turnbuckle and thickness are preserved.
    """
    a, b = Vector(a), Vector(b)
    long, r = (b - a).length, WIRE_R
    prof = [(0, r)]
    if turnbuckle is not None:
        prof += [(turnbuckle + ds, k * r) for ds, k in
                 [(0, 1), (0.012, 2.2), (0.03, 2.2), (0.06, 4.5), (0.11, 4.5),
                  (0.14, 2.2), (0.158, 2.2), (0.17, 1)]]
    first = len(bm.verts)
    lathe(bm, a, b - a, prof + [(long, r)], 6)
    d = (b - a).normalized()
    for name, a2, b2 in targets:
        a2, b2 = Vector(a2), Vector(b2)
        d2 = (b2 - a2).normalized()
        turn = d.rotation_difference(d2)

        def new(p):
            s = (p - a).dot(d)
            foot = a2 + d2 * s if s < long / 2 else b2 + d2 * (s - long)
            return foot + turn @ (p - a - d * s)
        displace(bm, first, name, new)


def rigging():
    front, rear = bmesh.new(), bmesh.new()
    movement(rear, 'Warp')
    tx, tz = PYLON
    for s in (1, -1):
        for d in WIRE_DISTANCE:
            for bm, depth, dx, tip in (
                    (front, WIRE_CHORD[0], -8, FRONT_APEX),
                    (rear, WIRE_CHORD[1], 8, REAR_APEX)):
                o = wing_point(s, d, depth, True)
                u = wing_point(s, d, depth, False)
                top = P(s * 3, tx + dx, tz)
                bottom = P(s * 5, tip[0], tip[1] + 6)
                # the front spar is fixed; at the rear the attachments move along
                cases = (('Warp+', 1), ('Warp-', -1)) \
                    if bm is rear else ()
                wire(bm, o, top, 0.05,
                     [(k, warped(o, w), top) for k, w in cases])
                wire(bm, u, bottom, 0.05,
                     [(k, warped(u, w), bottom) for k, w in cases])
                first = len(bm.verts)
                for p, n in ((o, 1), (u, -1)):      # fitting on the spar
                    lathe(bm, p + Vector((0, 0, -0.006 * n)), (0, 0, n),
                          [(0, 0.016), (0.012, 0.014), (0.014, 0.0)], 8)
                for k, w in cases:
                    displace(bm, first, k, lambda q: warped(q, w))
        # bracing of the pylon forward to the cowling frame
        wire(front, P(s * 3, tx - 8, tz), P(s * 107, 697, 134), 0.06)
        # warping control wires: fuselage -> rear apex
        wire(rear, P(s * 37, 1143, zpx(1143, 1750)),
             P(s * 11, REAR_APEX[0] - 6, REAR_APEX[1] + 6))
    make_object('Rigging_front', front, 'Steel', P(0, tx, tz))
    # separate object: the rear wires follow the wing warping
    make_object('Rigging_rear', rear, 'Steel', P(0, tx, tz))

    # control cables: the rear end follows the control horn
    bm = bmesh.new()
    movement(bm, 'Elevator', 'Rudder')

    def horn(fixed, p, name, axis, center):
        wire(bm, fixed, p, targets=[
            (name + v, fixed, rotated(p, axis, center, w * TRAVEL[name]))
            for v, w in (('+', 1), ('-', -1))])
    for s in (1, -1):
        height = 'Elevator', 'X', (0, y_side(TAILPLANE_AXIS_X), 0)
        horn(P(s * 52, 2530, zpx(2530, 1592)), P(s * 58, 2642, 44), *height)
        horn(P(s * 58, 2400, zpx(2400, 1665)), P(s * 58, 2642, -46), *height)
        horn(P(s * 48, 2490, zpx(2490, 1586)), P(s * 50, FIN_AXIS_X, 27),
             'Rudder', 'Z', (0, y_side(FIN_AXIS_X), 0))
    make_object('Control_cables', bm, 'Steel')


# ---------------------------------------------------------------- Tail skid
def tail_skid():
    S = PX_PER_M

    def z(x, y):
        return P(0, x, zpx(x, y))
    bm = bmesh.new()
    shoe_part = bm.faces.layers.int.new('shoe')
    # ash skid: rectangular section along the center line
    line = [(2468, 1669), (2540, 1702), (2635, 1746), (2660, 1758),
            (2682, 1766), (2705, 1769), (2730, 1768)]
    height = [8, 8, 9, 9, 8, 6, 5]
    rings = []
    for i, ((x, y), h) in enumerate(zip(line, height)):
        a, b = line[max(i - 1, 0)], line[min(i + 1, len(line) - 1)]
        lx, ly = b[0] - a[0], b[1] - a[1]
        l = math.hypot(lx, ly)
        nx, ny = ly / l, -lx / l
        rings.append([P(q, x + k * nx * h, zpx(x + k * nx * h, y + k * ny * h))
                      for q, k in ((-8, 1), (8, 1), (8, -1), (-8, -1))])
    loft(bm, rings)
    skid = len(bm.faces)
    # wear shoe
    shoe = [(2669, 1772), (2671, 1783), (2677, 1793), (2688, 1797),
            (2704, 1795), (2718, 1789), (2727, 1780), (2731, 1770)]
    shoe += [(2722, 1772), (2715, 1780), (2702, 1785), (2689, 1783),
             (2683, 1773)]
    loft(bm, [[P(q, x, zpx(x, y)) for x, y in shoe] for q in (-9, 9)])
    textured = len(bm.faces)
    for f in list(bm.faces)[skid:]:
        f[shoe_part] = 1
    # support frame
    tube(bm, z(2482, 1660), z(2650, 1730), 0.018, n=10)
    for s in (1, -1):
        top = P(s * 62, 2622, zpx(2622, 1633))
        tube(bm, top, z(2645, 1732), 0.012, n=8)
    tube(bm, P(-12, 2643, zpx(2643, 1742)), P(12, 2643, zpx(2643, 1742)),
         0.014, n=10)
    tube(bm, z(2646, 1728), z(2643, 1742), 0.016, n=8)
    cuboid(bm, -10, 10, 2455, 2485, zpx(2470, 1674), zpx(2470, 1654))
    second_material(bm, textured)
    make_object('Tail_skid', bm, ['Parts', 'Steel'], z(2643, 1742))


# ---------------------------------------------------------------- Fuselage parts
def fuselage_parts():
    # leather coaming around the cockpit
    center_x, front, rear, b = 1068, 966, 1207, 102
    path = [(b * math.sin(t), center_x - (center_x - front) * math.cos(t))
            for t in [math.pi * i / 24 - math.pi / 2 for i in range(25)]]
    path += [(b, x) for x in (1100, 1135, 1170, 1195)]
    path += [(b - 4, 1204), (b - 12, 1207)]
    path += [(q, rear) for q in (45, 0, -45)]
    path += [(12 - b, 1207), (4 - b, 1204)]
    path += [(-b, x) for x in (1195, 1170, 1135, 1100)]
    bm = bmesh.new()
    tube_path(bm, [P(q, x, spine_z(x, q) + 1) for q, x in path], 0.018, 8, closed=True)
    make_object('Cockpit_coaming', bm, 'Leather')

    bm = bmesh.new()
    # scoop on the left ahead of the cockpit
    lathe(bm, P(75, 737, 154), (0, 1, 0),
          [(a / PX_PER_M, r / PX_PER_M) for a, r in
           [(0, 0), (3, 5), (10, 9), (22, 13), (40, 16), (66, 17), (66, 13),
            (55, 11), (55, 0)]], 16)
    # drain tube below the fuselage
    tube_path(bm, [P(0, 946, zpx(946, 1750)), P(0, 950, zpx(950, 1764)),
                   P(0, 962, zpx(962, 1769)), P(0, 985, zpx(985, 1764))],
              [0.013, 0.013, 0.012, 0.007])
    # step on the left
    tube_path(bm, [P(113, 1388, zpx(1388, 1735)), P(116, 1388, zpx(1388, 1760)),
                   P(116, 1390, zpx(1390, 1781)), P(116, 1441, zpx(1441, 1779)),
                   P(116, 1443, zpx(1443, 1758)), P(112, 1443, zpx(1443, 1733))],
              0.011)
    make_object('Fuselage_parts', bm, 'Sheet')


# ---------------------------------------------------------------- Cockpit
def uv_flat(bm, first, field, mapping):
    """Lay the faces from number "first" on flat onto a field of the cockpit texture."""
    plane = bm.loops.layers.uv.get('UVMap') or bm.loops.layers.uv.new('UVMap')
    for f in list(bm.faces)[first:]:
        for l in f.loops:
            l[plane].uv = atlas.uv_cockpit(field, *mapping(l.vert.co))


def pipe(bm, pts, r, n=8):
    """Curved pipe through the points."""
    tube_path(bm, smoothed(pts, 0.012), r, n)


def uv_cuboid(bm, first, field, u0=0.0):
    """Each face along its normal, around the center of the part."""
    plane = bm.loops.layers.uv.get('UVMap') or bm.loops.layers.uv.new('UVMap')
    fl = list(bm.faces)[first:]
    bmesh.ops.recalc_face_normals(bm, faces=fl)
    probe = [v.co for f in fl for v in f.verts]
    m = sum(probe, Vector()) / len(probe)
    for f in fl:
        n = [abs(c) for c in f.normal]
        a = n.index(max(n))
        i, j = ((1, 2), (0, 1), (0, 1))[a] if a != 1 else (0, 2)
        for l in f.loops:
            p = l.vert.co - m
            l[plane].uv = atlas.uv_cockpit(field, u0 + p[i], p[j])


def dial(bm, field, center, facing, r, top=(0, 0, 1)):
    """Round dial; reads correctly when looking against its normal."""
    m, n = Vector(center), Vector(facing).normalized()
    right = Vector(top).cross(n).normalized()
    upright = n.cross(right)
    first = len(bm.faces)
    loft(bm, [[m + n * h + (right * math.cos(2 * math.pi * i / 28)
                            + upright * math.sin(2 * math.pi * i / 28)) * r
               for i in range(28)] for h in (-0.002, 0)])
    uv_flat(bm, first, field, lambda p: ((p - m).dot(right), (p - m).dot(upright)))


def needle(name, field, center, facing, top=(0, 0, 1)):
    """Needle above the dial, in the position of the first scale value.

    Properties for the game: Axis (world; positive = clockwise from the front) and
    Travel in degrees from the first to the last scale value.
    """
    m, n = Vector(center), Vector(facing).normalized()
    right = Vector(top).cross(n).normalized()
    upright = n.cross(right)
    first, last = NEEDLES[field]
    r = COCKPIT[field][2] / 2 * DIAL_FACE

    def spot(share, angle, h):
        w = math.radians(first + angle)
        return m + n * h + (right * math.sin(w) + upright * math.cos(w)) * r * share

    def build(bm, mat):
        shape = [(0.035, -90), (0.22, 180), (0.035, 90), (0.80, 0)]
        loft(bm, [[spot(a, g, h) for a, g in shape] for h in (0.0008, 0.0014)])
        mat(1)
        lathe(bm, m, n, [(0.0002, 0), (0.0002, 0.07 * r), (0.0018, 0.07 * r), (0.0018, 0)], 16)
    ob = part(name, ['Grip', 'Brass'], build, pivot=m)
    ob['Axis'] = [-c for c in n]
    ob['Travel'] = float(last - first)
    return ob


def compass_card(name, center, facing, top, warp):
    """Rotating disc in the compass, moves along with the wing warping.

    Axis as for the needle. A travel of 360 degrees means: turns freely, no end of scale.
    """
    n = Vector(facing).normalized()

    def build(bm, mat):
        dial(bm, 'card', center, n, COCKPIT['card'][2] / 2 * DIAL_FACE, top=top)
        for v, w in (('+', 1), ('-', -1)):
            displace(bm, 0, 'Warp' + v, lambda p: warp(p, w))
    ob = part(name, ['Cockpit_Dial'], build, key=('Warp',), pivot=center)
    ob['Axis'] = [-c for c in n]
    ob['Travel'] = 360.0
    return ob


def can(bm, center, facing, r, depth):
    """Instrument housing with ring, behind and around the dial."""
    m, n = Vector(center), Vector(facing).normalized()
    lathe(bm, m - n * depth, n, [
        (0, 0), (0, r * 0.95), (depth * 0.9, r), (depth * 0.9, r * 1.12),
        (depth + 0.006, r * 1.12), (depth + 0.006, r * 0.97), (depth - 0.004, r * 0.95),
        (depth - 0.004, 0)], 28)


def part(name, finishes, build, **extra):
    """Object made of several materials; build(m) uses m(nr) to switch between them."""
    bm = bmesh.new()
    stand = [0, 0]

    def toggle(nr):
        bm.faces.ensure_lookup_table()
        for f in bm.faces[stand[0]:]:
            f.material_index = stand[1]
        stand[:] = len(bm.faces), nr
    if 'key' in extra:
        movement(bm, *extra.pop('key'))
    build(bm, toggle)
    toggle(0)
    return make_object(name, bm, finishes, **extra)


def cockpit():
    S = PX_PER_M

    def tubes(bm, m):
        """Steel tube frame, as far as it is visible inside."""
        for s in (1, -1):
            q = s * 107
            for a, b in ((726, 861), (859, 1208)):
                tube(bm, P(q, a, zpx(a, interp(a, FUSELAGE_TOP)) - 8),
                     P(q, b, zpx(b, interp(b, FUSELAGE_TOP)) - 8), 0.0135)
            tube(bm, P(q, 866, -132), P(q, 1208, -132), 0.0135)
            tube(bm, P(q, 869, -132.5), P(q, 728, -92), 0.0135)
            for x in (847, 870, 1059, 1200):
                tube(bm, P(q, x, -132), P(q, x, 118), 0.012)
            tube(bm, P(q, 849, 116), P(q, 728, -40), 0.012)
            # seat tubes: in an arc from the lower longeron over the backrest
            tube_path(bm, [P(s * 88, 1046, -126), P(s * 84, 1072, -84),
                           P(s * 78, 1108, -36), P(s * 75, 1140, 8),
                           P(s * 75, 1168, 40), P(s * 80, 1192, 60)], 0.0100)
            for x, z in ((1072, -84), (1150, -84)):
                tube(bm, P(s * 84, x, -128), P(s * 78, x + 4, z + 22), 0.0085)
        for x, z in ((870, -132), (1059, -132), (1200, 60)):
            tube(bm, P(-107, x, z), P(107, x, z), 0.012)
        for x, z in ((1076, -62), (1152, -62)):
            tube(bm, P(-80, x, z), P(80, x, z), 0.0085)
        m(1)                                    # cross bracing of the bays
        for s in (1, -1):
            for a, b in ((872, 1057), (1061, 1198)):
                wire(bm, P(s * 107, a, -126), P(s * 107, b, 112), 0.10)
                wire(bm, P(s * 103, a, 112), P(s * 103, b, -126), 0.10)
    part('Cockpit_Frame', ['Frame', 'Steel'], tubes)

    def floor(bm, m):
        uk = [(x, y_side(x)) for x in (880, 1205)]
        loft(bm, [[(-0.315, y, -131 / S), (0.315, y, -131 / S),
                   (0.315, y, -128 / S), (-0.315, y, -128 / S)] for _, y in uk])
        uv_flat(bm, 0, 'floor', lambda p: (p.y, p.x))
        m(1)                                    # leather loops of the hatches
        for s in (1, -1):
            tube_path(bm, [P(s * 28, 962 + dx, -128 + h) for dx, h in
                           ((0, -1), (3, 5), (12, 8), (21, 5), (24, -1))], 0.0045, 6)
        m(2)                                    # bearings of the longitudinal shaft
        for x in (892, 1160):
            cuboid(bm, -9, 9, x - 5, x + 5, -128.5, -108)
    part('Cockpit_Floor', ['Cockpit_Wood', 'Leather', 'Steel'], floor)

    # ------------------------------------------------ moving controls
    joint = P(0, *STICK)
    lateral, along = (math.radians(w) for w in STICK_TRAVEL)

    def build_shaft(bm, m):
        tube(bm, P(0, 885, STICK[1]), P(0, 1168, STICK[1]), 0.0145, n=14)
        lathe(bm, P(0, 960, STICK[1]), (0, 1, 0),
              [(0, 0.0145), (0, 0.021), (30 / S, 0.021), (30 / S, 0.0145)], 14)
        for s in (1, -1):                       # lever for the warping cables
            tube(bm, P(0, 1130, STICK[1]), P(s * 24, 1130, STICK[1] + 3),
                 0.007, 0.012, n=8)
    ob = part('Warping_shaft', ['Steel'], build_shaft, pivot=joint)
    add_driver(ob.driver_add('rotation_euler', 1), 'Warp', f'w * {-lateral:.5f}')

    def stick(bm, m):
        foot, head = joint, P(0, *STICK_HEAD)
        d = (head - foot).normalized()
        n = Vector((0, d.z, -d.y))              # toward the pilot

        def spot(q, h, v=0.0):
            """across, along the tube from the ring center, toward the pilot (m)."""
            return head + Vector((q, 0, 0)) + d * h + n * v
        lathe(bm, foot, d, [(-0.02, 0.0), (-0.02, 0.017), (0.05, 0.017), (0.06, 0.0125),
                            (0.44, 0.0125), (0.44, 0.019), (0.475, 0.019),
                            (0.475, 0.0125), (0.56, 0.0125), (0.60, 0.009),
                            (0.60, 0.0)], 14)
        m(1)                                    # grip ring, open at the top and bottom
        for v in (1, -1):
            tube_path(bm, [spot(0.079 * math.cos(w), v * 0.046 + 0.036 * v * math.sin(w))
                           for w in [math.pi * i / 14 for i in range(15)]], 0.0068, 10)
        for s in (1, -1):
            tube_path(bm, [spot(s * 0.079, -0.05), spot(s * 0.079, 0.05)], 0.006, 10)
        # thumb plate at the trigger
        tube_path(bm, [spot(0.0, 0.070, 0.010), spot(0.0, 0.048, 0.018)], 0.005, 8)
        loft(bm, [[spot(q, h, v) for q, h in ((-0.017, 0.020), (0.017, 0.020),
                                              (0.014, 0.052), (-0.014, 0.052))]
                  for v in (0.020, 0.0225)])
        m(2)
        for s in (1, -1):                       # grips
            tube_path(bm, [spot(s * 0.079, h) for h in
                           (-0.056, -0.053, -0.044, 0.0, 0.044, 0.053, 0.056)],
                      [0.007, 0.0125, 0.0155, 0.0165, 0.0155, 0.0125, 0.007], 14)
        # ignition cut-out button (blip switch)
        lathe(bm, spot(0, 0.0, 0.010), n,
              [(0, 0), (0, 0.013), (0.010, 0.013), (0.010, 0.007), (0.016, 0.006),
               (0.016, 0)], 14)
        # Bowden cable runs down along the tube
        pipe(bm, [spot(-0.012, 0.045, -0.004), spot(-0.034, 0.020, -0.010),
                      spot(-0.040, -0.05, -0.010), spot(-0.024, -0.12, -0.006),
                      spot(-0.015, -0.20, 0), spot(-0.015, -0.42, 0)], 0.0028, 6)
    ob = part('Stick', ['Steel', 'Engine_steel', 'Grip'], stick, pivot=joint)
    add_driver(ob.driver_add('rotation_euler', 0), 'Elevator', f'w * {-along:.5f}')
    add_driver(ob.driver_add('rotation_euler', 1), 'Warp', f'w * {-lateral:.5f}')

    fx, fz = RUDDER_BAR

    def rudder_bar(bm, m):
        tube(bm, P(-76, fx, fz), P(76, fx, fz), 0.0115)
        lathe(bm, P(0, fx, fz - 9), (0, 0, 1),
              [(0, 0), (0, 0.022), (18 / S, 0.022), (18 / S, 0)], 14)
        for s in (1, -1):                       # straps over the toes
            tube_path(bm, [P(s * (52 + 17 * math.cos(w)), fx + 6, fz + 22 * math.sin(w))
                           for w in [math.pi * i / 10 for i in range(11)]], 0.0045, 8)
        m(1)
        for s in (1, -1):
            cuboid(bm, s * 52 - 17, s * 52 + 17, fx + 3, fx + 7, fz - 10, fz + 7)
        uv_cuboid(bm, 0, 'floor', 1.15)
    ob = part('Rudder_bar', ['Steel', 'Cockpit_Wood'], rudder_bar, pivot=P(0, fx, fz))
    add_driver(ob.driver_add('rotation_euler', 2), 'Rudder',
               f'w * {math.radians(RUDDER_BAR_TRAVEL):.5f}')

    def cables(bm, m):
        for s in (1, -1):
            a, b = P(s * 74, fx, fz), P(s * 92, 1208, -40)
            wire(bm, b, a, targets=[
                ('Rudder' + v, b, rotated(a, 'Z', P(0, fx, fz), w * RUDDER_BAR_TRAVEL))
                for v, w in (('+', 1), ('-', -1))])
        # elevator: one cable above and one below the joint
        for z, q in ((-88, 0), (-128 + 3, 14)):
            a = P(q, STICK[0] + 2, z)
            b = P(q, 1208, z + 22)
            if q:                               # the lower cable is attached to the shaft
                wire(bm, b, P(q, STICK[0] + 30, STICK[1] + 6))
                continue
            wire(bm, b, a, targets=[
                ('Elevator' + v, b, rotated(a, 'X', joint, -w * STICK_TRAVEL[1]))
                for v, w in (('+', 1), ('-', -1))])
    part('Cockpit_cables', ['Steel'], cables, key=('Elevator', 'Rudder'))

    # -------------------------------------- cartridge case box, tanks, engine shaft
    x0, x1 = CASE_X

    def tanks(bm, m):
        prof = [(x0, 126), (x1, 126), (x1, 44), (x1 - 12, 30), (x0, 30)]
        loft(bm, [[P(q, x, z) for x, z in prof] for q in (-48, 100)])
        half = [(52 + 34 * math.cos(math.pi * i / 16), 125 + 34 * math.sin(math.pi * i / 16))
                for i in range(17)]
        loft(bm, [[P(q, x, z) for q, z in half] for x in (x1 - 14, x1 - 1)])
        cuboid(bm, -30, 74, x1 - 0.5, x1 + 1.2, 42, 90)         # hatch
        uv_flat(bm, 0, 'case', lambda p: (-p.x, p.z))
        m(1)
        cuboid(bm, -100, 100, 878, 901, 34, 122)                # ammunition
        tank = [(728, 122), (842, 122), (842, 40), (832, 28), (815, 24), (790, 36),
                (765, 60), (742, 90)]
        loft(bm, [[P(q, x, z) for x, z in tank] for q in (-98, 98)])
        m(2)
        tube_path(bm, [P(-49, x1 + 1, 126), P(101, x1 + 1, 126)], 0.0035, 8)  # rim
        for q in (-18, 60):                                                   # wing nuts
            lathe(bm, P(q, x1 + 1, 86), (0, 1, 0),
                  [(0, 0), (0, 0.007), (0.010, 0.005), (0.010, 0)], 10)
            tube(bm, P(q - 4, x1 + 4, 89), P(q + 4, x1 + 4, 83), 0.0028, n=6)
        lathe(bm, P(0, 723, 0), (0, 1, 0),                   # crankshaft, magneto
              [(a / S, r / S) for a, r in
               [(0, 0), (0, 17), (30, 17), (34, 12), (100, 12), (102, 20), (124, 20),
                (128, 9), (136, 9), (136, 0)]], 20)
        m(3)
        for s in (1, -1):                                       # engine bearer
            tube(bm, P(s * 100, 726, -60), P(s * 12, 838, 0), 0.011)
    part('Cockpit_Tanks', ['Cockpit_Sheet', 'Sheet', 'Steel', 'Frame'], tanks)

    # ------------------------------------------------------------ Instruments
    rear = Vector((0, 1, 0))
    eye = P(0, *PILOT_EYE)

    def instruments(bm, m):
        cuboid(bm, -100, -50, x1 - 3, x1, 48, 124)              # panel
        uv_flat(bm, 0, 'panel', lambda p: (-p.x, p.z))
        m(1)
        gauge = P(-64, x1 + 7, 108)
        dial(bm, 'gauge', gauge, rear, 0.0275)
        height = P(93, 1046, 106)
        to_eye = (eye - height).normalized()
        dial(bm, 'altimeter', height, to_eye, 0.034)
        m(2)
        can(bm, gauge, rear, 0.0275, 0.018)
        can(bm, height, to_eye, 0.034, 0.035)
        # oil glass: mount, taps with handles
        for z, h in ((100, 0.012), (124, 0.006)):
            lathe(bm, P(-87, x1 + 6, z), (0, 0, 1),
                  [(0, 0), (0, 0.0165), (h, 0.0165), (h, 0)], 18)
        for q, z in ((-64, 72), (-87, 66)):
            lathe(bm, P(q, x1, z), rear,
                  [(0, 0), (0, 0.016), (0.004, 0.016), (0.005, 0.009), (0.020, 0.008),
                   (0.020, 0)], 16)
            tube(bm, P(q - 1, x1 + 6, z + 1), P(q + 9, x1 + 8, z - 7), 0.0030, 0.0045, n=8)
        # air pump on the right, sloping forward and down
        front, hint = P(-88, 816, -31), P(-88, 921, 9)
        d = (hint - front).normalized()
        l = (hint - front).length
        lathe(bm, front, d, [(-0.012, 0), (-0.012, 0.012), (0, 0.022), (0, 0.029),
                             (0.02, 0.029), (0.022, 0.026), (l - 0.03, 0.026),
                             (l - 0.028, 0.030), (l, 0.029), (l + 0.012, 0.018),
                             (l + 0.014, 0.005), (l + 0.062, 0.005), (l + 0.062, 0)], 20)
        grip = front + d * (l + 0.062)
        m(3)                                                    # T-handle
        tube_path(bm, [grip + Vector((q, 0, 0)) for q in
                       (-0.034, -0.030, -0.015, 0.015, 0.030, 0.034)],
                  [0.004, 0.0085, 0.008, 0.008, 0.0085, 0.004], 12)
        m(4)                                                    # pipes
        pipe(bm, [P(-64, x1 + 3, 66), P(-64, x1 + 4, 56), P(-70, x1 - 2, 42),
                      P(-80, x1 - 24, 22), P(-94, 880, 6), P(-98, 830, -18),
                      P(-94, 808, -34), P(-88, 812, -33)], 0.0032, 8)
        pipe(bm, [P(-87, x1 + 6, 100), P(-80, x1 + 4, 92), P(-73, x1 + 4, 90),
                      P(-70, x1 + 4, 82), P(-66, x1 + 4, 77)], 0.0024, 8)
        pipe(bm, [P(-87, x1 + 4, 61), P(-88, x1 + 3, 50), P(-96, x1 - 4, 30),
                      P(-98, x1 + 6, -40), P(-98, 1000, -108), P(-98, 1208, -112)],
                 0.0032, 8)
        m(5)
        lathe(bm, P(-87, x1 + 6, 103), (0, 0, 1),
              [(0, 0), (0, 0.0135), (0.066, 0.0135), (0.076, 0.009), (0.079, 0)], 18)
        m(6)                                                    # altimeter bracket
        tube(bm, height - to_eye * 0.03, P(107, 1040, 114), 0.006, n=8)
    part('Cockpit_Instruments', ['Cockpit_Panel', 'Cockpit_Dial', 'Brass', 'Grip',
                                 'Copper', 'Glass', 'Steel'], instruments)
    needle('Needle_Gauge', 'gauge', P(-64, x1 + 7, 108), rear)
    height = P(93, 1046, 106)
    needle('Needle_Altimeter', 'altimeter', height, eye - height)

    # ------------------------------------------------------------------- Seat
    def seat(bm, m):
        def shell(probe, thick, first):
            """Curved sheet made of longitudinal lines, leather inside and outside."""
            loft(bm, [[*r, *[p + thick for p in reversed(r)]] for r in probe])
            uv_cuboid(bm, first, 'leather')
        w = 66
        # seat pan and backrest in one go
        barrel = [(1064, -58), (1110, -60), (1152, -58), (1163, -48), (1168, -20),
                  (1173, 40), (1180, 100)]
        rings = []
        for i, (x, z) in enumerate(barrel):
            a, b = barrel[max(i - 1, 0)], barrel[min(i + 1, len(barrel) - 1)]
            n = Vector((b[1] - a[1], -(b[0] - a[0]))).normalized() * 3
            rings.append([P(-w, x, z), P(w, x, z), P(w, x + n.x, z + n.y),
                          P(-w, x + n.x, z + n.y)])
        loft(bm, rings)
        uv_cuboid(bm, 0, 'leather')
        for s in (1, -1):                       # side cheeks
            first = len(bm.faces)
            outline = [(1064, -58), (1064, -8), (1076, 6), (1120, 12), (1146, 30),
                       (1164, 62), (1178, 92), (1173, 40), (1168, -20), (1163, -48),
                       (1152, -58)]
            loft(bm, [[P(s * q, x, z) for x, z in outline] for q in (w + 0.3, w + 2.8)])
            uv_cuboid(bm, first, 'leather')
        # cushion: padded, rounded at the front
        first = len(bm.faces)
        rings = []
        for i in range(13):
            a = -1 + 2 * i / 12
            h = 15 * (1 - a ** 8) ** 0.5 + 1
            rings.append([P(a * 61, x, -56 + z * h) for x, z in
                          ((1068, 0), (1067, 0.55), (1074, 0.92), (1100, 1.0), (1135, 0.95),
                           (1154, 0.8), (1158, 0))])
        loft(bm, rings)
        uv_cuboid(bm, first, 'leather')
        # back cushion
        first = len(bm.faces)
        rings = []
        for i in range(13):
            a = -1 + 2 * i / 12
            h = 9 * (1 - a ** 8) ** 0.5 + 0.5
            rings.append([P(a * 58, x - z * h, y) for x, y, z in
                          ((1168, -26, 0), (1167, -24, 0.7), (1170, 5, 1.0), (1173, 50, 1.0),
                           (1177, 86, 0.8), (1179, 94, 0))])
        loft(bm, rings)
        uv_cuboid(bm, first, 'leather')
        m(1)                                    # lap belt, lying loose on the cushion
        for s in (1, -1):
            shift = [(64, 1146, -22), (58, 1142, -33), (40, 1126, -37.5), (22, 1112, -38),
                     (5, 1104, -38)]
            loft(bm, [[P(s * q, x - 7, z), P(s * q, x + 7, z), P(s * q, x + 7, z + 1.2),
                       P(s * q, x - 7, z + 1.2)] for q, x, z in shift])
        m(2)
        cuboid(bm, -7, 7, 1095, 1113, -37.5, -35.6)             # buckle
    part('Cockpit_Seat', ['Cockpit_Leather', 'Leather', 'Brass'], seat)

    # Compass in the right wing root, moves along with the wing warping
    depth = (1067 - 757) / 596.5
    o = wing_point(-1, 187.5, depth, True)
    n = (o - wing_point(-1, 187.5, depth, False)).normalized()

    def compass(bm, m):
        lathe(bm, o, n, [(-0.012, 0), (-0.012, 0.106), (0.016, 0.106),
                         (0.020, 0.102), (0.020, 0.098), (0.016, 0.094),
                         (0.007, 0.094), (0.007, 0)], 36)
        m(1)
        dial(bm, 'compass', o + n * 0.008, n, 0.0955, top=(0, -1, 0))
        for v, w in (('+', 1), ('-', -1)):
            displace(bm, 0, 'Warp' + v, lambda p: warped(p, w))
    part('Compass', ['Brass', 'Cockpit_Dial'], compass, key=('Warp',))
    compass_card('Compass_card', o + n * 0.0115, n, (0, -1, 0), warped)

    # eye point for the cockpit view: looks toward -Y
    sight = bpy.data.objects.new('Pilot_eye', None)
    sight.empty_display_type, sight.empty_display_size = 'SINGLE_ARROW', 0.1
    sight.parent, sight.location = ROOT, eye
    bpy.context.collection.objects.link(sight)


# ---------------------------------------------------------------- UVs, textures
def textured_material(name, files, color, lacquer=0.0):
    """PBR material with color, normal map and ORM (glTF layout).

    lacquer: clear coat over the texture (glTF: KHR_materials_clearcoat).
    """
    material(name, color)
    m = MATERIAL[name]
    tree = m.node_tree
    b = next(n for n in tree.nodes if n.type == 'BSDF_PRINCIPLED')
    b.inputs['Coat Weight'].default_value = lacquer
    b.inputs['Coat Roughness'].default_value = 0.06

    def image(file, y, data):
        n = tree.nodes.new('ShaderNodeTexImage')
        n.image = bpy.data.images.load(
            os.path.join(HERE, 'textures', file), check_existing=True)
        if data:
            n.image.colorspace_settings.name = 'Non-Color'
        n.location = (-700, y)
        return n
    color = image(files + '_color.png', 400, False)
    orm = image(files + '_orm.png', 100, True)
    normal = image(files + '_normal.png', -200, True)
    split = tree.nodes.new('ShaderNodeSeparateColor')
    split.location = (-350, 100)
    nm = tree.nodes.new('ShaderNodeNormalMap')
    nm.location = (-350, -200)
    v = tree.links.new
    v(color.outputs['Color'], b.inputs['Base Color'])
    v(orm.outputs['Color'], split.inputs['Color'])
    v(split.outputs['Green'], b.inputs['Roughness'])
    v(split.outputs['Blue'], b.inputs['Metallic'])
    v(normal.outputs['Color'], nm.inputs['Color'])
    v(nm.outputs['Normal'], b.inputs['Normal'])
    tree.nodes.active = color


def shift_rad(x, r):
    """Path from the axis over disc and tire, for x >= 0 or x < 0."""
    R, tire = WHEEL_RADIUS / PX_PER_M, WHEEL_WIDTH / PX_PER_M / 2
    if r > R - tire - 1e-5:
        return 0.300 + tire * math.atan2(r - (R - tire), abs(x))
    r1 = R - 2.4 * tire
    if r > r1 - 1e-5:
        return 0.245 + r - r1
    return interp(r, [(0, 0), (0.030, 0.030), (0.038, 0.056), (r1, 0.245)])


def uv_parts(ob, f, shoe):
    """UVs of one face of the cowling, propeller, wheel or skid (atlas.PARTS)."""
    me, S = ob.data, PX_PER_M
    local = [me.vertices[me.loops[i].vertex_index].co for i in f.loop_indices]
    points = [ob.matrix_world @ p for p in local]
    n, m = f.normal, ob.matrix_world @ f.center
    if ob.name == 'Cowling':
        x_corner, r_corner = 539 + 32, 176 - 32       # rounding, see cowling()

        def shift(p):
            x, r = p.y * S + SIDE_X0, math.hypot(p.x, p.z) * S
            if x >= x_corner:
                return 696 - x
            if r > r_corner:
                return 125 + 32 * math.atan2(x_corner - x, r - r_corner)
            return 125 + 16 * math.pi + r_corner - r
        return [atlas.uv_part('cowling', math.atan2(p.x, p.z) * atlas.COWL_R,
                              shift(p) / S) for p in points]
    if ob.name == 'Propeller':
        rc = [(p.dot(PROP_AXIS), p.dot(PROP_ACROSS)) for p in points]
        if abs(n.y) < 0.9 and all(pf.HUB_R - 4 < math.hypot(*q) * S
                                  < pf.HUB_R + 1 for q in rc):
            w0 = math.atan2(m.dot(PROP_ACROSS), m.dot(PROP_AXIS))
            angle = [w0 + math.remainder(math.atan2(c, r) - w0, 2 * math.pi)
                     for r, c in rc]
            return [atlas.uv_part('prop_hub', w * pf.HUB_R / S,
                                  p.y - y_side(pf.HUB_X[0]))
                    for w, p in zip(angle, points)]
        s = 1 if m.dot(PROP_AXIS) >= 0 else -1     # both blades alike
        if n.y < 0:
            return [atlas.uv_part('prop_front', s * r, -s * c) for r, c in rc]
        return [atlas.uv_part('prop_rear', s * r, s * c) for r, c in rc]
    if ob.name.startswith('Wheel'):
        left = 1 if ob.name == 'Wheel_left' else -1
        name = 'wheel_outer' if f.center.x * left > 0 else 'wheel_inner'
        s = 1 if f.center.x > 0 else -1             # not mirrored
        out = []
        for p in local:
            r = math.hypot(p.y, p.z)
            k = shift_rad(p.x, r) / max(r, 1e-6)
            out.append(atlas.uv_part(name, s * p.y * k, p.z * k))
        return out
    # skid: u along the skid, v across it
    o = P(0, 2468, zpx(2468, 1669))
    e = (P(0, 2730, zpx(2730, 1768)) - o).normalized()
    upright = Vector((0, -e.z, e.y))
    part = 'shoe' if shoe else 'skid'
    if abs(n.x) > 0.5:
        return [atlas.uv_part(part + '_side', (p - o).dot(e), (p - o).dot(upright))
                for p in points]
    return [atlas.uv_part(part + '_wide', (p - o).dot(e), p.x) for p in points]


def uvs():
    """Covering and parts according to atlas.py, the plain-colored rest automatically."""
    bpy.context.view_layer.update()
    obs = [o for o in bpy.data.objects if o.type == 'MESH']
    for ob in obs:
        me, mw = ob.data, ob.matrix_world
        plane = me.uv_layers.get('UVMap') or me.uv_layers.new(name='UVMap')
        me.uv_layers.active = plane
        rot = mw.to_3x3()
        for v in me.vertices:
            v.select = False
        for e in me.edges:
            e.select = False
        for f in me.polygons:
            finish = me.materials[f.material_index].name
            f.select = finish not in ('Covering', 'Parts', 'Propeller_wood') \
                and not finish.startswith('Cockpit_')
            if finish in ('Parts', 'Propeller_wood'):
                shoe = 'shoe' in me.attributes and \
                    me.attributes['shoe'].data[f.index].value
                for i, w in zip(f.loop_indices, uv_parts(ob, f, shoe)):
                    plane.data[i].uv = w
            elif ob.name == 'Fuselage' and finish.startswith('Cockpit_'):
                n = f.normal
                for i in f.loop_indices:
                    p = me.vertices[me.loops[i].vertex_index].co
                    plane.data[i].uv = atlas.uv_cockpit(
                        *(('rear_wall', p.x, p.z) if abs(n.y) > 0.8 else
                          ('side', p.y, p.z) if abs(n.x) > 0.5 else
                          ('side', p.y, p.x * 0.3 - 0.33)))
            elif finish == 'Covering':
                name = atlas.field(ob.name, rot @ f.normal, mw @ f.center)
                for i in f.loop_indices:
                    plane.data[i].uv = atlas.uv(
                        name, mw @ me.vertices[me.loops[i].vertex_index].co)
            else:
                for i in f.vertices:
                    me.vertices[i].select = True
    rest = [o for o in obs if any(f.select for f in o.data.polygons)]
    bpy.ops.object.select_all(action='DESELECT')
    for o in rest:
        o.select_set(True)
    bpy.context.view_layer.objects.active = rest[0]
    bpy.context.tool_settings.mesh_select_mode = (False, False, True)
    bpy.ops.object.mode_set(mode='EDIT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.0008,
                             area_weight=0.0, correct_aspect=True,
                             scale_to_bounds=False)
    bpy.ops.object.mode_set(mode='OBJECT')
    bpy.ops.object.select_all(action='DESELECT')
    skid_mesh = bpy.data.objects['Tail_skid'].data
    skid_mesh.attributes.remove(skid_mesh.attributes['shoe'])


# ---------------------------------------------------------------- Check
def run_checks():
    print('\n=== CHECK ===')
    dg = bpy.context.evaluated_depsgraph_get()
    everything = []
    for ob in sorted(bpy.data.objects, key=lambda o: o.name):
        if ob.type != 'MESH':
            continue
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        open_ = sum(1 for e in bm.edges if len(e.link_faces) != 2)
        vol = bm.calc_volume(signed=True)
        tris = sum(len(f.verts) - 2 for f in bm.faces)
        bm.free()
        corners = [ob.matrix_world @ v.co for v in ob.data.vertices]
        everything += corners
        lo = [min(v[i] for v in corners) for i in range(3)]
        hi = [max(v[i] for v in corners) for i in range(3)]
        print(f'{ob.name:16s} triangles {tris:5d}  open edges {open_:3d}  '
              f'volume {vol:7.4f}  '
              + ' '.join(f'{a}[{l:6.2f} {h:6.2f}]'
                         for a, l, h in zip('XYZ', lo, hi)))
    lo = [min(v[i] for v in everything) for i in range(3)]
    hi = [max(v[i] for v in everything) for i in range(3)]
    print(f'Span {hi[0] - lo[0]:.3f} m')
    print(f'length {hi[1] - lo[1]:.3f} m')
    print(f'height {hi[2] - lo[2]:.3f} m (fuselage level)')
    print('Triangles in total', sum(
        len(p.vertices) - 2 for o in bpy.data.objects if o.type == 'MESH'
        for p in o.data.polygons))


# ---------------------------------------------------------------- Assembly
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.unit_settings.system = 'METRIC'
sc.unit_settings.scale_length = 1.0

textured_material('Covering', 'covering', (0.67, 0.58, 0.39))
textured_material('Parts', 'parts', (0.61, 0.62, 0.63))       # cowling, wheels, skid
textured_material('Propeller_wood', 'parts', (0.14, 0.055, 0.02), lacquer=1.0)
material('Sheet', (0.61, 0.62, 0.63), 0.9, 0.4)
material('Steel', (0.10, 0.11, 0.12), 0.4, 0.5)
material('Sheet_interior', (0.16, 0.155, 0.15), 0.6, 0.6)
material('Engine_steel', (0.52, 0.51, 0.48), 0.75, 0.35)  # bright turned steel
material('Cylinder', (0.018, 0.018, 0.020), 0.5, 0.42)    # blued black
material('Gunmetal', (0.07, 0.07, 0.08), 0.6, 0.45)
material('Leather', (0.20, 0.10, 0.05), 0.0, 0.7)
material('Interior', (0.10, 0.07, 0.05), 0.0, 0.9)
# cockpit: shared texture, one fallback color per material for the export
for name, color in (('Fabric', (0.55, 0.43, 0.23)), ('Sheet', (0.45, 0.45, 0.44)),
                    ('Leather', (0.09, 0.032, 0.013)), ('Wood', (0.47, 0.26, 0.10)),
                    ('Panel', (0.011, 0.010, 0.010)),
                    ('Dial', (0.77, 0.73, 0.60))):
    textured_material('Cockpit_' + name, 'cockpit', color)
material('Frame', (0.40, 0.31, 0.17), 0.0, 0.55)           # painted sand color
material('Brass', (0.62, 0.42, 0.16), 1.0, 0.30)
material('Copper', (0.60, 0.27, 0.13), 1.0, 0.35)
material('Grip', (0.022, 0.015, 0.012), 0.0, 0.35)
material('Glass', (0.80, 0.86, 0.86), 0.0, 0.05)
glass = next(n for n in MATERIAL['Glass'].node_tree.nodes
             if n.type == 'BSDF_PRINCIPLED')
glass.inputs['Alpha'].default_value = 0.25

ROOT = bpy.data.objects.new('Fokker_E3', None)
ROOT.empty_display_size = 0.5
bpy.context.collection.objects.link(ROOT)
for name, text in (('Warp', '+1 = roll right'),
                   ('Elevator', '+1 = pull, nose up'),
                   ('Rudder', '+1 = right')):
    ROOT[name] = 0.0
    ROOT.id_properties_ui(name).update(min=-1.0, max=1.0, description=text)

fuselage()
cowling()
wing(+1)
wing(-1)
tail()
landing_gear()
rotor()
armament()
pylon()
rigging()
tail_skid()
fuselage_parts()
cockpit()
uvs()
bpy.context.view_layer.update()
run_checks()

# start view: obliquely from the front left onto the aircraft
for screen in bpy.data.screens:
    for region in screen.areas:
        if region.type == 'VIEW_3D':
            room = region.spaces.active
            room.shading.color_type = 'TEXTURE'
            room.shading.type = 'MATERIAL'
            view = room.region_3d
            view.view_perspective = 'PERSP'
            view.view_location = (0, 2.3, -0.2)
            view.view_distance = 13
            view.view_rotation = Euler(
                (math.radians(68), 0, math.radians(35))).to_quaternion()

bpy.ops.wm.save_as_mainfile(filepath=os.path.join(HERE, 'fokker_e3.blend'))
# texture paths relative to the .blend, so the folder can be moved
bpy.ops.file.make_paths_relative()
bpy.ops.wm.save_mainfile()
