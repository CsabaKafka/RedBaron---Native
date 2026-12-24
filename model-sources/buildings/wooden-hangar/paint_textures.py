"""Paints the atlas of the hangar: textures/hangar_color.png, _normal.png, _orm.png.

Plus hangar_allied_color.png: the same with a brown roof and roundel, as the Allies have in the original.

Usage: python paint_textures.py
"""
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "common"))
from painting import Canvas
from dimensions import (ATLAS, FLOOR, E, BAY, WIN_TOP, WIN_BOTTOM, WIN_Y, RIDGE, L, LD, SLANT, ATLAS_SIZE, T,
                        DOOR_H, DOOR_L, DOOR_R, OVERHANG_GABLE, OVERHANG_FRONT, APRON, roof)

N = 4096
GRAY = np.array((150, 147, 139), np.float32)  # weathered boards, gray of the original (144..168)
FELT = np.array((93, 95, 52), np.float32)     # roof: between color 132 (96, 108, 16) and 135 (112, 112, 52)
BLOTCH = np.array((52, 54, 42), np.float32)   # camouflage blotches, color 65 in the original
WOOD = np.array((132, 104, 72), np.float32)
lw = Canvas(ATLAS_SIZE, N, (120, 116, 106), 1915)
px = ATLAS_SIZE / N
coarse, medium, fine = lw.noise(40), lw.noise(260), lw.noise(1500)
streaks = lw.noise(900, 60)                       # vertical streaks


def field(name, rim=0.3):
    """Section including margin and the position inside it in meters."""
    u0, v0, b, h, k = ATLAS[name]
    i0, i1 = int((v0 - rim) / px), int((v0 + h * k + rim) / px)
    j0, j1 = int((u0 - rim) / px), int((u0 + b * k + rim) / px)
    s = np.s_[i0:i1, j0:j1]
    v, u = np.mgrid[i0:i1, j0:j1].astype(np.float32)
    return s, ((u + 0.5) * px - u0) / k, ((v + 0.5) * px - v0) / k


def random_value(nr, seed):
    """Fixed random value -1..1 per board number."""
    return np.random.default_rng(seed).uniform(-1, 1, 1000).astype(np.float32)[nr.astype(int) % 1000]


def box_distance(a, b, a0, a1, b0, b1):
    """Distance outward (negative inside) to a rectangle."""
    return np.maximum(np.maximum(a0 - a, a - a1), np.maximum(b0 - b, b - b1))


def boards(s, across, along, tone, width, seed, batten=True, spread=0.10):
    """Board cladding; across = direction over the boards, with battens over the joints."""
    nr = np.floor(across / width)
    d = np.abs(across / width - np.round(across / width)) * width
    f = 1 + spread * random_value(nr + 300, seed) + 0.05 * streaks[s] + 0.05 * medium[s] + 0.03 * fine[s]
    lw.color[s] = np.asarray(tone, np.float32) * f[..., None]
    lw.color[s] *= (1 - 0.05 * np.clip(coarse[s], 0, 1))[..., None] * np.array((1, 0.99, 0.96), np.float32)
    lw.rough[s] = 0.88
    if batten:
        k = lw.soft(d, 0.025)
        lw.height[s] += 0.02 * k
        lw.color[s] *= (1 + 0.10 * k)[..., None]
        lw.color[s] *= (1 - 0.32 * np.clip(1 - np.abs(d - 0.04) / 0.016, 0, 1))[..., None]
    else:
        lw.seam(s, d, width=0.012, depth=0.006)


def beam(s, d, tone, thickness=0.03):
    """Timber on top; d = distance outward to the outline."""
    k = lw.soft(d, 0)
    shadow = np.clip(1 - np.abs(d - 0.03) / 0.04, 0, 1) * (1 - k)
    lw.color[s] *= (1 - 0.35 * shadow)[..., None]
    lw.blend(s, k, np.asarray(tone, np.float32) * (1 + 0.06 * medium[s] + 0.05 * fine[s])[..., None])
    lw.height[s] = lw.height[s] * (1 - k) + thickness * k


def brace(a, b, p, q, width):
    """Distance to a brace from p to q."""
    p, q = np.asarray(p, np.float32), np.asarray(q, np.float32)
    r = q - p
    t = np.clip(((a - p[0]) * r[0] + (b - p[1]) * r[1]) / (r @ r), 0, 1)
    return np.hypot(a - p[0] - t * r[0], b - p[1] - t * r[1]) - width / 2


def window(s, a, b, a0, a1, b0, b1, pane, rows=2, bright=1.0):
    """Band of mullioned windows; dark glass with a little sky."""
    glass = lw.soft(box_distance(a, b, a0, a1, b0, b1), 0)
    sky = np.clip((b - b0) / (b1 - b0), 0, 1)
    n = np.floor((a - a0) / pane) + 50 * np.floor((b - b0) / ((b1 - b0) / rows))
    tone = (np.array((38, 45, 50), np.float32) + sky[..., None] * np.array((26, 32, 36), np.float32))
    tone = tone * (1 + 0.25 * random_value(n + 400, 7))[..., None] * bright
    lw.blend(s, glass, tone)
    lw.rough[s] = lw.rough[s] * (1 - glass) + 0.15 * glass
    lw.height[s] *= 1 - glass
    valid = np.abs((a - a0) / pane - np.round((a - a0) / pane)) * pane
    zb = (b1 - b0) / rows
    db = np.abs((b - b0) / zb - np.round((b - b0) / zb)) * zb
    pf = np.abs((a - a0) / (4 * pane) - np.round((a - a0) / (4 * pane))) * 4 * pane
    glazing_bar = np.maximum(lw.soft(np.minimum(valid, db), 0.02), lw.soft(pf, 0.06)) * glass
    lw.blend(s, glazing_bar, (176, 172, 160))
    lw.rough[s] = lw.rough[s] * (1 - glazing_bar) + 0.8 * glazing_bar
    lw.height[s] += 0.02 * glazing_bar


def weathering(s, b, top):
    """Splash water at the ground, shadow below the eaves, water streaks."""
    lw.color[s] *= (1 - 0.30 * np.clip(1 - b / (0.55 + 0.25 * medium[s]), 0, 1))[..., None]
    lw.color[s] *= (1 - 0.18 * np.clip(1 - (top - b) / 0.5, 0, 1))[..., None]
    lw.color[s] *= (1 - 0.10 * np.clip(streaks[s] - 0.2, 0, 1) * np.clip(b / 3, 0, 1))[..., None]


def side_door(s, a, b, a0):
    d = box_distance(a, b, a0, a0 + 1.0, 0.05, 2.05)
    beam(s, d - 0.10, (118, 114, 104))
    beam(s, d, (92, 92, 80), 0.01)
    for p, q in (((a0, 0.35), (a0 + 1, 0.35)), ((a0, 1.75), (a0 + 1, 1.75)), ((a0 + 0.1, 0.4), (a0 + 0.9, 1.7))):
        beam(s, np.maximum(brace(a, b, p, q, 0.12), d), (106, 104, 92))


# ------------------------------------------------------------------ walls
FRAME = GRAY * 0.86
TRUSSES = np.array([DOOR_R - BAY / 2 * i for i in range(-1, 10)]) + L   # truss axes


def door(s, a, b, a0, seed, inner=False):
    """Four door leaves with frame, brace and band of windows (after hangar 6 in Duebendorf)."""
    inside = box_distance(a, b, a0, a0 + BAY, 0, DOOR_H) <= 0.02
    old = [x[s].copy() for x in (lw.color, lw.height, lw.rough)]
    tone = np.array((122, 122, 108), np.float32) * (0.72 if inner else 1)
    lw.height[s] = 0
    boards(s, a - a0, b, tone, 0.145, seed, batten=False, spread=0.08)
    w = BAY / 4
    for i in range(4):
        x = a0 + i * w
        rim = tone * 0.80
        window(s, a, b, x + 0.22, x + w - 0.22, 2.42, 3.05, (w - 0.44) / 4, 2, 0.9)
        zigzag = ((x + 0.1, 0.2), (x + w - 0.1, 2.25)) if i % 2 else ((x + w - 0.1, 0.2), (x + 0.1, 2.25))
        beam(s, np.maximum(brace(a, b, *zigzag, 0.14), box_distance(a, b, x, x + w, 0, DOOR_H)), rim)
        for z in (0.09, 2.30, 3.22):
            beam(s, box_distance(a, b, x, x + w, z - 0.09, z + 0.09), rim)
        for z in (x + 0.08, x + w - 0.08):
            beam(s, box_distance(a, b, z - 0.08, z + 0.08, 0, DOOR_H), rim)
        lw.seam(s, a - x, width=0.02, depth=0.03)
    lw.color[s] *= (1 - 0.35 * np.clip(1 - b / (0.4 + 0.2 * medium[s]), 0, 1))[..., None]
    for x, before in zip((lw.color, lw.height, lw.rough), old):
        x[s] = np.where(inside[..., None] if x.ndim == 3 else inside, x[s], before)


s, a, b = field("front")
boards(s, a, b, GRAY, 0.20, 1)
weathering(s, b, 3.7)
beam(s, box_distance(a, b, DOOR_L + L - 0.2, DOOR_R + L + 0.2, DOOR_H, DOOR_H + 0.25), FRAME)
for x in (0.1, DOOR_L + L - 0.1, DOOR_R + L + 0.1, 2 * L - 0.1):
    beam(s, box_distance(a, b, x - 0.1, x + 0.1, 0, 3.8), FRAME)
for i in range(3):
    door(s, a, b, DOOR_L + L + i * BAY, 20 + i)

s, a, b = field("rear")
boards(s, a, b, GRAY * 0.97, 0.20, 2)
weathering(s, b, 3.7)
for x in 2 * L - TRUSSES:
    beam(s, box_distance(a, b, x - 0.09, x + 0.09, 0, 3.8), FRAME)
side_door(s, a, b, 9.0)

for name, seed, door_pos in (("gable_a", 3, None), ("gable_b", 4, 2 * T - 1.9)):
    s, a, b = field(name)
    boards(s, a, b, GRAY * (1.03 if seed == 3 else 0.98), 0.20, seed)
    top = RIDGE - np.abs(a - T) * (RIDGE - roof(T)) / T
    weathering(s, b, top)
    for x in (0.1, 2 * T - 0.1):
        beam(s, box_distance(a, b, x - 0.1, x + 0.1, 0, 7), FRAME)
    beam(s, box_distance(a, b, 0, 2 * T, 3.62, 3.80), FRAME)
    beam(s, box_distance(a, b, T - WIN_Y - 0.12, T + WIN_Y + 0.12, WIN_BOTTOM - 0.12, WIN_TOP + 0.12), FRAME)
    window(s, a, b, T - WIN_Y, T + WIN_Y, WIN_BOTTOM, WIN_TOP, WIN_Y / 16, 2)
    if door_pos:
        side_door(s, a, b, door_pos)

s, a, b = field("inner_long")
boards(s, a, b, WOOD * 0.85, 0.20, 5, batten=False)
for z in (1.2, 2.5):
    beam(s, box_distance(a, b, -1, 2 * L + 1, z - 0.07, z + 0.07), WOOD * 0.8)
s, a, b = field("gable_inner")
boards(s, a, b, WOOD * 0.85, 0.20, 6, batten=False)
for z in (1.2, 3.7):
    beam(s, box_distance(a, b, -1, 2 * T + 1, z - 0.07, z + 0.07), WOOD * 0.8)
window(s, a, b, T - WIN_Y, T + WIN_Y, WIN_BOTTOM, WIN_TOP, WIN_Y / 16, 2, 3.2)
s, a, b = field("door_inner")
door(s, a, b, 0, 30, inner=True)

# ------------------------------------------------------------------ roof
# Three dark spikes at the ridge as in the original, plus more blotches (points in meters from the center)
ORIGINAL = [((-3.4, 3.72), (3.4, 3.72), (0, 0)), ((-8.5, 0), (-8.5, 2.25), (0, 0)), ((0, 0), (8.5, 2.25), (8.5, 0))]


def felt(name, length, blotches, spikes, seed, ground=FELT):
    s, a, b = field(name)
    x, y = a - LD / 2, length - b                  # y = distance from the ridge on the roof surface
    nr = np.floor(a / 1.0)
    f = 1 + 0.07 * random_value(nr, seed) + 0.10 * coarse[s] + 0.07 * medium[s] + 0.04 * fine[s]
    lw.color[s] = ground * f[..., None]
    lw.rough[s] = 0.93
    d = np.full(x.shape, 9.0, np.float32)
    if spikes:
        for p in ORIGINAL:
            c = np.asarray(p, np.float32)
            p, q = c[1] - c[0], c[2] - c[0]
            if p[0] * q[1] < p[1] * q[0]:         # order counterclockwise
                c = c[::-1]
            e = np.full(x.shape, -9.0, np.float32)
            for i in range(3):
                r = c[(i + 1) % 3] - c[i]
                r = r / np.hypot(*r)
                e = np.maximum(e, r[1] * (x - c[i, 0]) - r[0] * (y - c[i, 1]))
            d = np.minimum(d, e)
    for fx, fy, rx, ry in blotches:
        d = np.minimum(d, (np.hypot((x - fx) / rx, (y - fy) / ry) - 1) * min(rx, ry))
    lw.blend(s, np.clip(0.5 - (d + 0.75 * coarse[s] + 0.10 * medium[s]) / 0.10, 0, 1) * 0.92,
             BLOTCH * f[..., None])
    # batten roof: one batten per meter, joints of the sheets, leaves and rain marks
    dl = np.abs(a - np.round(a)) * 1.0
    k = np.clip(1 - dl / 0.05, 0, 1)
    lw.height[s] += 0.045 * k
    lw.color[s] *= (1 + 0.10 * lw.soft(dl, 0.03) - 0.22 * np.clip(1 - np.abs(dl - 0.065) / 0.03, 0, 1))[..., None]
    lw.seam(s, np.abs((b + 1.3 * (nr % 3)) / 4.5 - np.round((b + 1.3 * (nr % 3)) / 4.5)) * 4.5, width=0.02)
    lw.color[s] *= (1 - 0.12 * np.clip(1 - b / 1.2, 0, 1) - 0.08 * np.clip(streaks[s], 0, 1))[..., None]
    beam(s, np.maximum(y - 0.16, -y - 1), ground * 0.62, 0.02)   # ridge strip


felt("roof_front", (T + OVERHANG_FRONT) * SLANT,
     [(-17.5, 5.2, 2.6, 1.7), (-11.5, 8.2, 2.8, 1.3), (12.8, 7.0, 2.7, 1.6), (18.6, 3.0, 2.0, 1.8),
      (5.0, 8.8, 2.4, 1.0), (-20.8, 1.2, 1.7, 1.5)], True, 8)
felt("roof_rear", ATLAS["roof_rear"][3],
     [(-14, 3.0, 3.4, 1.9), (-5, 7.0, 2.8, 1.6), (4, 2.4, 3.2, 1.8), (12, 6.6, 3.0, 1.9), (19.5, 2.8, 2.0, 1.7),
      (-20, 7.6, 2.2, 1.3)], False, 9)
s, a, b = field("roof_inner")
boards(s, b, a, WOOD * 0.72, 0.18, 10, batten=False)

# ------------------------------------------------------------------ floor, beams, iron, verge boards
s, a, b = field("floor", 0.1)
boards(s, b, a, np.array((112, 98, 78), np.float32), 0.24, 11, batten=False)
lw.color[s] *= (1 - 0.18 * np.clip(coarse[s] + 0.2, 0, 1))[..., None]
for i in range(3):                                # oil stains below the engines
    fx = DOOR_L + L + 0.15 + (i + 0.5) * BAY
    r = np.hypot((a - fx) / 0.9, (b - APRON - 2.3) / 0.7) + 0.35 * medium[s]
    lw.blend(s, np.clip(1.15 - r, 0, 1) * 0.65, (44, 38, 32))
s, a, b = field("wood", 0.25)
boards(s, b, a, WOOD * 0.95, 0.25, 12, batten=False)
s, a, b = field("iron", 0.25)
lw.color[s] = np.array((58, 54, 50), np.float32) * (1 + 0.15 * medium[s] + 0.08 * fine[s])[..., None]
lw.blend(s, np.clip(medium[s] - 0.25, 0, 1), (104, 66, 42))
lw.rough[s], lw.metal[s] = 0.6, 0.6
s, a, b = field("board", 0.25)
boards(s, b, a, GRAY * 0.80, 0.25, 13, batten=False)

lw.write(os.path.join(HERE, "textures"), "hangar")

# ------------------------------------------------------------------ Allied version: only the color of the roof
BROWN = np.array((150, 118, 60), np.float32)      # between color 21 (184, 144, 60) and 16 (152, 120, 44)
ROUNDEL = ((333 / E, (34, 78, 104)), (200 / E, (176, 174, 166)), (100 / E, (134, 40, 34)))  # radii of the original
for name, back, seed in (("roof_front", OVERHANG_FRONT, 8), ("roof_rear", ATLAS["roof_rear"][3] / SLANT - T, 9)):
    length = (T + back) * SLANT
    felt(name, length, [], False, seed, BROWN)
    s, a, b = field(name)
    r = np.hypot(a - LD / 2, (length - b) / SLANT)   # round in plan, center on the ridge
    old = lw.color[s] / BROWN
    for half, tone in ROUNDEL:
        lw.color[s] = np.where((r < half + 0.04 * medium[s])[..., None],
                               np.asarray(tone, np.float32) * old, lw.color[s])
Image.fromarray(np.clip(lw.color[::-1] + 0.5, 0, 255).astype(np.uint8)).save(
    os.path.join(HERE, "textures", "hangar_allied_color.png"), compress_level=4)
