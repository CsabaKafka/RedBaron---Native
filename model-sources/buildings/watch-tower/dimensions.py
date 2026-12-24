"""Dimensions of the watch tower (meters) and fields of the texture atlas. Origin of the numbers: MEASUREMENTS.md.

Axes as in the other models: up +Z, ground z = 0, origin on the axis of the tower. The side toward the airfield is -Y.
The tower of the original stands unrotated, so Red Baron Native takes the axes as they are; it only moves the model
by the offset of the original (OFFSET).
"""
E = 64.0                     # game units per meter (scale of the Fokker E.III in the game)
U = 2 / E                    # object 10 has scale 1: its points count twice

# --- from the original (PTPLANE.TBL, object 10)
FOOT = 130 * U               # half width of the legs at the ground, 8.13 m square            4.06
CABIN = 70 * U               # half width of the platform and the cabin, 4.38 m square        2.19
FLOOR_Z = 300 * U            # platform, floor of the cabin                                   9.38
TOP = 420 * U                # top of the cabin                                               13.13
OFFSET = (-10 * U, -10 * U)  # the original is not centered on its origin                    -0.31

# --- our own choices (MEASUREMENTS.md, section Deviations)
LEG = 0.20                   # square legs
GIRDER = 0.20                # depth of the beams below the floor
LEG_TOP = FLOOR_Z - GIRDER   # the legs carry the frame of the floor
MID_Z = 4.70                 # middle frame and landing, as on the photo of Boistrancourt
SILL_Z = 0.25                # lowest frame above the ground
RAIL = (0.12, 0.16)          # horizontal frames, thickness and height
PLANK = (0.05, 0.16)         # diagonal braces, nailed on the outside
FLOOR = 0.06                 # floor boards
WALL = 0.06                  # cabin walls (boards on a frame), outer face at CABIN
EAVE_FRONT = TOP             # roof falls a little toward the rear
EAVE_REAR = TOP - 0.18
ROOF = 0.12                  # thickness of the roof slab with fascia
OVERHANG = 0.30
WIN_BOTTOM = FLOOR_Z + 1.00  # sill, observer standing
WIN_TOP = FLOOR_Z + 1.90
WIN_W = 1.55                 # two windows per side, each this wide
WIN_GAP = 0.40               # post between the two windows
WIN_DEPTH = 0.05             # glass behind the wall face
HATCH = (-1.0, 0.0, -0.55, 0.25)   # trap door in the floor: x0, x1, y0, y1
LANDING = (-1.05, 1.05, 0.25, 1.30, MID_Z)   # x0, x1, y0, y1, z of the boards
LADDER_W = 0.50
RUNG = 0.30                  # distance of the rungs
LADDER_SLOPE = 75            # degrees from the horizontal


def leg_center(z):
    """Distance of a leg axis from the tower axis (in x and in y) at height z: from the corner of the original at the
    ground to the corner of the cabin, so that the outer faces end flush with the cabin."""
    return FOOT + (CABIN - LEG / 2 - FOOT) * z / LEG_TOP


def outer(z):
    """Distance of the outer faces of the legs from the tower axis at height z."""
    return leg_center(z) + LEG / 2


def roof_top(y):
    """Upper side of the roof, falling from the front (-Y) to the rear."""
    c = CABIN + OVERHANG
    return EAVE_FRONT + (EAVE_REAR - EAVE_FRONT) * (y + c) / (2 * c)


WALL_Z0 = LEG_TOP            # the walls cover the floor frame; the cabin box is closed at this height
WALL_H = TOP - WALL_Z0       # field height of a wall
ATLAS_SIZE = 16.0
RW = 2 * (CABIN + OVERHANG)

# Field: (u0, v0, width, height)
ATLAS = {
    "wall_front": (0.3, 0.3, 2 * CABIN, WALL_H),
    "wall_right": (4.95, 0.3, 2 * CABIN, WALL_H),
    "wall_rear": (9.6, 0.3, 2 * CABIN, WALL_H),
    "wall_left": (0.3, 4.4, 2 * CABIN, WALL_H),
    "roof_top": (4.95, 4.4, RW, RW),
    "roof_under": (10.4, 4.4, RW, RW),
    "floor_under": (0.3, 8.5, 2 * CABIN, 2 * CABIN),
    "timber": (5.3, 9.9, 10.4, 0.9),    # bars: four strips of 0.22 m, one per side
    "plank": (5.3, 10.9, 10.4, 0.9),
    "ladder": (5.3, 11.9, 10.4, 0.9),
    "board": (5.3, 12.9, 10.4, 0.9),
    "landing": (5.3, 14.0, 2.2, 1.2),
}


def uv(field, a, b):
    """Atlas position (0..1) of a point a, b meters from the lower left corner of the field."""
    u0, v0, _, _ = ATLAS[field]
    return (u0 + a) / ATLAS_SIZE, (v0 + b) / ATLAS_SIZE
