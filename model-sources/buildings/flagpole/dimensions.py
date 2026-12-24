"""Dimensions of the flagpole (meters) and fields of the texture atlas. Origin of the numbers: MEASUREMENTS.md.

Axes as in the original object: up +Z, ground z = 0, origin on the axis of the pole, the flag flies toward +X.
Two versions with the same geometry apart from the flag: side 0 German, side 1 British.
"""
import math

E = 64.0                     # game units per meter, object 8 has scale 0

# --- from the original (PTPLANE.TBL, object 8)
POLE_TOP = 750 / E           # top of the pole and upper corner of the flag at the pole       11.72
FLAG_FLY = 160 / E           # flag seen from the side, from the pole to the fly end            2.50
FLAG_DROP = 40 / E           # the fly end hangs this much lower                                0.63
FLAG_HOIST = 120 / E         # height of the flag at the pole                                   1.88
ORIGINAL_BASE = 100 / E      # half width of the pyramid at the ground                          1.56
ORIGINAL_BASE_H = 200 / E    # height of the pyramid                                            3.13

# --- our own choices (MEASUREMENTS.md, section Deviations)
MOUND_HALF = 1.70            # mound of stacked turf, half width at the ground
MOUND_TOP_HALF = 0.45        # half width of the flat top
MOUND_H = 1.80
POLE_R0, POLE_R1 = 0.085, 0.045   # radius of the pole at the mound and below the truck
POLE_SIDES = 8
TRUCK_R = 0.075              # round truck (ball) on top
FLAG_TOP = POLE_TOP - 0.12   # upper corner of the flag, just below the truck
FLAG_H = {0: FLAG_HOIST, 1: 0.6 * 1.5 * FLAG_HOIST}   # German flag as high as the original, 2:3
FLAG_L = 1.5 * FLAG_HOIST    # length of the cloth 2.81, the British flag 3:5 with the same length
DROOP = math.degrees(math.atan2(FLAG_DROP, FLAG_FLY))  # the upper edge falls like in the original, 14 degrees
WAVE = 1.25                  # length of the folds
WAVE_A = 0.20                # height of the folds at the fly end
CLEAT_Z = MOUND_H + 1.10     # cleat for the halyard
SIDE_GAP = 8.0               # in flag.blend the British version stands this far to the right

ATLAS_SIZE = 8.0
SLANT = math.hypot(MOUND_H, MOUND_HALF - MOUND_TOP_HALF)

# Field: (u0, v0, width, height)
ATLAS = {
    "flag_0": (0.2, 0.2, FLAG_L, FLAG_H[0]),
    "flag_1": (3.5, 0.2, FLAG_L, FLAG_H[1]),
    "mound_0": (0.2, 2.5, 2 * MOUND_HALF, SLANT + 2 * MOUND_TOP_HALF),
    "mound_1": (3.9, 2.5, 2 * MOUND_HALF, SLANT + 2 * MOUND_TOP_HALF),
    "pole": (0.2, 6.0, 5.6, 0.6),    # the pole in two pieces, around it 0.55 m
    "rope": (0.2, 6.8, 5.6, 0.1),
    "metal": (6.0, 6.0, 0.8, 0.6),
    "wood": (6.0, 6.8, 1.6, 0.6),
}


def uv(field, a, b):
    """Atlas position (0..1) of a point a, b meters from the lower left corner of the field."""
    u0, v0, _, _ = ATLAS[field]
    return (u0 + a) / ATLAS_SIZE, (v0 + b) / ATLAS_SIZE


def pole_radius(z):
    return POLE_R0 + (POLE_R1 - POLE_R0) * (z - MOUND_H) / (POLE_TOP - MOUND_H)
