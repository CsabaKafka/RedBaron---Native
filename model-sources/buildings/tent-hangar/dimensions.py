"""Dimensions of the tent hangar (meters) and fields of the texture atlas. Origin of the numbers: MEASUREMENTS.md.

Axes as in the other models: door side -Y, up +Z, ground z = 0, origin at the center of the footprint.
In the original the opening looks toward -X (PTPLANE.TBL, object 6); the export will have to turn it.
"""
import math

E = 64.0                          # game units per meter (scale of the Fokker E.III in the game)

# --- from the original (PTPLANE.TBL, object 6, group 0 = German)
W = 460 / E                       # half width at the ground                 7.19
D = 498 / E                       # half depth, opening to rear wall         7.78
ORIGINAL_RIDGE = 280 / E          # ridge of the original                    4.38

# --- our own choices (MEASUREMENTS.md, section Deviations)
WALL_H = 1.80                     # eaves
EAVE_X = W - 0.30                 # the walls lean inward a little, as in the original and on the photos
PITCH = math.radians(35)          # steep roof as on the photo of JG I
SLOPE = math.tan(PITCH)
RIDGE = WALL_H + EAVE_X * SLOPE   # 6.62
BAYS = 4                          # frames of the timber structure, 5 in all
BAY = 2 * D / BAYS
OPEN_X = 6.30                     # half width of the opening at the ground
VALANCE = 0.25                    # canvas between roof line and opening
DOOR_H = 4.20                     # hem of the opening in the middle
SAG_HEM = 0.12                    # the hem sags in the middle (photo Roucourt 1917)
HEM_X = (RIDGE - VALANCE - DOOR_H) / SLOPE   # where the slanted edge of the opening meets the hem
SAG_ROOF, SAG_WALL = 0.18, 0.08   # canvas sags between the frames
COLLAR_Z = 4.60                   # collar ties, above every aircraft
TIMBER = 0.12                     # cross section of posts, rafters, plates
ROPE_OUT = 1.7                    # guy ropes: distance of the stakes from the foot of the wall
FRAME_IN = 0.10                   # end frames stand this far inside the gables


def roof(x):
    """Outer surface of the roof canvas over the position x (without sag)."""
    return RIDGE - abs(x) * SLOPE


def opening_top(x):
    """Upper edge of the opening: parallel to the roof, in the middle the sagging hem."""
    if abs(x) >= HEM_X:
        return roof(x) - VALANCE
    return DOOR_H - SAG_HEM * (1 - (x / HEM_X) ** 2)


SL = math.hypot(EAVE_X, RIDGE - WALL_H)   # length of the roof canvas from eave to ridge
WL = math.hypot(W - EAVE_X, WALL_H)       # length of the wall canvas
ATLAS_SIZE = 32.0                         # edge length of the atlas in meters

# Field: (u0, v0, width, height, reduction)
ATLAS = {
    "roof_l": (0.5, 0.5, 2 * D, SL, 1),
    "roof_r": (16.3, 0.5, 2 * D, SL, 1),
    "wall_l": (0.5, 9.6, 2 * D, WL, 1),
    "wall_r": (16.3, 9.6, 2 * D, WL, 1),
    "valance": (0.5, 12.0, 2 * D, 0.40, 1),
    "gable_front": (0.5, 13.0, 2 * W, RIDGE, 1),
    "gable_back": (16.3, 13.0, 2 * W, RIDGE, 1),
    "curtain": (0.5, 20.3, 1.6, 2.2, 1),
    "wood": (2.6, 20.3, 16, 0.5, 1),
    "rope": (2.6, 21.3, 16, 0.2, 1),
}


def uv(field, a, b):
    """Atlas position (0..1) of a point a, b meters from the lower left corner of the field."""
    u0, v0, _, _, k = ATLAS[field]
    return (u0 + a * k) / ATLAS_SIZE, (v0 + b * k) / ATLAS_SIZE
