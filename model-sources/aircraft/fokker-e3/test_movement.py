"""Checks wing warping, elevator, rudder, wheels, rotor and cockpit.

Usage:   blender.exe --background fokker_e3.blend --python-exit-code 1
             --python test_movement.py
Measures the fully evaluated mesh. The .blend is not changed.
"""
import math
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

O = bpy.data.objects
W = O['Fokker_E3']
failures = []


def check(name, passed, text):
    print(f"  {'ok    ' if passed else 'FAILED'} {name}: {text}")
    if not passed:
        failures.append(name)


def set_controls(**values):
    for k in ('Warp', 'Elevator', 'Rudder'):
        W[k] = float(values.get(k, 0))
    W.update_tag()
    bpy.context.view_layer.update()


def mesh(name):
    """Points (world) and faces in the current state."""
    ob = O[name].evaluated_get(bpy.context.evaluated_depsgraph_get())
    me = ob.to_mesh()
    co = np.empty(len(me.vertices) * 3)
    me.vertices.foreach_get('co', co)
    m = np.array(ob.matrix_world)
    fl = [tuple(p.vertices) for p in me.polygons]
    ob.to_mesh_clear()
    return co.reshape(-1, 3) @ m[:3, :3].T + m[:3, 3], fl


def tree(n):
    return BVHTree.FromPolygons([Vector(p) for p in n[0]], n[1])


def axis_distance(a, b, point, axis):
    """Per contact: distance of the closer of the two faces from the axis."""
    def shift(n, i):
        d = n[0][list(n[1][i])].mean(axis=0) - point
        return np.linalg.norm(d - (d @ axis) * axis)
    return [min(shift(a, i), shift(b, j)) for i, j in tree(a).overlap(tree(b))]


def touching(a, b):
    """Places where the meshes a and b intersect."""
    pairs = tree(a).overlap(tree(b))
    return np.array([a[0][list(a[1][i])].mean(axis=0) for i, _ in pairs]
                    ).reshape(-1, 3)


def islands(n):
    """Connected pieces of a mesh as lists of point numbers."""
    k = np.arange(len(n[0]))

    def root(i):
        while k[i] != i:
            k[i] = k[k[i]]
            i = k[i]
        return i
    for f in n[1]:
        for i in f[1:]:
            k[root(i)] = root(f[0])
    w = np.array([root(i) for i in range(len(k))])
    return [np.flatnonzero(w == i) for i in np.unique(w)]


STEPS = (-1, -0.5, 0, 0.5, 1)

# ------------------------------------------------------------------ wing warping
print('\nWING WARPING')
set_controls()
neutral = {n: mesh(n) for n in ('Wing_left', 'Wing_right',
                                'Rigging_rear', 'Rigging_front')}
for n in neutral:
    base = np.array([O[n].matrix_world @ v.co for v in O[n].data.vertices])
    check(f'rest position of {n}', np.abs(base - neutral[n][0]).max() < 1e-6, 'unchanged')
parts = islands(neutral['Rigging_rear'])
length = [np.ptp(neutral['Rigging_rear'][0][t], axis=0).max() for t in parts]
cables = [t for t, l in zip(parts, length) if l > 0.2]
fittings = [t for t, l in zip(parts, length) if l <= 0.2]
check('rear rigging parts', (len(cables), len(fittings)) == (10, 8),
      f'{len(cables)} wires, {len(fittings)} fittings')


def ends(p, t):
    """Axis ends of a wire: outer side (wing) and inner side."""
    q = p[t]
    d = np.linalg.svd(q - q.mean(axis=0), full_matrices=False)[2][0]
    s = (q - q.mean(axis=0)) @ d
    e = [q[s < s.min() + 0.002].mean(axis=0), q[s > s.max() - 0.002].mean(axis=0)]
    return sorted(e, key=lambda v: -abs(v[0]))


state = {}
for w in STEPS:
    set_controls(Warp=w)
    state[w] = {n: mesh(n) for n in neutral}
rear0 = neutral['Rigging_rear'][0]
for side, n in ((1, 'Wing_left'), (-1, 'Wing_right')):
    p0 = neutral[n][0]
    outer = np.abs(p0[:, 0]) > 4.0
    te = np.flatnonzero(outer)[p0[outer, 1].argmax()]
    lift = {w: (state[w][n][0] - p0)[te, 2] * 100 for w in STEPS}
    check(f'{n} direction', lift[1] * side < -5 and lift[-1] * side > 5,
          'outer trailing edge ' + ', '.join(f'{w:+g}: {h:+.1f} cm' for w, h in lift.items()))
    root = np.abs(p0[:, 0]) < 0.345
    check(f'{n} root fixed', max(np.abs(state[w][n][0] - p0)[root].max()
                                 for w in STEPS) < 1e-4, 'stays on the fuselage')
    # ribs: every section may only rotate, not deform
    dev = 0
    for x in np.unique(np.round(p0[:, 0], 4)):
        i = np.flatnonzero(np.abs(p0[:, 0] - x) < 1e-4)
        for w in STEPS:
            q = state[w][n][0]
            dev = max(dev, abs(np.linalg.norm(q[i] - q[i[0]], axis=1)
                               - np.linalg.norm(p0[i] - p0[i[0]], axis=1)).max())
    check(f'{n} rib shape', dev < 0.004, f'largest change in length {dev * 1000:.1f} mm')
mirror = np.abs(np.sort(state[1]['Wing_left'][0][:, 2])
                - np.sort(state[-1]['Wing_right'][0][:, 2])).max()
check('left/right mirrored', mirror < 1e-4, f'{mirror * 1000:.3f} mm')
front = max(np.abs(state[w]['Rigging_front'][0] - neutral['Rigging_front'][0]).max()
            for w in STEPS)
check('front wires', front == 0, 'do not move')

largest, tip, thick = 0, 0, 0
for w in STEPS:
    p = state[w]['Rigging_rear'][0]
    fl = {s: tree(state[w][n]) for s, n in ((1, 'Wing_left'), (-1, 'Wing_right'))}
    fl0 = {s: tree(neutral[n]) for s, n in ((1, 'Wing_left'), (-1, 'Wing_right'))}
    for t in fittings:
        s = 1 if rear0[t[0], 0] > 0 else -1
        largest = max(largest, max(abs(fl[s].find_nearest(Vector(p[i]))[3]
                                       - fl0[s].find_nearest(Vector(rear0[i]))[3])
                                   for i in t))
    for t in cables:
        a0, b0 = ends(rear0, t)
        a, b = ends(p, t)
        tip = max(tip, np.linalg.norm(b - b0))
        if abs(a0[0]) > 1:
            s = 1 if a0[0] > 0 else -1
            largest = max(largest, abs(fl[s].find_nearest(Vector(a))[3]
                                       - fl0[s].find_nearest(Vector(a0))[3]))
        q, d = p[t] - a, (b - a) / np.linalg.norm(b - a)
        thick = max(thick, np.linalg.norm(q - np.outer(q @ d, d), axis=1).max())
check('wires stay on the wing', largest < 0.002,
      f'largest deviation at the fitting {largest * 1000:.2f} mm')
check('wires stay on pylon and apex', tip < 0.001, f'{tip * 1000:.2f} mm')
check('wires stay straight', thick < 0.0125,
      f'largest radius {thick * 1000:.1f} mm (turnbuckle 11.3)')
print('  Change in length at +1 (cable runs over the pylon or the lower apex):')
for t in cables:
    a0, b0 = ends(rear0, t)
    if abs(a0[0]) > 1:
        a, b = ends(state[1]['Rigging_rear'][0], t)
        print(f"    {'left  ' if a0[0] > 0 else 'right'} {'inner' if abs(a0[0]) < 2.8 else 'outer'}"
              f" {'top   ' if b0[2] > 0 else 'bottom'} {np.linalg.norm(a0 - b0):.3f} m "
              f'{(np.linalg.norm(a - b) - np.linalg.norm(a0 - b0)) * 1000:+.0f} mm')
set_controls()
fixed = {n: mesh(n) for n in ('Fuselage', 'Landing_gear', 'Wheel_left', 'Wheel_right',
                              'MG', 'Ammunition_box', 'Cockpit_coaming')}
for n, f in fixed.items():
    before = len(touching(neutral['Rigging_rear'], f))
    now = max(len(touching(state[w]['Rigging_rear'], f)) for w in STEPS)
    if now or before:
        check(f'wires against {n}', now <= before, f'intersections {before} -> {now}')

# --------------------------------------------------------------------- control surfaces
print('\nELEVATOR AND RUDDER')
set_controls()
h0, s0, cable0 = mesh('Tailplane'), mesh('Vertical_tail'), mesh('Control_cables')
set_controls(Elevator=1, Rudder=1)
h1, s1 = mesh('Tailplane'), mesh('Vertical_tail')
i, j = h0[0][:, 1].argmax(), s0[0][:, 1].argmax()
check('elevator pull', h1[0][i, 2] > h0[0][i, 2],
      f'trailing edge {100 * (h1[0][i, 2] - h0[0][i, 2]):+.1f} cm up')
check('rudder right', s1[0][j, 0] < s0[0][j, 0],
      f'trailing edge {100 * (s1[0][j, 0] - s0[0][j, 0]):+.1f} cm (right = -X)')


def rotation_axis(p0, p1, a, b):
    """Fixed point of the rotation in the plane (a, b), estimated from the points."""
    A, B = p0[:, [a, b]], p1[:, [a, b]]
    ma, mb = A.mean(axis=0), B.mean(axis=0)
    u, _, vt = np.linalg.svd((A - ma).T @ (B - mb))
    R = vt.T @ np.diag([1, np.sign(np.linalg.det(vt.T @ u.T))]) @ u.T
    return np.linalg.solve(np.eye(2) - R, mb - R @ ma), math.degrees(math.atan2(R[1, 0], R[0, 0]))


def tube_center(n, obj, a, b):
    """Center of the transverse axle tube, from the steel parts of the surface."""
    me = O[obj].data
    probe = [v for p in me.polygons if p.material_index == 1 for v in p.vertices]
    q = n[0][sorted(set(probe))]
    q = q[np.abs(q[:, 0]) > np.abs(q[:, 0]).max() - 1e-3]
    return q[:, [a, b]].mean(axis=0)


axis, w = rotation_axis(h0[0], h1[0], 1, 2)
dev = np.linalg.norm(axis - tube_center(h0, 'Tailplane', 1, 2))
check('elevator pivot', dev < 0.001, f'{dev * 1000:.2f} mm off the tube axis, {w:.1f} degrees')
axis, w = rotation_axis(s0[0], s1[0], 0, 1)
print(f'  Rudder turns at x {axis[0]:.4f}, y {axis[1]:.4f} by {w:.1f} degrees')
edge = s0[0][s0[0][:, 2] < -0.15]
check('rudder pivot', abs(axis[0]) < 1e-3 and abs(axis[1] - edge[:, 1].min() - 0.009) < 0.001,
      f'{1000 * (axis[1] - edge[:, 1].min()):.0f} mm behind the leading edge, tube center = 9 mm')

contacts_by_pair, outside, cable_shift = {}, [], 0
neighbors = {n: mesh(n) for n in ('Fuselage', 'Tail_skid')}
horns0 = {}
for a in STEPS:
    for b in STEPS:
        set_controls(Elevator=a, Rudder=b)
        h, s, cable = mesh('Tailplane'), mesh('Vertical_tail'), mesh('Control_cables')
        hy, sy = (np.array([0, *O[n].matrix_world.translation[1:]])
                  for n in ('Tailplane', 'Vertical_tail'))
        for pair, (x, y) in {'elevator/rudder': (h, s),
                             'elevator/fuselage': (h, neighbors['Fuselage']),
                             'elevator/tail skid': (h, neighbors['Tail_skid']),
                             'rudder/fuselage': (s, neighbors['Fuselage']),
                             'rudder/tail skid': (s, neighbors['Tail_skid'])}.items():
            p, d = (hy, (1, 0, 0)) if x is h else (sy, (0, 0, 1))
            contacts_by_pair.setdefault(pair, {})[a, b] = axis_distance(x, y, p, np.array(d, float))
        bh, bs = tree(h), tree(s)
        for k, t in enumerate(islands(cable0)):
            q = cable[0][t]
            end = q[cable0[0][t][:, 1] > cable0[0][t][:, 1].max() - 0.004].mean(axis=0)
            spot, nrm, _, d = min((x.find_nearest(Vector(end)) for x in (bh, bs)),
                                  key=lambda e: e[3])
            if (Vector(end) - spot).dot(nrm) > 0:
                outside.append((k, a, b, d))
            horns0.setdefault(k, {})[a, b] = d
cable_shift = max(abs(v - d[0, 0]) for d in horns0.values() for v in d.values())
check('control cables end in the horn', len(horns0) == 6 and not outside,
      f'6 cables x 25 poses, end moves at most {cable_shift * 1000:.1f} mm inside the horn')
for pair, d in contacts_by_pair.items():
    everything = [w for l in d.values() for w in l]
    check(pair, not everything or max(everything) < 0.03, 'no contact' if not everything else
          f'contact only in the bearing, up to {max(everything) * 1000:.0f} mm around the pivot axis')

# --------------------------------------------------------------------- wheels
print('\nWHEELS')
set_controls()
fw = mesh('Landing_gear')
for n in ('Wheel_left', 'Wheel_right'):
    ob = O[n]
    begin, lowest, contacts = ob.rotation_euler.x, [], []
    for g in range(0, 360, 9):
        ob.rotation_euler.x = begin + math.radians(g)
        bpy.context.view_layer.update()
        r = mesh(n)
        lowest.append(r[0][:, 2].min())
        contacts.append(touching(r, fw))
    ob.rotation_euler.x = begin
    bpy.context.view_layer.update()
    r = mesh(n)
    axis = np.array(ob.matrix_world)[:3, 0]
    d = r[0] - np.array(ob.matrix_world.translation)
    radius_all = np.linalg.norm(d - np.outer(d @ axis, axis), axis=1)
    outer = radius_all[radius_all > radius_all.max() - 0.0005]
    check(f'{n} runs true', np.ptp(lowest) < 0.001 and np.ptp(outer) < 1e-4,
          f'lowest point varies by {np.ptp(lowest) * 1000:.2f} mm, radius {radius_all.max():.4f} m')
    everything = np.concatenate(contacts)
    e = everything - np.array(ob.matrix_world.translation)
    far = np.linalg.norm(e - np.outer(e @ axis, axis), axis=1)
    check(f'{n} against landing gear', len(far) == 0 or far.max() < 0.06,
          f'contact only at the hub, up to {far.max() * 1000 if len(far) else 0:.0f} mm around the axle')

# ---------------------------------------------------------------------- rotor
print('\nROTOR')
rotor = O['Rotor']
set_controls()
prop0, engine0 = mesh('Propeller'), mesh('Engine')
others = {o.name: tree(mesh(o.name)) for o in O
          if o.type == 'MESH' and o.name not in ('Engine', 'Propeller')}
hits = {}
lowest = 9
for g in np.arange(0, 180, 2.5):
    rotor.rotation_euler.y = math.radians(g)
    bpy.context.view_layer.update()
    for part in ('Engine', 'Propeller'):
        n = mesh(part)
        b = tree(n)
        if part == 'Propeller':
            lowest = min(lowest, n[0][:, 2].min())
        for name, x in others.items():
            k = b.overlap(x)
            if k:
                hits.setdefault((part, name), []).append(
                    (g, len(k), n[0][list(n[1][k[0][0]])].mean(axis=0)))
rotor.rotation_euler.y = math.radians(90)
bpy.context.view_layer.update()
for part, before in (('Engine', engine0), ('Propeller', prop0)):
    a, w = rotation_axis(before[0], mesh(part)[0], 0, 2)
    check(f'{part} turns about the engine axis', np.abs(a).max() < 1e-4 and abs(abs(w) - 90) < 1e-3,
          f'axis x {a[0] * 1000:.3f} mm, z {a[1] * 1000:.3f} mm, {abs(w):.2f} degrees')
rotor.rotation_euler.y = 0
bpy.context.view_layer.update()
r = np.hypot(prop0[0][:, 0], prop0[0][:, 2])
sides = [r[(prop0[0][:, 0] * v > 0.3)].max() for v in (1, -1)]
check('propeller balanced', abs(sides[0] - sides[1]) < 1e-4,
      f'blade lengths {sides[0]:.4f} / {sides[1]:.4f} m')
check('rotor clear', not hits, 'no contact in 72 poses' if not hits else '')
for (part, name), l in hits.items():
    print(f'    {part}/{name}: in {len(l)} poses, e.g. {l[0][0]:.1f} degrees at', np.round(l[0][2], 3))
floor = min(mesh(n)[0][:, 2].min() for n in ('Wheel_left', 'Wheel_right'))
print(f'  Propeller ground clearance with the fuselage level: {lowest - floor:.2f} m')
cowling = others['Cowling']
n = mesh('Engine')
print(f"  Smallest engine/cowling distance: "
      f"{min(cowling.find_nearest(Vector(p))[3] for p in n[0]) * 1000:.0f} mm")

# -------------------------------------------------------------------- cockpit
print('\nCOCKPIT')
FIXED = ['Fuselage', 'Cockpit_coaming', 'Cockpit_Frame', 'Cockpit_Floor', 'Cockpit_Tanks',
         'Cockpit_Instruments', 'Cockpit_Seat', 'MG', 'Pylon',
         'Ammunition_box']
set_controls()
fixed = {n: mesh(n) for n in FIXED}
trees = {n: tree(x) for n, x in fixed.items()}
k0, f0 = mesh('Stick'), mesh('Rudder_bar')
joint = np.array(O['Stick'].matrix_world.translation)
near, collisions, loose = {}, {}, []


def measure(part, n, where_, beyond=0.0):
    """Intersections and smallest distance to all fixed parts."""
    p = [q for q in n[0] if np.linalg.norm(q - joint) > beyond]
    b = tree(n)
    for name, x in trees.items():
        for i, _ in b.overlap(x):
            if np.linalg.norm(n[0][list(n[1][i])].mean(axis=0) - joint) > beyond:
                collisions.setdefault((part, name), where_)
        d = min(x.find_nearest(Vector(q))[3] for q in p)
        near[part, name] = min(near.get((part, name), (9,)), (d, where_))


def cable_in_part(which, n, where_):
    """The front end of the cockpit cables must stay inside the moving part."""
    p, b = mesh('Cockpit_cables')[0], tree(n)
    for t in which:
        q0 = cable_rest[t]
        end = p[t][q0[:, 1] < q0[:, 1].min() + 0.004].mean(axis=0)
        spot, nrm, _, d = b.find_nearest(Vector(end))
        if (Vector(end) - spot).dot(nrm) > 0.0005:
            loose.append((where_, round(d * 1000, 1)))


cable_rest, strands = mesh('Cockpit_cables')[0], islands(mesh('Cockpit_cables'))
front_y = [cable_rest[t][:, 1].min() for t in strands]
bar_cables = [t for t, y in zip(strands, front_y) if y < 0.2]
elevator_cable = [t for t, y in zip(strands, front_y)
                  if y > 0.2 and cable_rest[t][cable_rest[t][:, 1].argmin(), 2] > joint[2] + 0.05]
check('Cockpit_cables', (len(bar_cables), len(elevator_cable)) == (2, 1), '2 on the rudder bar, 1 on the stick')
for a in STEPS:
    for v in STEPS:
        set_controls(Elevator=a, Warp=v)
        n = mesh('Stick')
        measure('Stick', n, (a, v), 0.05)
        if v == 0:
            cable_in_part(elevator_cable, n, (a, v))
for s in STEPS:
    set_controls(Rudder=s)
    n = mesh('Rudder_bar')
    measure('Rudder_bar', n, s)
    cable_in_part(bar_cables, n, s)
set_controls(Elevator=1)
head = k0[0][:, 2].argmax()
d = mesh('Stick')[0][head] - k0[0][head]
check('stick pull', d[1] > 0.05, f'head {d[1] * 100:+.1f} cm toward the pilot')
set_controls(Warp=1)
d = mesh('Stick')[0][head] - k0[0][head]
check('stick right', d[0] < -0.05, f'head {d[0] * 100:+.1f} cm (right = -X)')
set_controls(Rudder=1)
right = f0[0][:, 0].argmin()
d = mesh('Rudder_bar')[0][right] - f0[0][right]
check('rudder bar right', d[1] < -0.03, f'right foot {-d[1] * 100:+.1f} cm forward')
set_controls()
for part in ('Stick', 'Rudder_bar'):
    s = {n: w for (t, n), w in collisions.items() if t == part}
    d, name, where_ = min((v[0], n, v[1]) for (t, n), v in near.items() if t == part)
    check(f'{part} clear', not s, f'smallest distance {d * 1000:.0f} mm to {name} at {where_}'
          if not s else f'hits {s}')
check('cables attached to stick and rudder bar', not loose, str(loose[:3]) if loose else 'all poses')
n = mesh('Compass')
set_controls(Warp=1)
shift = np.abs(mesh('Compass')[0] - n[0]).max()
set_controls()
check('compass moves with the wing', 0.0005 < shift < 0.02, f'{shift * 1000:.1f} mm')
# the pilot's view: instruments must not be hidden
eye = O['Pilot_eye'].matrix_world.translation
sight = {n: tree(mesh(n)) for n in FIXED + ['Stick']}
for name, length in (('pressure gauge', .0275), ('altimeter', .034)):
    me = O['Cockpit_Instruments'].data
    slot = me.materials.find('Cockpit_Dial')
    fl = [p for p in me.polygons if p.material_index == slot and len(p.vertices) > 10]
    spots = {}
    for p in fl:
        spots.setdefault(round(math.sqrt(p.area / math.pi), 3), []).append(p)
    p = max(min(spots.values(), key=lambda l: abs(math.sqrt(l[0].area / math.pi) - length)),
            key=lambda p: p.normal.dot((eye - p.center).normalized()))
    free = 0
    for q in [p.center] + [p.center.lerp(me.vertices[i].co, 0.7) for i in p.vertices]:
        r = eye - q
        hit = [k for k, b in sight.items()
               if b.ray_cast(q + p.normal * 0.0015, r.normalized(), r.length - 0.01)[0]]
        free += not hit
    share = free / (len(p.vertices) + 1)
    check(f'{name} readable', share > 0.9, f'{100 * share:.0f} % visible from the pilot eye')

# Needles: clear of dial, ring and everything else over the full travel, resting on the first mark
surroundings = tree(mesh('Cockpit_Instruments'))
for name in ('Needle_Gauge', 'Needle_Altimeter'):
    o = O[name]
    n = -Vector(o['Axis'])
    m = o.matrix_world.translation
    p0, fl = mesh(name)
    collides = 0
    for i in range(41):
        w = -math.radians(o['Travel']) * i / 40      # clockwise from the front
        r = Matrix.Rotation(w, 3, n)
        q = np.array([tuple(r @ (Vector(p) - m) + m) for p in p0])
        collides += len(tree((q, fl)).overlap(surroundings))
    distance = min((Vector(p) - m).dot(n) for p in p0)
    check(f'{name} clear', collides == 0 and 0 < distance < 0.002,
          f'{o["Travel"]:.0f} degrees, {distance * 1000:.1f} mm above the dial, {collides} contacts')
    tip = max((Vector(p) - m for p in p0), key=lambda v: v.length)
    right = Vector((0, 0, 1)).cross(n).normalized()
    angle = math.degrees(math.atan2(tip.dot(right), tip.dot(n.cross(right))))
    expected = {'Needle_Gauge': -130, 'Needle_Altimeter': 0}[name]
    check(f'{name} rests at zero', abs(angle - expected) < 0.5, f'{angle:.1f} degrees')

# Compass: the curved upper wing surface must not cover the card, not even when warped.
highest = -1.0
for w in (-1, 0, 1):
    set_controls(Warp=w)
    me = O['Compass_card'].data
    card_face = max((p for p in me.polygons
                     if p.normal.z > 0.5), key=lambda p: p.area)
    v = mesh('Compass_card')[0]
    corners = [Vector(v[i]) for i in card_face.vertices]
    c = sum(corners, Vector()) / len(corners)
    n = (corners[0] - c).cross(corners[7] - c).normalized()
    n = n if n.z > 0 else -n
    wing = tree(mesh('Wing_right'))
    for e in corners:
        for f in (0.25, 0.5, 0.75, 0.98):
            p = c.lerp(e, f)
            t = wing.ray_cast(p + n * 0.03, -n)
            highest = max(highest, 0.03 - t[3]) if t[0] is not None else highest
set_controls()
check('compass card is exposed', highest < -0.0005, f'wing {-1000 * highest:.1f} mm below')
# Card: turns freely in the bowl in every warp position, centered and in one plane
o = O['Compass_card']
collides, runout, lift = 0, 0.0, []
for w in (-1, 0, 1):
    set_controls(Warp=w)
    p0, fl = mesh('Compass_card')
    top = np.array(p0)[len(p0) // 2:]
    m = Vector(top.mean(axis=0))
    n = (Vector(top[0]) - m).cross(Vector(top[7]) - m).normalized()
    n = n if n.z > 0 else -n
    r = np.array([(Vector(p) - m).length for p in top])
    runout = max(runout, r.max() - r.min(), max(abs((Vector(p) - m).dot(n)) for p in top))
    bowl = tree(mesh('Compass'))
    lift.append(bowl.ray_cast(m - n * 0.0021, -n)[3])
    for i in range(24):
        q = Matrix.Rotation(math.radians(15 * i), 3, n)
        collides += len(tree((np.array([tuple(q @ (Vector(p) - m) + m) for p in p0]), fl)).overlap(bowl))
set_controls()
check('compass card turns freely', collides == 0 and runout < 0.0005 and None not in lift and o['Travel'] == 360,
      f'{collides} contacts, runout {runout * 1000:.2f} mm')
# Nothing from outside may poke through the wall into the cockpit: points on all edges of the
# other parts (every 4 mm) must not lie in front of the inner wall.
fuselage = tree(mesh('Fuselage'))
intruding = {}
checked = 0
for o in [o for o in bpy.data.objects if o.type == 'MESH']:
    if o.name.startswith(('Cockpit', 'Needle', 'Stick', 'Rudder_bar', 'Warping_shaft', 'Fuselage')):
        continue
    v = mesh(o.name)[0]
    edges = np.array([e.vertices for e in o.data.edges])
    p, q = v[edges[:, 0]], v[edges[:, 1]]
    n = np.maximum(np.ceil(np.linalg.norm(q - p, axis=1) / 0.004).astype(int), 1)
    k = np.repeat(np.arange(len(n)), n + 1)
    t = (np.arange(len(k)) - np.repeat(np.cumsum(n + 1) - (n + 1), n + 1)) / n[k]
    probe = p[k] + (q - p)[k] * t[:, None]
    near = (np.abs(probe[:, 0]) < 0.345) & (probe[:, 1] > -0.13) & (probe[:, 1] < 1.33) & \
          (probe[:, 2] > -0.37) & (probe[:, 2] < 0.20)
    for x, y, z in probe[near]:
        checked += 1
        wall = fuselage.ray_cast(Vector((0, y, z)), Vector((math.copysign(1, x), 0, 0)))
        if wall[0] is not None and wall[3] > abs(x) + 0.0005:
            intruding[o.name] = max(intruding.get(o.name, 0), wall[3] - abs(x))
check('nothing pokes through the cockpit wall', checked > 100 and not intruding, f'{checked} points, ' + (
    ', '.join(f'{n} {1000 * w:.0f} mm' for n, w in intruding.items()) or 'all outside'))

print('\nRESULT:', 'all passed' if not failures else 'FAILED: ' + ', '.join(failures))
sys.stdout.flush()
if failures:
    raise SystemExit(1)
