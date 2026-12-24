"""Paints the atlas of the tent hangar: textures/tent_color.png, _normal.png, _orm.png.

Natural canvas, sewn from panels, weathered. Usage: python paint_textures.py
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "common"))
from painting import Canvas
from dimensions import ATLAS, ATLAS_SIZE, BAY, BAYS, D, OPEN_X, RIDGE, SL, W, WALL_H, WL, EAVE_X, opening_top

N = 4096
CANVAS = np.array((196, 186, 160), np.float32)   # natural linen canvas (ASSUMPTION: shade not documented)
WEBBING = np.array((150, 132, 98), np.float32)   # reinforcing bands at edges and hems
DIRT = np.array((98, 86, 66), np.float32)
WOOD = np.array((128, 108, 82), np.float32)
ROPE = np.array((166, 146, 108), np.float32)
PANEL = 0.90                                     # width of a canvas panel (ASSUMPTION)
lw = Canvas(ATLAS_SIZE, N, (120, 116, 106), 1917)
px = ATLAS_SIZE / N
coarse, medium, fine = lw.noise(24), lw.noise(180), lw.noise(1400)
streaks = lw.noise(160, 25)                      # broad lines along the v direction of the atlas
folds = lw.noise(90, 12)


def field(name, rim=0.3):
    """Section including margin and the position inside it in meters."""
    u0, v0, b, h, k = ATLAS[name]
    i0, i1 = int((v0 - rim) / px), int((v0 + h * k + rim) / px)
    j0, j1 = int((u0 - rim) / px), int((u0 + b * k + rim) / px)
    i0, j0, i1, j1 = max(i0, 0), max(j0, 0), min(i1, N), min(j1, N)
    s = np.s_[i0:i1, j0:j1]
    v, u = np.mgrid[i0:i1, j0:j1].astype(np.float32)
    return s, ((u + 0.5) * px - u0) / k, ((v + 0.5) * px - v0) / k


def random_value(nr, seed):
    """Fixed random value -1..1 per number."""
    return np.random.default_rng(seed).uniform(-1, 1, 1000).astype(np.float32)[nr.astype(int) % 1000]


def band(s, d, width, tone, raised=0.0015):
    """Sewn-on band of width around distance d = 0."""
    k = lw.soft(np.abs(d), width / 2)
    lw.blend(s, k, np.asarray(tone, np.float32) * (1 + 0.05 * medium[s] + 0.04 * fine[s])[..., None])
    lw.height[s] += raised * k
    for e in (-width / 2 + 0.008, width / 2 - 0.008):                       # stitching
        lw.color[s] *= (1 - 0.18 * np.clip(1 - np.abs(d - e) / 0.002, 0, 1))[..., None]


def canvas(s, a, b, seed, tone=CANVAS):
    """Canvas sewn from panels running along b; seams every PANEL meters in a."""
    nr = np.floor(a / PANEL)
    f = 1 + 0.035 * random_value(nr, seed) + 0.05 * medium[s] + 0.025 * fine[s] + 0.03 * coarse[s]
    lw.color[s] = np.asarray(tone, np.float32) * f[..., None]
    lw.color[s] *= np.array((1, 0.995, 0.98), np.float32) * (1 - 0.04 * np.clip(streaks[s], 0, 1))[..., None]
    weave = np.sin(a * 2 * np.pi / 0.0045) * np.sin(b * 2 * np.pi / 0.0045)
    lw.height[s] = 0.0002 * weave + 0.002 * folds[s]
    lw.rough[s] = 0.92
    d = (a / PANEL - np.round(a / PANEL)) * PANEL                         # flat-felled seam, 2 cm
    k = lw.soft(np.abs(d), 0.010)
    lw.height[s] += 0.0012 * k
    lw.color[s] *= (1 - 0.05 * k - 0.22 * np.clip(1 - np.abs(np.abs(d) - 0.011) / 0.002, 0, 1))[..., None]


def stains(s, a, b, top):
    """Dirt splashed up at the ground, greenish damp near the ground, run-off below the top edge."""
    low = np.clip(1 - b / (0.35 + 0.20 * medium[s] + 0.08 * fine[s]), 0, 1)
    lw.blend(s, low * 0.75, DIRT * (1 + 0.1 * fine[s])[..., None])
    lw.blend(s, np.clip(1 - b / 0.9, 0, 1) * np.clip(coarse[s] + 0.2, 0, 1) * 0.25, (120, 126, 96))
    run = np.clip(streaks[s] - 0.1, 0, 1) * np.clip((top - b) / 1.5, 0, 1) * np.clip(b / 0.6, 0, 1)
    lw.color[s] *= (1 - 0.10 * run)[..., None]


def creases(s, a, b, points, length):
    """Folds fanning out from the points where ropes pull the canvas (points in a, at b = 0)."""
    for p in points:
        r = np.hypot(a - p, b)
        ang = np.arctan2(b, a - p)
        k = np.clip(1 - r / length, 0, 1) ** 2
        lw.height[s] += 0.006 * k * np.sin(ang * 9 + 0.7 * medium[s])
        lw.color[s] *= (1 - 0.06 * k * (np.sin(ang * 9) > 0.6))[..., None]


def patch(s, a, b, a0, b0, w, h, seed):
    """Repair patch with stitching (ASSUMPTION: typical for used canvas, no photo of a particular one)."""
    d = np.maximum(np.abs(a - a0 - w / 2) - w / 2, np.abs(b - b0 - h / 2) - h / 2)
    k = lw.soft(d, 0)
    lw.blend(s, k, CANVAS * (0.93 + 0.03 * seed) * (1 + 0.04 * medium[s])[..., None])
    lw.height[s] += 0.0008 * k
    lw.color[s] *= (1 - 0.25 * np.clip(1 - np.abs(d + 0.012) / 0.002, 0, 1))[..., None]


frames_a = np.arange(BAYS + 1) * BAY                 # frame lines in the a direction of roofs and walls
ropes_a = np.arange(2 * BAYS + 1) * BAY / 2

# ------------------------------------------------------------------ roofs
for name, seed in (("roof_l", 1), ("roof_r", 2)):
    s, a, b = field(name)
    canvas(s, a, b, seed)
    lw.color[s] *= 1.03                              # sun-bleached
    rain = np.clip(streaks[s] + 0.3 * coarse[s] - 0.15, 0, 1) * np.clip(b / SL, 0.3, 1)
    lw.color[s] *= (1 - 0.07 * rain)[..., None]
    lw.blend(s, np.clip(coarse[s] - 0.35, 0, 1) * 0.35, (150, 150, 132))                   # weathered gray
    for f in frames_a:                               # canvas taut over the rafters
        k = np.clip(1 - np.abs(a - f) / 0.12, 0, 1)
        lw.color[s] *= (1 + 0.04 * k)[..., None]
        lw.height[s] += 0.003 * k
    creases(s, a, b, ropes_a, 0.8)
    band(s, b - (SL - 0.05), 0.10, WEBBING)          # ridge band
    band(s, b - 0.04, 0.08, WEBBING)                 # eave band
    lw.color[s] *= (1 - 0.15 * np.clip(1 - b / 0.5, 0, 1))[..., None]
    patch(s, a, b, 4.1 if seed == 1 else 10.6, 3.2 if seed == 1 else 5.1, 0.55, 0.42, seed)

# ------------------------------------------------------------------ walls and valances
for name, seed in (("wall_l", 3), ("wall_r", 4)):
    s, a, b = field(name)
    canvas(s, a, b, seed)
    stains(s, a, b, WL)
    creases(s, a, WL - b, ropes_a, 0.5)
    band(s, b - (WL - 0.04), 0.08, WEBBING)
    band(s, b - 0.05, 0.10, WEBBING)                 # bottom hem with the pegging loops
    loops = np.abs((a / 0.45 - np.round(a / 0.45)) * 0.45)
    lw.blend(s, lw.soft(np.maximum(loops - 0.012, np.abs(b - 0.03) - 0.04), 0), WEBBING * 0.7)
    for f in frames_a:                               # posts press against the canvas from inside
        k = np.clip(1 - np.abs(a - f) / 0.10, 0, 1) * np.clip(b / WL, 0, 1)
        lw.color[s] *= (1 + 0.03 * k)[..., None]
s, a, b = field("valance")
canvas(s, a, b, 5)
band(s, b - 0.23, 0.08, WEBBING)
scallop = 0.03 + 0.03 * np.abs(np.sin(a * np.pi / 0.45))           # wavy lower edge
lw.color[s] *= (1 - 0.25 * np.clip(1 - (b - scallop) / 0.03, 0, 1))[..., None]

# ------------------------------------------------------------------ gables
s, a, b = field("gable_front")
canvas(s, a, b, 6)
x = a - W
top = np.minimum(RIDGE - np.abs(x) * (RIDGE - WALL_H) / EAVE_X, RIDGE)
stains(s, a, b, top)
inner_top = np.vectorize(opening_top)(np.clip(x, -OPEN_X, OPEN_X)).astype(np.float32)
d_open = np.where(np.abs(x) < OPEN_X, np.maximum(b - inner_top, np.abs(x) - OPEN_X), np.abs(x) - OPEN_X)
band(s, d_open - 0.05, 0.10, WEBBING)                # hem around the opening
band(s, (top - b) - 0.05, 0.10, WEBBING)             # edge along the roof
patch(s, a, b, 1.6, 0.9, 0.5, 0.36, 2)
s, a, b = field("gable_back")
canvas(s, a, b, 7)
x = a - W
top = RIDGE - np.abs(x) * (RIDGE - WALL_H) / EAVE_X
stains(s, a, b, top)
band(s, (top - b) - 0.05, 0.10, WEBBING)
band(s, x, 0.06, WEBBING * 1.05)                     # lacing seam in the middle of the rear wall
patch(s, a, b, W + 2.4, 2.1, 0.7, 0.5, 1)

# ------------------------------------------------------------------ curtains, wood, rope
s, a, b = field("curtain")
canvas(s, a, b, 8)
fold = np.cos(a * 2 * np.pi / 0.2)
lw.color[s] *= (0.86 + 0.14 * fold)[..., None]
lw.height[s] += 0.01 * fold
stains(s, a, b, 2.1)
for z in (0.7, 1.55):                                # tie ropes around the bundle
    k = lw.soft(np.abs(b - z), 0.02)
    lw.blend(s, k, ROPE * 0.9)
    lw.height[s] += 0.01 * k
s, a, b = field("wood", 0.25)
nr = np.floor(b / 0.12)
grain = np.sin(a * 6 + 4 * folds[s] + 10 * fine[s] * 0.2)
lw.color[s] = WOOD * (1 + 0.08 * random_value(nr, 9) + 0.06 * grain + 0.06 * medium[s] + 0.05 * fine[s])[..., None]
lw.blend(s, np.clip(coarse[s], 0, 1) * 0.3, (118, 114, 104))                               # grayed by weather
lw.height[s] = 0.002 * grain
lw.rough[s] = 0.85
s, a, b = field("rope", 0.15)
twist = np.sin((a + b) * 2 * np.pi / 0.03)
lw.color[s] = ROPE * (1 + 0.10 * twist + 0.05 * fine[s])[..., None]
lw.height[s] = 0.002 * twist
lw.rough[s] = 0.95

lw.write(os.path.join(HERE, "textures"), "tent")
