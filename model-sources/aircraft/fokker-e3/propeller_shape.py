"""Blade shape of the propeller, shared by the model and the laminated wood texture.

Measures in px of the drawing (330 px = 1 m). r = distance from the axis,
c = position across the blade, y = along the propeller axis (side view, x).
"""
import math

import numpy as np

PX_PER_M = 330.0
CENTER_X = 512.0                 # blade plane in the side view
HUB_R, HUB_X = 37.0, (480.0, 525.0)
PITCH = 2.2 * PX_PER_M / (2 * math.pi)


def smoothed(pts, step=6.0, corners=()):
    """Refine a polyline with Hermite curves; long straight parts stay straight."""
    pts = [np.array(p, float) for p in pts]
    n = len(pts)
    seg = [pts[i + 1] - pts[i] for i in range(n - 1)]

    def norm(v):
        return v / np.linalg.norm(v)
    tangents = [norm(seg[0])]       # direction mostly taken from the longer neighboring segment
    tangents += [norm(seg[i - 1] + seg[i]) for i in range(1, n - 1)] + [norm(seg[-1])]
    out = []
    for i in range(n - 1):
        a, b, l = pts[i], pts[i + 1], np.linalg.norm(seg[i])
        ta = norm(seg[i]) if i in corners else tangents[i]
        tb = norm(seg[i]) if i + 1 in corners else tangents[i + 1]
        k = max(1, round(l / step)) if l < 75 else 1
        for j in range(k):
            u = j / k
            out.append(a * (2 * u ** 3 - 3 * u ** 2 + 1)
                       + ta * l * (u ** 3 - 2 * u ** 2 + u)
                       + b * (3 * u ** 2 - 2 * u ** 3)
                       + tb * l * (u ** 3 - u ** 2))
    return out + [pts[-1]]


# outline from the front view (distance, leading, trailing edge)
_LE = [(12, -20), (25, -21), (55, -20), (80, -22), (115, -31), (152, -40),
       (192, -50), (240, -51), (281, -47), (327, -34), (352, -22), (363, -14),
       (369, -8), (374, 0), (377.5, 9)]
_TE = [(12, 20), (25, 20), (56, 12), (110, 14), (170, 20), (260, 25), (330, 28),
       (352, 28.5), (362, 27), (369, 23.5), (374, 18), (377.5, 11)]
_THICKNESS = [(12, 30), (30, 28), (60, 24), (110, 16), (200, 9), (300, 5),
              (377.5, 1.5)]
LE, TE, THICKNESS = (np.array(smoothed(t, s)).T
                     for t, s in ((_LE, 4), (_TE, 4), (_THICKNESS, 10)))


def blade_section(r):
    """Leading edge, trailing edge, thickness and tangent of the blade angle at r."""
    return (*(np.interp(r, *t) for t in (LE, TE, THICKNESS)),
            np.minimum(PITCH / np.maximum(r, 1), 0.70))


def blade_y(r, c, front):
    """Position of the blade surface along the axis (px of the side view)."""
    c0, c1, t, tan = blade_section(r)
    u = np.clip((c - c0) / (c1 - c0), 0, 1)
    h = t * np.maximum(np.sin(math.pi * u ** 0.75), 0) ** 0.6
    return CENTER_X + c * tan + (-(h * 0.7 + 0.5) if front else h * 0.3 + 0.5)
