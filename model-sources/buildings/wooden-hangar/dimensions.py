"""Dimensions of the hangar (meters) and fields of the texture atlas. Origin of the numbers: MEASUREMENTS.md.

Axes as in the Fokker model: door side -Y, up +Z, floor z = 0, origin at the hangar center.
Red Baron Native turns it by 180 degrees when loading (x, y -> -x, -y).
"""
E = 64.0                          # game units per meter (scale of the Fokker E.III in the game)

# --- from the original (PTPLANE.TBL, object 5)
L = 1458 / E                            # half length              22.78
T = 582 / E                             # half depth                9.09
EAVES = 244 / E                         # top of the roof, eaves    3.81
RIDGE = 418 / E                         # top of the roof, ridge    6.53
DOOR_L, DOOR_R = -660 / E, 1344 / E     # door in the long side, 31.3 m wide
WIN_Y = 408 / E                         # band of windows in the gable, half width
WIN_BOTTOM, WIN_TOP = 144 / E, 204 / E  # lower and upper edge

# --- our own choices (MEASUREMENTS.md, section Deviations)
DOOR_H = 3.35                      # clear door height; 2.72 in the original
WALL = 0.15
ROOF = 0.10
OVERHANG_FRONT, OVERHANG_REAR, OVERHANG_GABLE = 0.65, 0.35, 0.30  # roof overhang front, rear, gable
APRON = 1.5
FLOOR = 0.05
BAY = (DOOR_R - DOOR_L) / 3  # three doors, one monoplane each
TRACK = 0.13                 # distance between the three rails
DOOR_THICKNESS = 0.07
POST = 0.20

SLOPE = (RIDGE - EAVES) / T


def roof(y):
    """Upper edge of the roof skin."""
    return RIDGE - abs(y) * SLOPE


SLANT = (1 + SLOPE ** 2) ** 0.5  # length on the roof surface per meter of depth
LD = 2 * (L + OVERHANG_GABLE)    # length of the roof skin
ATLAS_SIZE = 64.0                # edge length of the atlas in meters

# Field: (u0, v0, width, height, reduction)
ATLAS = {
    "roof_front": (1, 1, LD, (T + OVERHANG_FRONT) * SLANT, 1),
    "roof_rear": (1, 12, LD, (T + OVERHANG_REAR) * SLANT, 1),
    "roof_inner": (1, 22.7, LD, (T + OVERHANG_FRONT) * SLANT, 1),
    "front": (1, 33.6, 2 * L, 3.75, 1),
    "rear": (1, 38.0, 2 * L, 3.75, 1),
    "inner_long": (1, 42.4, 2 * L, 3.75, 1),
    "gable_a": (1, 46.8, 2 * T, RIDGE, 1),
    "gable_b": (20.2, 46.8, 2 * T, RIDGE, 1),
    "gable_inner": (39.4, 46.8, 2 * T, RIDGE, 1),
    "floor": (1, 53.9, 2 * L + 0.3, 2 * T + APRON, 0.48),
    "door_inner": (25, 53.9, BAY, DOOR_H, 1),
    "wood": (25, 58.0, 36, 0.5, 1),
    "iron": (25, 59.2, 36, 0.5, 1),
    "board": (25, 60.4, 36, 0.5, 1),
}


def uv(field, a, b):
    """Atlas position (0..1) of a point a, b meters from the lower left corner of the field."""
    u0, v0, _, _, k = ATLAS[field]
    return (u0 + a * k) / ATLAS_SIZE, (v0 + b * k) / ATLAS_SIZE
