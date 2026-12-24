"""Paints the cockpit texture.

Usage:   python paint_cockpit.py     (needs Pillow and numpy, before the build)
Result:  textures/cockpit_color.png, cockpit_normal.png, cockpit_orm.png
Based on photos of E.III cockpits, see MEASUREMENTS.md. Lettering and graduation of
the dials are not readable in the photos and therefore assumed. The lettering is
German because the instruments were.
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'common'))
sys.dont_write_bytecode = True
from atlas import COCKPIT, COCKPIT_SIZE, NEEDLES
from painting import Canvas

N = 4096
MARGIN = 0.018        # the color extends beyond the field borders in the texture
S, X0 = 330.0, 767.5  # px per meter and origin of the side view
L = Canvas(COCKPIT_SIZE, N, (70, 62, 50), 1918)
color, height, rough, metal, soft = L.color, L.height, L.rough, L.metal, L.soft
cloud = 0.6 * L.noise(16) + 0.4 * L.noise(70)
grain = 0.6 * L.noise(8, 260) + 0.4 * L.noise(60, 1500)
leather = 0.5 * L.noise(420) + 0.5 * L.noise(900)


def window(name):
    u0, v0, b, h, ox, oy, k = COCKPIT[name]
    m = N / COCKPIT_SIZE
    i0, i1 = int((ox - MARGIN) * m), int((ox + b * k + MARGIN) * m)
    j0, j1 = int((oy - MARGIN) * m), int((oy + h * k + MARGIN) * m)
    u = ((np.arange(i0, i1) + 0.5) / m - ox) / k + u0
    v = ((np.arange(j0, j1) + 0.5) / m - oy) / k + v0
    return (slice(j0, j1), slice(i0, i1)), *np.meshgrid(
        u.astype(np.float32), v.astype(np.float32))


def scale_color(s, f):
    color[s] *= np.asarray(f)[..., None]


def fabric(s, u, v, frames):
    """Linen from the inside: lighter, yellowish translucent, stitched to the tube."""
    color[s], rough[s] = (196, 176, 132), 0.85
    weave = np.sin(u * 2 * np.pi / 0.004) * np.sin(v * 2 * np.pi / 0.004)
    scale_color(s, 1 + 0.025 * weave + 0.05 * cloud[s])
    for x in frames:
        scale_color(s, 1 - 0.18 * np.exp(-((u - x) / 0.018) ** 2))


# --------------------------------------------------------- fuselage wall, rear wall
s, u, v = window('side')
fabric(s, u, v, [(x - X0) / S for x in (1059, 1200)])
sheet = soft(u, (1031 - X0) / S)
L.blend(s, sheet, (150, 150, 146))
scale_color(s, 1 + 0.06 * cloud[s] * sheet)
metal[s], rough[s] = 0.9 * sheet, rough[s] + sheet * (0.5 - rough[s])
L.seam(s, u - (1031 - X0) / S, width=0.005)
L.rivets(s, u - (1025 - X0) / S, v, sheet)
grime = np.clip(0.75 - (v + 0.42) / 0.30, 0, 1) * np.clip(0.6 + 0.6 * cloud[s], 0, 1)
L.blend(s, 0.55 * grime, (74, 62, 46))

s, u, v = window('rear_wall')
fabric(s, u, v, [])
scale_color(s, 1 - 0.35 * np.clip((-0.05 - v) / 0.35, 0, 1))

# ------------------------------------------------- floor: plywood with hatches
s, u, v = window('floor')
color[s], rough[s] = (182, 140, 88), 0.5
scale_color(s, 1 + 0.14 * grain[s] + 0.05 * cloud[s])
a, b = (905 - X0) / S, (1050 - X0) / S          # two hatches below the stick
for m in (-0.155, 0.155):
    d = np.maximum(np.abs(u - (a + b) / 2) - (b - a) / 2, np.abs(v - m) - 0.105)
    L.seam(s, d, width=0.004)
    for x in (a + 0.07, b - 0.07):              # hinges on the outside
        e = np.maximum(np.abs(u - x) - 0.03, np.abs(np.abs(v) - 0.26) - 0.013)
        q = soft(e, 0)
        L.blend(s, q, (88, 86, 82))
        height[s] += 0.002 * q
        metal[s] = np.maximum(metal[s], 0.8 * q)
wear = np.exp(-((u - 0.55) / 0.22) ** 2) * np.exp(-((np.abs(v) - 0.17) / 0.09) ** 2)
L.blend(s, 0.55 * wear * np.clip(0.7 + 0.6 * cloud[s], 0, 1), (84, 68, 50))
rough[s] += 0.25 * wear

# --------------------------------------- cartridge case box: coarsely ground sheet metal
s, u, v = window('case')
swirl = L.swirl(2048, 0.115)[s]
color[s], metal[s] = (196, 197, 198), 1.0
scale_color(s, 1 + 0.10 * swirl + 0.03 * cloud[s])
rough[s] = 0.36 - 0.09 * swirl + 0.05 * cloud[s]
for x in (-0.300, 0.140):                       # rows of rivets along the edge
    L.rivets(s, u - x, v, 1.0, 0.045)
for z in (0.372, 0.105):
    L.rivets(s, v - z, u, soft(np.abs(u + 0.08), 0.215), 0.045)
# black plate on the hatch, behind the grip ring
d = np.maximum(np.abs(u + 0.02) - 0.075, np.abs(v - 0.205) - 0.045)
q = soft(d, 0)
L.blend(s, q, (24, 24, 25))
metal[s] *= 1 - q
rough[s] += q * (0.5 - rough[s])

# ------------------------------------------------- panel: black, screws
s, u, v = window('panel')
color[s], rough[s] = (27, 26, 26), 0.42
scale_color(s, 1 + 0.15 * cloud[s])
u0, v0, b, h, *_ = COCKPIT['panel']
for x in (0.160, 0.294):
    for z in (0.155, 0.265, 0.375):
        r = np.hypot(u - x, v - z)
        q = soft(r, 0.0042)
        L.blend(s, q, (130, 122, 104))
        metal[s], height[s] = np.maximum(metal[s], q), height[s] + 0.0015 * q
        color[s] *= (1 - 0.6 * soft(np.abs(v - z), 0.0006) * q)[..., None]

# ---------------------------------------------------------------------- leather
s, u, v = window('leather')
color[s], rough[s] = (84, 50, 30), 0.52
scale_color(s, 1 + 0.10 * leather[s] + 0.12 * cloud[s])
height[s] += 0.0003 * leather[s]
for x in (-0.12, 0.0, 0.12):                    # quilting seams
    height[s] -= 0.0030 * np.exp(-((u - x) / 0.010) ** 2)
    scale_color(s, 1 - 0.25 * np.exp(-((u - x) / 0.006) ** 2))


# -------------------------------------------------------------- dials
def font(px):
    return ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf', max(8, int(px)))


def dial(name, paint, ground):
    """paint(d, m, r): draws around the center (m, m) with radius r in pixels."""
    s, u, v = window(name)
    h, b = u.shape
    u0, _, width, *_ = COCKPIT[name]
    fine = 3
    i = Image.new('RGB', (b * fine, h * fine), ground)
    r = width / 2 / abs(float(u[0, 1] - u[0, 0])) * fine * 0.94
    paint(ImageDraw.Draw(i), (b * fine / 2, h * fine / 2), r)
    color[s] = np.asarray(i.resize((b, h), Image.LANCZOS), np.float32)[::-1]
    scale_color(s, 1 + 0.03 * cloud[s])
    rough[s] = 0.12                               # glass on top


def polar(m, r, angle):
    """0 degrees = top, clockwise."""
    w = math.radians(angle)
    return m[0] + r * math.sin(w), m[1] - r * math.cos(w)


def round_dial(text, numbers, first, last, parts):
    """Dial without needle; that is a separate part (needle() in build_fokker_e3.py)."""
    def paint(d, m, r):
        ink = (28, 26, 24)
        n = (len(numbers) - 1) * parts
        for i in range(n + 1):
            w, major = first + (last - first) * i / n, i % parts == 0
            d.line([polar(m, r * (0.76 if major else 0.84), w), polar(m, r * 0.93, w)],
                   fill=ink, width=int(r * (0.030 if major else 0.014)))
        d.arc([m[0] - r * 0.93, m[1] - r * 0.93, m[0] + r * 0.93, m[1] + r * 0.93],
              first - 90, last - 90, fill=ink, width=int(r * 0.02))
        for i, z in enumerate(numbers):
            w = first + (last - first) * i / (len(numbers) - 1)
            d.text(polar(m, r * 0.60, w), z, fill=ink, font=font(r * 0.20), anchor='mm')
        for i, row in enumerate(text):
            d.text((m[0], m[1] + r * (0.30 + 0.17 * i)), row, fill=ink,
                   font=font(r * 0.13), anchor='mm')
    return paint


def compass(d, m, r):
    """Bowl with a fixed lubber line; the card is a separate, rotating part."""
    rim = COCKPIT['card'][2] / COCKPIT['compass'][2]       # rim of the card as a share of r
    d.polygon([polar(m, r * (rim - 0.02), 0), polar(m, r * 0.965, -2.9), polar(m, r * 0.965, 2.9)],
              fill=(226, 220, 200))


def rose(d, m, r):
    bright = (226, 220, 200)
    for g in range(0, 360, 5):
        l = 0.80 if g % 30 == 0 else 0.86 if g % 10 == 0 else 0.90
        d.line([polar(m, r * l, g), polar(m, r * 0.95, g)], fill=bright, width=int(r * 0.012))
    for g in range(0, 360, 45):
        long = 0.52 if g % 90 == 0 else 0.34
        tip = polar(m, r * long, g)
        for v, tone in ((-1, bright), (1, (120, 112, 96))):
            d.polygon([m, polar(m, r * 0.12, g + v * 45), tip], fill=tone)
    for g, t in ((0, 'N'), (90, 'O'), (180, 'S'), (270, 'W')):
        d.text(polar(m, r * 0.66, g), t, fill=(196, 60, 44) if t == 'N' else bright,
               font=font(r * 0.20), anchor='mm')
    for g in range(30, 360, 30):
        if g % 90:
            d.text(polar(m, r * 0.70, g), str(g // 10), fill=bright,
                   font=font(r * 0.10), anchor='mm')


# angles as in NEEDLES in atlas.py
IVORY = (228, 222, 202)
dial('gauge', round_dial(['ATM.'], ['0', '0,1', '0,2', '0,3', '0,4', '0,5'],
                         *NEEDLES['gauge'], 5), IVORY)
dial('altimeter', round_dial(['HÖHE km'], ['0', '1', '2', '3', '4', '5'],
                             *NEEDLES['altimeter'], 5), IVORY)
dial('compass', compass, (24, 24, 26))
dial('card', rose, (24, 24, 26))

L.write(os.path.join(HERE, 'textures'), 'cockpit')
