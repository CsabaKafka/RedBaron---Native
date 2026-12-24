"""Shared layout of the texture "covering" (wing, fuselage, tail).

Used by build_fokker_e3.py (UVs) and paint_covering.py (images).
All values in meters; the texture square measures ATLAS_SIZE x ATLAS_SIZE.
"""
ATLAS_SIZE = 8.8
PX_PER_M = 330.0
SIDE_X0 = 767.5  # side view: wing leading edge
PLAN_X0 = 759.5  # plan view: same place

# Name: (U axis, V axis, U minimum, V minimum, width, height, place x, place y)
# Axes as (index 0..2, sign); U x V points outward, so nothing is mirrored.
X, Y, Z = 0, 1, 2
FIELDS = {
    'wing_l_top':  ((X, 1), (Y, 1), 0.330, 0.000, 4.61, 1.80, 0.10, 0.04),
    'wing_r_top':  ((X, 1), (Y, 1), -4.94, 0.000, 4.61, 1.80, 0.10, 1.92),
    'wing_l_bottom': ((X, 1), (Y, -1), 0.330, -1.80, 4.61, 1.80, 0.10, 3.80),
    'wing_r_bottom': ((X, 1), (Y, -1), -4.94, -1.80, 4.61, 1.80, 0.10, 5.68),
    'frame_front':      ((X, 1), (Z, 1), -0.540, -0.43, 1.08, 0.97, 0.10, 7.60),
    'fuselage_end':       ((X, -1), (Z, 1), -0.260, -0.10, 0.52, 0.20, 1.30, 7.60),
    'root_rib':     ((Y, 1), (Z, 1), 0.000, -0.10, 1.80, 0.30, 2.00, 7.60),
    'tip_cap':       ((Y, 1), (Z, 1), 0.000, -0.10, 1.80, 0.30, 2.00, 8.00),
    'tailplane_top':        ((X, 1), (Y, 1), -1.440, 5.38, 2.88, 0.80, 4.78, 0.04),
    'tailplane_bottom':       ((X, 1), (Y, -1), -1.440, -6.18, 2.88, 0.80, 4.78, 0.88),
    'fin_left':       ((Y, 1), (Z, 1), 5.340, -0.345, 0.95, 1.04, 4.78, 1.72),
    'fin_right':      ((Y, -1), (Z, 1), -6.290, -0.345, 0.95, 1.04, 5.77, 1.72),
    'fuselage_left':     ((Z, -1), (Y, 1), -0.530, -0.24, 0.96, 5.95, 4.78, 2.81),
    'fuselage_right':    ((Z, 1), (Y, 1), -0.430, -0.24, 0.96, 5.95, 5.78, 2.81),
    'fuselage_top':      ((X, 1), (Y, 1), -0.410, -0.24, 0.82, 5.95, 6.78, 2.81),
    'fuselage_bottom':     ((X, -1), (Y, 1), -0.500, -0.24, 1.00, 5.95, 7.64, 2.81),
}


def field(obj, n, center):
    """Field responsible for a face (normal and center in world coordinates)."""
    if obj.startswith('Wing'):
        if abs(n[0]) > 0.9:
            return 'root_rib' if abs(center[0]) < 2 else 'tip_cap'
        return f"wing_{'l' if center[0] > 0 else 'r'}_{'top' if n[2] >= 0 else 'bottom'}"
    if obj == 'Tailplane':
        return 'tailplane_top' if n[2] >= 0 else 'tailplane_bottom'
    if obj == 'Vertical_tail':
        return 'fin_left' if n[0] >= 0 else 'fin_right'
    if abs(n[1]) > 0.8:
        return 'frame_front' if center[1] < 1 else 'fuselage_end'
    if abs(n[0]) >= abs(n[2]):
        return 'fuselage_left' if n[0] > 0 else 'fuselage_right'
    return 'fuselage_top' if n[2] > 0 else 'fuselage_bottom'


def uv(name, p):
    (ua, us), (va, vs), u0, v0, _, _, ox, oy = FIELDS[name]
    return ((p[ua] * us - u0 + ox) / ATLAS_SIZE, (p[va] * vs - v0 + oy) / ATLAS_SIZE)


# ------------------------------------------------- second texture: "parts"
# Cowling, propeller, wheels and skid, unrolled in meters on the surface.
PARTS_SIZE = 2.4
COWL_R = 176.0 / PX_PER_M

# Name: (U minimum, V minimum, width, height, place x, place y)
PARTS = {
    'cowling':       (-1.10, 0.00, 2.20, 0.68, 0.05, 0.04),  # circumference, from the trailing edge
    'prop_front':   (-0.13, -0.12, 1.29, 0.28, 0.05, 0.79),  # length, -blade chord
    'prop_rear': (-0.13, -0.16, 1.29, 0.28, 0.05, 1.13),     # length, blade chord
    'prop_hub':   (-0.36, -0.01, 0.72, 0.16, 1.42, 0.79),    # circumference, length
    'skid_side':  (-0.02, -0.08, 0.90, 0.16, 1.42, 1.02),    # along, up
    'skid_wide':  (-0.02, -0.03, 0.90, 0.06, 1.42, 1.24),    # along, across
    'shoe_side': (0.54, -0.14, 0.30, 0.16, 1.42, 1.36),
    'shoe_wide': (0.54, -0.03, 0.30, 0.06, 1.78, 1.36),
    'wheel_outer':  (-0.38, -0.38, 0.76, 0.76, 0.05, 1.59),  # radius = path from the axis
    'wheel_inner':   (-0.38, -0.38, 0.76, 0.76, 0.87, 1.59),
}


def uv_part(name, u, v):
    u0, v0, _, _, ox, oy = PARTS[name]
    return (u - u0 + ox) / PARTS_SIZE, (v - v0 + oy) / PARTS_SIZE


# ----------------------------------------------- third texture: "cockpit"
COCKPIT_SIZE = 2.4
# Name: (U minimum, V minimum, width, height, place x, place y, magnification)
# U, V, width and height in meters on the model; the dials are magnified.
COCKPIT = {
    'side':      (-0.16, -0.45, 1.54, 0.98, 0.04, 0.04, 0.60),  # along, up
    'floor':      (0.30, -0.36, 1.10, 0.72, 1.02, 0.04, 0.80),  # along, across
    'compass':    (-0.105, -0.105, 0.21, 0.21, 0.04, 0.68, 3.6),
    'case':     (-0.33, 0.06, 0.50, 0.45, 0.86, 0.68, 1.0),    # -across, up
    'leather':      (-0.40, -0.40, 0.80, 0.80, 1.72, 0.68, 0.80),
    'panel':      (0.13, 0.12, 0.19, 0.29, 1.42, 0.68, 1.40),    # -across, up
    'gauge':  (-0.030, -0.030, 0.06, 0.06, 0.04, 1.50, 7.0),
    'altimeter':      (-0.040, -0.040, 0.08, 0.08, 0.04, 1.94, 5.4),
    'card':       (-0.085, -0.085, 0.17, 0.17, 1.76, 1.42, 3.5),
    'rear_wall':  (-0.36, -0.45, 0.72, 0.90, 1.00, 1.40, 1.0),   # across, up
}

# Needle travel in degrees from the top, clockwise: (first, last scale value)
NEEDLES = {'gauge': (-130, 130), 'altimeter': (0, 300)}
# Radius of the painted dial as a share of half the field width (dial() in paint_cockpit.py)
DIAL_FACE = 0.94


def uv_cockpit(name, u, v):
    u0, v0, _, _, ox, oy, k = COCKPIT[name]
    return ((u - u0) * k + ox) / COCKPIT_SIZE, ((v - v0) * k + oy) / COCKPIT_SIZE
