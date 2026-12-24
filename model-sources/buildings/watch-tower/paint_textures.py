"""Paints the atlas of the watch tower: textures/tower_color.png, _normal.png, _orm.png.

Usage: python paint_textures.py
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "..", "common")]
from painting import Canvas
from dimensions import (ATLAS, ATLAS_SIZE, CABIN, HATCH, OVERHANG, WALL_Z0, WIN_BOTTOM, WIN_GAP, WIN_TOP, WIN_W)

N = 4096
# Colors after the original: cabin 124 (108, 84, 60) and 127 (144, 116, 88), top 43 (164, 112, 68), legs 69 (60, 60, 60)
BOARDS = np.array((128, 102, 76), np.float32)
ROOF = np.array((150, 110, 74), np.float32)
TAR = np.array((66, 56, 46), np.float32)       # legs and frames: wood treated with carbolineum (assumption)
PLANK = np.array((92, 76, 60), np.float32)
LADDER = np.array((138, 112, 82), np.float32)
lw = Canvas(ATLAS_SIZE, N, (110, 92, 72), 1918)
px = ATLAS_SIZE / N
coarse, medium, fine = lw.noise(24), lw.noise(160), lw.noise(900)
streaks = lw.noise(700, 40)                   # streaks along v
grain = lw.noise(40, 2400)                    # long grain along u


def field(name, rim=0.12):
    """Section including margin and the position inside it in meters."""
    u0, v0, b, h = ATLAS[name]
    i0, i1 = max(int((v0 - rim) / px), 0), min(int((v0 + h + rim) / px), N)
    j0, j1 = max(int((u0 - rim) / px), 0), min(int((u0 + b + rim) / px), N)
    s = np.s_[i0:i1, j0:j1]
    v, u = np.mgrid[i0:i1, j0:j1].astype(np.float32)
    return s, (u + 0.5) * px - u0, (v + 0.5) * px - v0


def random_value(nr, seed):
    """Fixed random value -1..1 per board number."""
    return np.random.default_rng(seed).uniform(-1, 1, 1000).astype(np.float32)[nr.astype(int) % 1000]


def box_distance(a, b, a0, a1, b0, b1):
    """Distance outward (negative inside) to a rectangle."""
    return np.maximum(np.maximum(a0 - a, a - a1), np.maximum(b0 - b, b - b1))


def boards(s, across, along, tone, width, seed, batten=True, spread=0.10, wood_grain=None):
    """Board cladding; across = direction over the boards, with battens over the joints."""
    nr = np.floor(across / width)
    d = np.abs(across / width - np.round(across / width)) * width
    g = streaks[s] if wood_grain is None else wood_grain
    f = 1 + spread * random_value(nr + 300, seed) + 0.06 * g + 0.05 * medium[s] + 0.03 * fine[s]
    lw.color[s] = np.asarray(tone, np.float32) * f[..., None]
    lw.color[s] *= (1 - 0.06 * np.clip(coarse[s], 0, 1))[..., None]
    lw.rough[s] = 0.88
    if batten:
        k = lw.soft(d, 0.022)
        lw.height[s] += 0.018 * k
        lw.color[s] *= (1 + 0.08 * k)[..., None]
        lw.color[s] *= (1 - 0.30 * np.clip(1 - np.abs(d - 0.036) / 0.014, 0, 1))[..., None]
    else:
        lw.seam(s, d, width=0.010, depth=0.005)


def beam(s, d, tone, thickness=0.025):
    """Timber on top; d = distance outward to the outline."""
    k = lw.soft(d, 0)
    shadow = np.clip(1 - np.abs(d - 0.025) / 0.035, 0, 1) * (1 - k)
    lw.color[s] *= (1 - 0.35 * shadow)[..., None]
    lw.blend(s, k, np.asarray(tone, np.float32) * (1 + 0.06 * medium[s] + 0.05 * fine[s])[..., None])
    lw.height[s] = lw.height[s] * (1 - k) + thickness * k


def timber(name, tone, seed, cracks=True):
    """Long sawn timber: grain along u, four strips across v (one per side of a bar)."""
    s, a, b = field(name)
    nr = np.floor(b / 0.25)
    f = 1 + 0.08 * random_value(nr, seed) + 0.10 * grain[s] + 0.06 * medium[s] + 0.04 * fine[s]
    lw.color[s] = tone * f[..., None]
    lw.rough[s] = 0.9
    if cracks:                                    # drying cracks along the grain
        c = np.abs(np.sin(b * 61 + 3 * medium[s])) < 0.04
        lw.color[s] *= np.where(c & (fine[s] > 0.2), 0.7, 1.0)[..., None]
    lw.color[s] *= (1 - 0.10 * np.clip(coarse[s] - 0.3, 0, 1))[..., None]


# ------------------------------------------------------------------ cabin walls
LEFT = CABIN - WIN_GAP / 2 - WIN_W
HOLES = [(LEFT, LEFT + WIN_W), (CABIN + WIN_GAP / 2, CABIN + WIN_GAP / 2 + WIN_W)]
B0, B1 = WIN_BOTTOM - WALL_Z0, WIN_TOP - WALL_Z0


def glass(s, a, b, a0, a1, seed):
    """Window with casement frame, mullion and transom: dark glass, a little sky at the top."""
    inside = box_distance(a, b, a0, a1, B0, B1) <= 0.0
    sky = np.clip((b - B0) / (B1 - B0), 0, 1)
    pane = np.floor((a - a0) / ((a1 - a0) / 2)) + 3 * np.floor((b - B0) / ((B1 - B0) * 0.62))
    tone = np.array((34, 40, 44), np.float32) + sky[..., None] * np.array((40, 48, 54), np.float32)
    tone = tone * (1 + 0.25 * random_value(pane + 10 * seed, 7))[..., None]
    lw.color[s] = np.where(inside[..., None], tone, lw.color[s])
    lw.rough[s] = np.where(inside, 0.12, lw.rough[s])
    lw.height[s] = np.where(inside, 0, lw.height[s])
    frame = (123, 104, 82)
    beam(s, np.maximum(-box_distance(a, b, a0 + 0.05, a1 - 0.05, B0 + 0.05, B1 - 0.05),
                       box_distance(a, b, a0, a1, B0, B1)), frame, 0.02)
    m = (a0 + a1) / 2
    beam(s, box_distance(a, b, m - 0.03, m + 0.03, B0, B1), frame, 0.02)
    t = B0 + (B1 - B0) * 0.62
    beam(s, box_distance(a, b, a0, a1, t - 0.025, t + 0.025), frame, 0.02)


for k, side in enumerate(("front", "right", "rear", "left")):
    s, a, b = field("wall_" + side)
    boards(s, a, b, BOARDS * (1.0, 1.06, 0.94, 1.02)[k], 0.18, 40 + k)
    # weathering: shadow below the roof, dark rain streaks below the sills, lighter at the bottom edge
    lw.color[s] *= (1 - 0.22 * np.clip(1 - (3.85 - b) / 0.5, 0, 1))[..., None]
    lw.color[s] *= (1 - 0.10 * np.clip(streaks[s] - 0.1, 0, 1))[..., None]
    for a0, a1 in HOLES:
        under = np.clip(1 - np.abs(a - (a0 + a1) / 2) / ((a1 - a0) / 2 + 0.1), 0, 1) * np.clip(1 - (B0 - b) / 1.2, 0, 1)
        lw.color[s] *= (1 - 0.12 * under * (b < B0) * np.clip(0.6 + streaks[s], 0, 1))[..., None]
        glass(s, a, b, a0, a1, k)
    beam(s, box_distance(a, b, -1, 2 * CABIN + 1, -1, 0.18), BOARDS * 0.86, 0.02)   # skirting board over the floor frame

# ------------------------------------------------------------------ roof and floor
s, a, b = field("roof_top")
boards(s, a, b, ROOF, 0.20, 50, spread=0.12)        # boards from the front edge to the rear, battens on the joints
lw.color[s] *= (1 - 0.18 * np.clip(coarse[s] + 0.1, 0, 1) - 0.10 * np.clip(b / (2 * (CABIN + OVERHANG)), 0, 1))[..., None]
lw.rough[s] = 0.93
s, a, b = field("roof_under")
boards(s, a, b, BOARDS * 0.72, 0.20, 51, batten=False)
s, a, b = field("floor_under")
boards(s, a, b, BOARDS * 0.70, 0.16, 52, batten=False)
x0, x1, y0, y1 = HATCH                               # trap door, field origin at (-CABIN, -CABIN)
hx0, hx1, hy0, hy1 = x0 + CABIN, x1 + CABIN, y0 + CABIN, y1 + CABIN
lw.seam(s, np.abs(box_distance(a, b, hx0, hx1, hy0, hy1)), width=0.012, depth=0.01)
for yy in (hy0 + 0.15, hy1 - 0.15):
    beam(s, box_distance(a, b, hx0 + 0.05, hx1 - 0.05, yy - 0.05, yy + 0.05), BOARDS * 0.62, 0.02)
    lw.blend(s, lw.soft(box_distance(a, b, hx1 - 0.25, hx1 + 0.08, yy - 0.025, yy + 0.025), 0), (54, 50, 46))

# ------------------------------------------------------------------ timber, planks, ladder, trim, landing
timber("timber", TAR, 60)
timber("plank", PLANK, 61)
timber("ladder", LADDER, 62, cracks=False)
s, a, b = field("ladder")
lw.color[s] *= (1 + 0.10 * np.clip(medium[s], 0, 1))[..., None]   # worn by hands and boots
timber("board", BOARDS * 0.92, 63)
s, a, b = field("landing")
boards(s, a, b, PLANK * 1.15, 0.16, 64, batten=False)

lw.write(os.path.join(HERE, "textures"), "tower")
