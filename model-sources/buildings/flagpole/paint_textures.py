"""Paints the atlas of the flagpole: textures/flag_color.png, _normal.png, _orm.png.

Usage: python paint_textures.py
"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "..", "common")]
from painting import Canvas
from dimensions import ATLAS, ATLAS_SIZE, FLAG_H, FLAG_L, MOUND_HALF, MOUND_TOP_HALF, SLANT

N = 2048
lw = Canvas(ATLAS_SIZE, N, (120, 110, 80), 1914)
px = ATLAS_SIZE / N
coarse, medium, fine = lw.noise(16), lw.noise(110), lw.noise(700)
streaks = lw.noise(500, 30)                   # streaks along v
grain = lw.noise(30, 1500)                    # long grain along u


def field(name, rim=0.08):
    """Section including margin and the position inside it in meters."""
    u0, v0, b, h = ATLAS[name]
    i0, i1 = max(int((v0 - rim) / px), 0), min(int((v0 + h + rim) / px), N)
    j0, j1 = max(int((u0 - rim) / px), 0), min(int((u0 + b + rim) / px), N)
    s = np.s_[i0:i1, j0:j1]
    v, u = np.mgrid[i0:i1, j0:j1].astype(np.float32)
    return s, (u + 0.5) * px - u0, (v + 0.5) * px - v0


def random_value(nr, seed):
    """Fixed random value -1..1 per number."""
    return np.random.default_rng(seed).uniform(-1, 1, 4000).astype(np.float32)[nr.astype(int) % 4000]


def paint(s, mask, tone):
    lw.color[s] = np.where(mask[..., None], np.asarray(tone, np.float32), lw.color[s])


def bunting(s, a, b, h):
    """Wool bunting: fine weave, a sewn hem at the pole with two grommets, the fly end worn."""
    weave = np.sin(a * 2 * np.pi / 0.004) * np.sin(b * 2 * np.pi / 0.004)
    lw.color[s] *= (1 + 0.03 * weave + 0.04 * fine[s] + 0.03 * medium[s])[..., None]
    lw.height[s] += 0.0004 * weave
    lw.rough[s] = 0.95
    hem = a < 0.07
    paint(s, hem, (206, 200, 184))
    lw.color[s] *= np.where(hem, 1 + 0.05 * fine[s], 1)[..., None]
    for z in (0.08, h - 0.08):
        r = np.hypot(a - 0.035, b - z)
        lw.color[s] *= (1 - 0.6 * np.clip(1 - np.abs(r - 0.012) / 0.005, 0, 1))[..., None]
    lw.seam(s, a - 0.07, width=0.004, depth=0.0008)
    # soot and rain at the fly end, which flaps most
    lw.color[s] *= (1 - 0.18 * np.clip((a - FLAG_L + 0.5) / 0.5, 0, 1) * np.clip(0.6 + medium[s], 0, 1))[..., None]


# ------------------------------------------------------------------ German flag: the national flag of the Reich
BLACK, WHITE, RED = (30, 30, 32), (214, 210, 198), (162, 30, 32)
s, a, b = field("flag_0")
h = FLAG_H[0]
lw.color[s] = RED
paint(s, b > h / 3, WHITE)
paint(s, b > 2 * h / 3, BLACK)
for z in (h / 3, 2 * h / 3):                         # stripes sewn together
    lw.seam(s, b - z, width=0.003, depth=0.0006)
bunting(s, a, b, h)

# ------------------------------------------------------------------ British flag: Union Flag, 3:5 as on land
NAVY, UK_RED = (34, 46, 86), (166, 30, 38)
s, a, b = field("flag_1")
h = FLAG_H[1]
x, y = a - FLAG_L / 2, b - h / 2                      # y up, center of the flag
unit = h / 30                                         # widths after the official pattern, in thirtieths of the height
lw.color[s] = np.asarray(NAVY, np.float32)
white = np.zeros(x.shape, bool)
red = np.zeros(x.shape, bool)
for sx in (-1, 1):
    for sy in (-1, 1):
        quarter = (np.sign(x) == sx) & (np.sign(y) == sy)
        d = np.array((sx * FLAG_L / 2, sy * h / 2))
        d /= np.hypot(*d)
        dist = x * -d[1] + y * d[0]                   # positive on the counterclockwise side of the half diagonal
        white |= quarter & (np.abs(dist) < 3 * unit)
        red |= quarter & (dist > 0) & (dist < 2 * unit)   # broad white uppermost at the hoist
paint(s, white, WHITE)
paint(s, red, UK_RED)
paint(s, (np.abs(x) < 5 * unit) | (np.abs(y) < 5 * unit), WHITE)
paint(s, (np.abs(x) < 3 * unit) | (np.abs(y) < 3 * unit), UK_RED)
bunting(s, a, b, h)

# ------------------------------------------------------------------ mound: stacked turf (German), sandy earth (British)
GRASS = np.array((84, 102, 50), np.float32)       # between color 133 (80, 100, 52) and 135 (112, 112, 52)
SOIL = np.array((92, 74, 52), np.float32)
SAND = np.array((178, 146, 92), np.float32)       # between color 20 (176, 140, 56) and 23 (196, 156, 68), less yellow
for side, seed in ((0, 70), (1, 71)):
    s, a, b = field(f"mound_{side}")
    top = b > SLANT                                   # flat top of the mound
    if side == 0:
        # turf grown together: the courses of sods show only as a faint ripple, earth only in a few worn spots
        lw.color[s] = GRASS * (1 + 0.14 * medium[s] + 0.12 * fine[s] + 0.10 * coarse[s])[..., None]
        dv = (b / 0.18 + 0.25 * medium[s]) % 1
        bare = np.clip((-medium[s] - 0.45) * 4, 0, 1) * np.clip(fine[s] + 0.2, 0, 1) * ~top
        lw.blend(s, bare * 0.7, SOIL * (1 + 0.15 * fine[s])[..., None])
        lw.height[s] += np.where(top, 0, 0.003 * np.clip(dv * 3, 0, 1))
        clover = (fine[s] > 0.6) & (medium[s] > 0.0)          # lighter and darker patches of grass
        lw.color[s] *= np.where(clover, 1.12, 1.0)[..., None]
        lw.color[s] *= (1 - 0.10 * np.clip(-fine[s] - 0.4, 0, 1))[..., None]
    else:
        lw.color[s] = SAND * (1 + 0.06 * medium[s] + 0.08 * fine[s] + 0.05 * coarse[s])[..., None]
        pebble = fine[s] > 0.82
        lw.color[s] *= np.where(pebble, 0.82, 1)[..., None]
        lw.height[s] += 0.004 * fine[s]
        rain = np.clip(streaks[s] - 0.3, 0, 1) * ~top     # runnels down the sides
        lw.color[s] *= (1 - 0.12 * rain)[..., None]
        tuft = (medium[s] > 0.55) & (fine[s] > 0.3)       # sparse dry grass
        lw.color[s] = np.where(tuft[..., None], np.array((128, 122, 70), np.float32), lw.color[s])
    lw.rough[s] = 0.97
    # darker toward the ground: wet earth
    lw.color[s] *= (1 - 0.18 * np.clip(1 - b / 0.4, 0, 1))[..., None]

# ------------------------------------------------------------------ pole, rope, truck and cleat, collar
s, a, b = field("pole")
PAINT = np.array((200, 198, 188), np.float32)        # white paint gone gray (the original pole is gray, 136 to 176)
lw.color[s] = PAINT * (1 + 0.04 * grain[s] + 0.05 * medium[s] + 0.03 * fine[s])[..., None]
lw.color[s] *= (1 - 0.10 * np.clip(streaks[s] - 0.2, 0, 1))[..., None]
flake = (fine[s] > 0.7) & (medium[s] > 0.2)          # paint flaked off, gray wood below
lw.color[s] = np.where(flake[..., None], np.array((128, 118, 102), np.float32), lw.color[s])
lw.rough[s] = 0.7
s, a, b = field("rope")
lw.color[s] = np.array((178, 170, 150), np.float32) * (1 + 0.10 * np.sin(a * 2 * np.pi / 0.02))[..., None]
lw.rough[s] = 0.95
s, a, b = field("metal")
lw.color[s] = PAINT * (1 + 0.05 * fine[s])[..., None]
lw.rough[s] = 0.6
s, a, b = field("wood")
lw.color[s] = np.array((112, 92, 68), np.float32) * (1 + 0.10 * grain[s] + 0.06 * medium[s])[..., None]
lw.rough[s] = 0.9

lw.write(os.path.join(HERE, "textures"), "flag")
