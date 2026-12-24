"""Paints the textures for cowling, propeller, wheels and tail skid.

Usage:   python paint_parts.py     (needs Pillow and numpy, before the build)
Result:  textures/parts_color.png, parts_normal.png, parts_orm.png
Colors after photos from 1915/16, see MEASUREMENTS.md.
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'common'))
sys.dont_write_bytecode = True
import propeller_shape as pf
from atlas import PARTS_SIZE, PARTS
from painting import Canvas

N = 4096
S = pf.PX_PER_M
PLY = 0.019                    # thickness of one wood layer in the propeller (m), assumption
MARGIN = 0.02
L = Canvas(PARTS_SIZE, N, (60, 60, 62), 1917)
color, height, rough, metal = L.color, L.height, L.rough, L.metal
soft = L.soft
cloud = 0.6 * L.noise(14) + 0.4 * L.noise(60)
fine = L.rng.standard_normal((N, N)).astype(np.float32)
# Wood grain: stretched lengthwise (U); coarse growth rings and fine pores
rings = L.noise(9, 330)
pores = L.noise(70, 1900)


def window(name):
    u0, v0, b, h, ox, oy = PARTS[name]
    m = N / PARTS_SIZE
    i0, i1 = int((ox - MARGIN) * m), int((ox + b + MARGIN) * m)
    j0, j1 = int((oy - MARGIN) * m), int((oy + h + MARGIN) * m)
    u = (np.arange(i0, i1) + 0.5) / m - ox + u0
    v = (np.arange(j0, j1) + 0.5) / m - oy + v0
    return (slice(j0, j1), slice(i0, i1)), *np.meshgrid(
        u.astype(np.float32), v.astype(np.float32))


# ---------------------------------------------------------------------- cowling
s, u, v = window('cowling')
swirl = L.swirl(2048)[s]
color[s], metal[s] = (204, 205, 206), 1.0
color[s] *= (1 + 0.055 * swirl + 0.02 * cloud[s])[..., None]
rough[s] = 0.38 + 0.05 * cloud[s] - 0.06 * swirl
band = soft(np.abs(v - 0.0245), 0.017)         # clamping band at the trailing edge
L.blend(s, band, (184, 185, 187))
rough[s] += band * (0.33 - rough[s])
for a in (0.0075, 0.0415):
    L.seam(s, v - a, width=0.003)
for m in (-0.86, 0.86):                         # turnbuckles at the bottom of the band
    d = np.maximum(np.abs(u - m) - 0.055, np.abs(v - 0.0245) - 0.010)
    L.blend(s, soft(d, 0), (92, 93, 95))
    height[s] += 0.003 * soft(d, 0)
    L.seam(s, d, width=0.002)
    for n in (-0.04, 0.04):
        a = np.hypot(u - m - n, v - 0.0245)
        height[s] += 0.002 * soft(a, 0.005)
        color[s] *= (1 - 0.5 * soft(np.abs(a - 0.006), 0.001))[..., None]
# oil and soot run from the engine to the open lower edge
oil = np.clip((np.abs(u) - 0.70) / 0.42, 0, 1) ** 2 * (0.8 + 0.5 * cloud[s])
oil = np.clip(np.maximum(oil, 0.55 * np.clip((v - 0.60) / 0.07, 0, 1)), 0, 1)
color[s] *= 1 - oil[..., None] * np.array([0.36, 0.42, 0.50], np.float32)
rough[s] += 0.12 * oil


# ------------------------------------------------------------------ propeller
def laminated_wood(s, y):
    """y = position along the axis (m): it determines layers and glue lines."""
    k = np.floor(y / PLY).astype(int)
    upright = np.arange(s[0].start, s[0].stop)[:, None]
    column = np.arange(s[1].start, s[1].stop)[None, :]
    # every layer is a different board: shift the grain per layer
    # (mirrored at the image border, otherwise there would be hard jumps)
    row, sp = (N - 1 - np.abs(a % (2 * N) - N + 0.5).astype(int)
               for a in (upright + k * 997, column + k * 1423))
    growth, pore = rings[row, sp], pores[row, sp]
    bright = (k % 2 == 0)[..., None]
    color[s] = np.where(bright, (118, 68, 36), (84, 45, 24))
    color[s] *= (1 + 0.17 * growth + 0.09 * np.minimum(pore, 0.2)
                 + 0.05 * cloud[s])[..., None]
    # distance to the glue line on the surface instead of along the axis
    dv, du = np.gradient(y, PARTS_SIZE / N)
    tilt = np.maximum(np.hypot(du, dv), 0.10)
    ab = np.abs((y / PLY + 0.5) % 1 - 0.5) * PLY / tilt
    color[s] *= (1 - 0.55 * np.clip(1.6 - ab / 0.0009, 0, 1))[..., None]
    rough[s], metal[s] = 0.30 + 0.05 * cloud[s], 0
    height[s] += 0.00004 * np.minimum(pore, 0)   # the lacquer fills the pores


NX0, NX1 = (x / S for x in pf.HUB_X)
for name, front in (('prop_front', True), ('prop_rear', False)):
    s, u, v = window(name)
    c = -v if front else v
    y = pf.blade_y(np.abs(u) * S, c * S, front) / S
    hub = np.hypot(u, c) < pf.HUB_R / S
    y = np.where(hub, (NX0 if front else NX1) + (0.002 if front else -0.002), y)
    laminated_wood(s, y)
    # worn outer leading edge, dulled by sand
    c0 = pf.blade_section(np.abs(u) * S)[0] / S
    sanded = np.clip(1 - (c - c0) / 0.018, 0, 1) * np.clip((u - 0.5) / 0.5, 0, 1)
    rough[s] += 0.35 * sanded
    color[s] *= (1 + 0.20 * sanded)[..., None]
s, u, v = window('prop_hub')
laminated_wood(s, NX0 + v)

# --------------------------------------------------------------------- wheels
FABRIC, TIRE = (188, 174, 142), (112, 107, 99)
for name in ('wheel_outer', 'wheel_inner'):
    s, u, v = window(name)
    r, w = np.hypot(u, v), np.arctan2(v, u)
    color[s] = FABRIC
    rough[s] = 0.80
    # spokes show faintly through the fabric
    sp = np.abs((w * 36 / (2 * np.pi)) % 1 - 0.5) / 36 * 2 * np.pi * r
    imprint = np.exp(-(sp / 0.004) ** 2) * np.clip((r - 0.07) / 0.03, 0, 1) \
        * np.clip((0.212 - r) / 0.01, 0, 1)
    height[s] += 0.0008 * imprint
    color[s] *= (1 + 0.030 * imprint)[..., None]
    ring = soft(np.abs(r - 0.222), 0.011)      # hem laced to the rim
    height[s] += 0.0007 * ring
    color[s] *= (1 - 0.07 * ring)[..., None]
    stitch = soft(np.abs(r - 0.222), 0.0022) \
        * soft(np.abs((w * 90 / (2 * np.pi)) % 1 - 0.5), 0.30)
    color[s] *= (1 - 0.40 * stitch)[..., None]
    # hub with a ring of bolts
    hub = soft(r, 0.058)
    L.blend(s, hub, (96, 97, 99))
    metal[s], rough[s] = hub, rough[s] + hub * (0.42 - rough[s])
    L.seam(s, r - 0.058, width=0.003)
    k = np.abs((w * 6 / (2 * np.pi)) % 1 - 0.5) / 6 * 2 * np.pi * r
    a = np.hypot(k, r - 0.042)
    height[s] += 0.002 * soft(a, 0.005)
    color[s] *= (1 - 0.45 * soft(np.abs(a - 0.006), 0.0012))[..., None]
    # tire from the rim outward
    tire = soft(-r, -0.245)
    L.blend(s, tire, TIRE)
    rough[s] += tire * (0.88 - rough[s])
    for a, b in ((0.245, 0.004), (0.262, 0.002), (0.290, 0.002), (0.345, 0.002)):
        L.seam(s, r - a, width=b, depth=0.0008)
    # dirt: strong on the tire, increasing outward on the disc
    dirt = np.clip((r - 0.15) / 0.20, 0, 1) ** 1.5 * np.clip(0.45 + 0.6 * cloud[s], 0, 1)
    dirt *= 1 - hub
    L.blend(s, 0.55 * dirt, (108, 90, 66))
    # oil streak from the hub outward
    color[s] *= (1 - 0.30 * np.exp(-((r - 0.058) / 0.03) ** 2) * (1 - hub))[..., None]

# ---------------------------------------------------------------------- tail skid
for name in ('skid_side', 'skid_wide'):       # ash wood
    s, u, v = window(name)
    color[s] = (176, 142, 96)
    color[s] *= (1 + 0.16 * rings[s] + 0.10 * np.minimum(pores[s], 0.2))[..., None]
    rough[s] = 0.55
    height[s] += 0.0002 * pores[s]
    dirt = np.clip((u - 0.40) / 0.45, 0, 1) * np.clip(0.55 + 0.6 * cloud[s], 0, 1)
    L.blend(s, 0.65 * dirt, (92, 76, 56))
    rough[s] += 0.25 * dirt
for name in ('shoe_side', 'shoe_wide'):     # steel: rust, bright at the bottom
    s, u, v = window(name)
    color[s], metal[s], rough[s] = (74, 71, 68), 0.9, 0.50
    rust = np.clip(0.35 + 0.9 * cloud[s] + 0.25 * pores[s], 0, 1)
    L.blend(s, 0.6 * rust, (104, 66, 42))
    metal[s] -= 0.6 * rust
    rough[s] += 0.25 * rust
    # scratches run lengthwise
    worn = np.clip(0.55 + 0.7 * rings[s] + 0.3 * pores[s], 0, 1)
    if name == 'shoe_side':
        worn = worn * np.clip((-v - 0.075) / 0.02, 0, 1)
    L.blend(s, worn, (150, 150, 150))
    metal[s] += worn * (1 - metal[s])
    rough[s] += worn * (0.35 - rough[s])

color *= (1 + 0.010 * fine * (1 - metal))[..., None]
L.write(os.path.join(HERE, 'textures'), 'parts')
