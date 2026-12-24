"""Paints the textures of the fabric covering after the drawing.

Usage:   python paint_covering.py     (needs Pillow and numpy, before the build)
Result in textures/:
    covering_color.png    base color with crosses and white fields (sRGB)
    covering_normal.png   normal map, OpenGL orientation (+Y)
    covering_orm.png      R = ambient occlusion, G = roughness, B = metal
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'common'))
sys.dont_write_bytecode = True
from atlas import PLAN_X0, FIELDS, PX_PER_M, ATLAS_SIZE, SIDE_X0
from painting import Canvas

N = 4096
MARGIN = 0.018        # the color extends this far (m) beyond the UV borders
CROSSES_BELOW = True  # confirmed by photos, see MEASUREMENTS.md

# --------------------------------------------------- measured values (px of the drawing)
RIBS = [228, 337, 446, 557, 665, 778, 887, 996, 1101, 1209, 1325, 1439]
FALSE_RIBS = [185, 279, 386, 496, 603, 717, 828, 938, 1044, 1151, 1265, 1376]
ROOT = 147          # innermost rib
FRONT_SPAR_X = 850  # x of the plan view, the false ribs end here
WING_PATCH = (762, 1343)
WING_CROSS = (1053, 1052.5, 261)     # x, distance from the center, half size
FUSELAGE_PATCH = (1477, 1716)
FUSELAGE_CROSS = (1595, 1616, 109)         # side view x, y, half size
RUDDER_CROSS = (2686.5, 1525, 108)
TAILPLANE_RIBS = [125, 210, 291, 375]
RUDDER_RIB_Y = 1685.5
FUSELAGE_FRAMES = [1031, 1240, 1490, 1741, 1992, 2243, 2465, 2648]
SHEET_END = 1031
# half arm width over the distance from the center of the cross
ARM_LARGE = [(0, 36), (38, 36), (57, 38.5), (76, 42), (95, 46), (114, 52),
             (133, 59), (152, 68), (171, 77), (190, 89), (209, 101.5),
             (228, 117), (247, 134), (261, 146)]
ARM_SMALL = [(0, 21), (22, 21), (32, 22.5), (40, 24), (48, 27), (56, 30),
             (64, 34), (72, 38.5), (80, 43.5), (88, 49.5), (96, 55.5),
             (104, 64), (109, 69.5)]

FABRIC = (214, 201, 168)
WHITE = (236, 233, 222)
BLACK = (27, 26, 27)
SHEET = (204, 205, 206)

L = Canvas(ATLAS_SIZE, N, FABRIC, 1915)
color, height, rough, metal = L.color, L.height, L.rough, L.metal
soft, blend, rivets, seam = L.soft, L.blend, L.rivets, L.seam
swirl = L.swirl()
cloud = 0.6 * L.noise(28) + 0.4 * L.noise(110)
fine = L.rng.standard_normal((N, N)).astype(np.float32)


def window(name):
    """Section of a field and the world coordinates of its pixels."""
    (ua, us), (va, vs), u0, v0, b, h, ox, oy = FIELDS[name]
    m = N / ATLAS_SIZE
    i0, i1 = int((ox - MARGIN) * m), int((ox + b + MARGIN) * m) + 1
    j0, j1 = int((oy - MARGIN) * m), int((oy + h + MARGIN) * m) + 1
    u = ((np.arange(i0, i1) + 0.5) / m - ox + u0) * us
    v = ((np.arange(j0, j1) + 0.5) / m - oy + v0) * vs
    U, V = np.meshgrid(u.astype(np.float32), v.astype(np.float32))
    return (slice(j0, j1), slice(i0, i1)), {ua: U, va: V}


def sag(x, supports, depth):
    """Fabric sags between the supports and has a crease at them."""
    st = np.asarray(sorted(supports), np.float32)
    i = np.clip(np.searchsorted(st, x) - 1, 0, len(st) - 2)
    l = st[i + 1] - st[i]
    f = np.clip((x - st[i]) / l, 0, 1)
    return -depth * 4 * f * (1 - f) * l / np.diff(st).max()


def strip(s, d, width, *extra):
    """Limit everything to the smallest section with |d| < width."""
    near = np.abs(d) < width
    j, i = np.flatnonzero(near.any(axis=1)), np.flatnonzero(near.any(axis=0))
    if not len(j):
        j = i = np.array([0])
    k = (slice(j[0], j[-1] + 1), slice(i[0], i[-1] + 1))
    target = tuple(slice(a.start + b.start, a.start + b.stop) for a, b in zip(s, k))
    return target, d[k], *(w[k] if isinstance(w, np.ndarray) else w for w in extra)


def rib_tape(s, d, mask=1.0):
    """Glued tape over a rib; d = distance to the rib center (m)."""
    s, d, mask = strip(s, d, 0.025, mask)
    band = soft(np.abs(d), 0.016) * mask
    height[s] += 0.0006 * band
    edge = np.clip(1 - np.abs(np.abs(d) - 0.016) / 0.004, 0, 1) * mask
    color[s] *= (1 + 0.035 * band - 0.09 * edge)[..., None]


def stitching(s, d, along, mask=1.0, step=0.07):
    """Stitching: small stitches along the rib center."""
    s, d, along, mask = strip(s, d, 0.010, along, mask)
    l = np.abs((along / step) % 1 - 0.5) * step
    stitch = soft(np.abs(d), 0.0025) * soft(l, 0.009) * mask
    height[s] += 0.0005 * stitch
    color[s] *= (1 - 0.10 * stitch)[..., None]


def curve(tab):
    """Replace the measured arm widths by a smooth curve."""
    a, w = np.asarray(tab, float).T
    k = np.polyfit(a[1:], w[1:], 4)
    fine_a = np.linspace(a[1], a[-1], 200)
    return [(0, w[0])] + list(zip(fine_a, np.polyval(k, fine_a)))


def cross(s, a, b, tab, half):
    """a, b = distance from the center of the cross (m) along the two arms."""
    ab, w = zip(*curve(tab))
    m = np.zeros_like(a)
    for p, q in ((a, b), (b, a)):
        width = np.interp(np.abs(p) * PX_PER_M, ab, w) / PX_PER_M
        m = np.maximum(m, soft(np.abs(q), width)
                       * soft(np.abs(p), half / PX_PER_M))
    blend(s, m, BLACK)
    rough[s] -= 0.10 * m


# ------------------------------------------------------------------- wing
ribs_m = [r / PX_PER_M for r in RIBS]
false_m = [r / PX_PER_M for r in FALSE_RIBS]
for name in [n for n in FIELDS if n.startswith('wing')]:
    s, w = window(name)
    d, y = np.abs(w[0]), w[1]
    # x of the plan view, chord 596.5 px projected onto 1.791 m
    x = 757 + y / 1.791 * 596.5
    front = np.clip((FRONT_SPAR_X - x) / 20 + 0.5, 0, 1)
    everything = [ROOT / PX_PER_M] + ribs_m + [1626 / PX_PER_M]
    rim = np.clip(np.minimum(y, 1.791 - y) / 0.10, 0, 1)
    rim = rim * (2 - rim)
    height[s] += rim * ((1 - front) * sag(d, everything, 0.0055)
                        + front * sag(d, everything + false_m, 0.0030))
    height[s] += 0.0010 * np.clip(1 - np.abs(x - FRONT_SPAR_X) / 7, 0, 1)
    if name.endswith('top') or CROSSES_BELOW:
        f0, f1 = (f / PX_PER_M for f in WING_PATCH)
        blend(s, soft(np.abs(d - (f0 + f1) / 2), (f1 - f0) / 2), WHITE)
        kx, kd, kh = WING_CROSS
        cross(s, (x - kx) / PX_PER_M, d - kd / PX_PER_M, ARM_LARGE, kh)
    for r in ribs_m + [ROOT / PX_PER_M]:
        rib_tape(s, d - r)
        stitching(s, d - r, y)
    for r in false_m:
        rib_tape(s, d - r, front)
    if name == 'wing_r_top':        # round opening, inner right wing, plan view
        a = np.hypot(x - 1067, d * PX_PER_M - 187.5) / PX_PER_M
        ring = soft(np.abs(a - 0.106), 0.009)
        glass = soft(a, 0.098)
        blend(s, glass, (44, 46, 48))
        blend(s, ring, (120, 112, 92))
        rough[s] += glass * (0.15 - rough[s])
        height[s] += 0.003 * ring
        q = np.maximum(np.abs(x - 1068.5) - 43.5, np.abs(d * PX_PER_M - 188) - 40)
        seam(s, q / PX_PER_M)

# ------------------------------------------------------------- tailplane
for name in ('tailplane_top', 'tailplane_bottom'):
    s, w = window(name)
    d, y = np.abs(w[0]), w[1]
    x = y * PX_PER_M + PLAN_X0
    rim = np.clip(np.minimum(x - 2537, 2797 - x) / 25, 0, 1)
    st = [r / PX_PER_M for r in TAILPLANE_RIBS]
    height[s] += rim * sag(d, [45 / PX_PER_M] + st + [474 / PX_PER_M], 0.004)
    for r in st:
        rib_tape(s, d - r)
        stitching(s, d - r, y)

# ------------------------------------------------------------- vertical tail
for name in ('fin_left', 'fin_right'):
    s, w = window(name)
    x = w[1] * PX_PER_M + SIDE_X0
    yb = 1613.5 + 0.00175 * (x - 560) - w[2] * PX_PER_M
    color[s] = WHITE
    kx, ky, kh = RUDDER_CROSS
    cross(s, (x - kx) / PX_PER_M, (yb - ky) / PX_PER_M, ARM_SMALL, kh)
    rear = np.clip((x - 2651) / 3, 0, 1)
    rib_tape(s, (yb - RUDDER_RIB_Y) / PX_PER_M, rear)
    rib_tape(s, (x - 2651) / PX_PER_M)

# ---------------------------------------------------------------------- fuselage
TOP = [(690, 1487), (1300, 1486.5), (1475, 1490.5), (1650, 1498.5),
       (1800, 1509), (2000, 1526.5), (2200, 1546), (2400, 1572), (2648, 1609)]
BOTTOM = [(690, 1752), (860, 1752), (1200, 1753.5), (1400, 1747.5), (1650, 1733),
          (1900, 1714.5), (2200, 1687.5), (2400, 1666), (2648, 1631)]
WIDTH = [(690, 115), (1008, 115), (1410, 110), (1810, 99.5), (2210, 89),
         (2648, 79)]
for name in ('fuselage_left', 'fuselage_right', 'fuselage_top', 'fuselage_bottom'):
    s, w = window(name)
    x = w[1] * PX_PER_M + SIDE_X0
    side = name in ('fuselage_left', 'fuselage_right')
    if side:
        yb = 1613.5 + 0.00175 * (x - 560) - w[2] * PX_PER_M
        o, u = np.interp(x, *zip(*TOP)), np.interp(x, *zip(*BOTTOM))
        across = np.clip((yb - o) / (u - o), 0, 1)
        edge = np.minimum(yb - o, u - yb) / PX_PER_M
    else:
        b = np.interp(x, *zip(*WIDTH))
        across = np.clip((w[0] * PX_PER_M + b) / (2 * b), 0, 1)
        edge = (b - np.abs(w[0]) * PX_PER_M) / PX_PER_M
    fabric = soft(SHEET_END - x, 0)
    sheet = 1 - fabric
    # fabric between the frames
    height[s] += fabric * 4 * across * (1 - across) * sag(x, FUSELAGE_FRAMES, 0.006)
    if side:
        f0, f1 = FUSELAGE_PATCH
        blend(s, soft(np.abs(x - (f0 + f1) / 2) / PX_PER_M,
                      (f1 - f0) / 2 / PX_PER_M), WHITE)
        kx, ky, kh = FUSELAGE_CROSS
        cross(s, (x - kx) / PX_PER_M, (yb - ky) / PX_PER_M, ARM_SMALL, kh)
    if name != 'fuselage_top':
        stitching(s, edge - 0.02, w[1], fabric, 0.05)
    # sheet metal at the front
    blend(s, sheet, SHEET)
    color[s] *= (1 + 0.055 * swirl[s] * sheet)[..., None]
    metal[s] = np.maximum(metal[s], sheet)
    rough[s] += sheet * (0.38 + 0.05 * cloud[s] - 0.06 * swirl[s] - rough[s])
    seam(s, (x - SHEET_END) / PX_PER_M)
    rivets(s, (x - SHEET_END + 5) / PX_PER_M, across * 0.8, 1.0)
    rivets(s, edge - 0.018, w[1], sheet * (x > 870))
    if name == 'fuselage_left':           # hatch behind the main strut
        q = np.maximum(np.abs(x - 960.5) - 49, np.abs(yb - 1637) - 33) / PX_PER_M
        seam(s, q)
        for nx, ny in ((921, 1657), (1000, 1656)):
            a = np.hypot(x - nx, yb - ny) / PX_PER_M
            height[s] += 0.0015 * np.clip(1 - (a / 0.008) ** 2, 0, 1)
    if name == 'fuselage_bottom':           # oil streaks of the rotary engine
        oil = np.exp(-np.maximum(x - 700, 0) / 420) \
            * np.exp(-(w[0] / 0.20) ** 2) * (0.75 + 0.5 * cloud[s])
        color[s] *= 1 - np.clip(oil, 0, 1)[..., None] \
            * np.array([0.38, 0.45, 0.55], np.float32)

for name in ('frame_front',):
    s, w = window(name)
    color[s], metal[s], rough[s] = SHEET, 1.0, 0.45

# ----------------------------------------------------------- aging, output
fabric_like = 1 - metal
color *= (1 + cloud * (0.030 * fabric_like + 0.018 * metal)
          + fine * 0.010 * fabric_like)[..., None]
height += fine * 0.00003 * fabric_like
rough += 0.04 * cloud * fabric_like

L.write(os.path.join(HERE, 'textures'), 'covering')
