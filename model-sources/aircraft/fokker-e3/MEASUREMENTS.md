# Measurements from the drawing

Measured in the three-view drawing `Fokker-E.III_.png` (3310 × 5216 px), always at the line centers.
The drawing itself is not part of the repository because its license is unclear. To repeat the
comparison, put it into `reference/` next to the scripts.

## Scale and wingspan

Scale: **330 px/m** (length 2376 px = 7.20 m). Wingspan: **9.85 m**.

| Assumption | px/m | Length | Height | Chord | Wingspan |
|---|---|---|---|---|---|
| Length 7.20 m | 330 | 7.20 | 2.39 | 1.81 | 9.83 (front) / 9.86 (plan) |
| Wingspan 9.52 m | 341 | 6.96 | 2.32 | 1.75 | 9.52 |
| Wingspan 10.0 m | 325 | 7.31 | 2.43 | 1.84 | 10.0 |
| Literature | | 7.2 | 2.4 | 1.80 | 9.52 to 10 |

Only the scale taken from the length also makes height and chord agree with the literature. So the drawing
does not show a 9.52 m wing. The wing area without the fuselage comes to 15.7 m² (literature: 16 m²).

This does not prove which wingspan the real aircraft had. The value is `SPAN` in `build_fokker_e3.py`;
changing it only stretches the rectangular part of the wing, the tip curve stays the same.

## Other dimensions

| Part | Value |
|---|---|
| Propeller circle | 2.29 m |
| Wheel diameter | 0.635 m (side view) |
| Track | 2.04 m, camber 5.4° |
| Cowling diameter | 1.07 m |
| Tailplane span | 2.87 m |
| Incidence of the chord line | 5.7° |
| Ground angle in three-point attitude | about 9.5° |

## Contradictions in the drawing

- Side view and plan view are shifted against each other lengthwise by 6 to 10 px (2 to 3 cm). The side view
  counts.
- The wheels are smaller in the front view (0.59 m) than in the side view (0.635 m). The side view is used.
- The front view was scanned with a rotation of about 0.2°; at the wing tips that makes about 1.5 cm in height.

## Assumptions in the details

- Front apex of the landing gear (lower wires of the front spar): hidden by the wheel in the side view, inferred
  from the front view and the direction of the wires.
- Propeller pitch 2.2 m: assumed, the drawing only shows the outline.
- Engine: 9 cylinders, size taken from the drawing; push rods and number of fins simplified.
- Wire diameter 5 mm: thicker than in reality so it stays visible (`WIRE_R` in the build script).

## Texture and markings

Measured in the drawing: 12 ribs and 12 false ribs per wing, ribs of the tailplane, position and shape of all
crosses, border between sheet metal and fabric, hatch on the left, round opening in the right wing.

Assumed:

- White fields behind the crosses: the drawing only shows border lines (wing, fuselage). The rudder is all white.
- Color tones, oil streaks, rivet spacing, fuselage frames (spacing estimated from the fittings) and sag of the
  fabric.
- The crosses are drawn symmetrically; in the drawing they are slightly crooked by hand.

Three textures of 4096 x 4096 each, normal map in OpenGL orientation, ORM layout as in glTF, layout in `atlas.py`:

- `covering_*` (`paint_covering.py`): wing, fuselage, tail, 465 px/m
- `parts_*` (`paint_parts.py`): cowling, propeller, wheels, tail skid, 1707 px/m
- `cockpit_*` (`paint_cockpit.py`): cockpit and compass

### Crosses on the underside of the wing

The drawing shows no underside, but photos confirm the crosses:

- E.III that came down behind Allied lines in France, underside of the left wing obliquely from the front [1]
- E.II 69/15: black cross on a white field over the full chord [2]
- E.II in flight from below, crosses on both wings [3]

Size and position are assumed to be the same as on the upper side; the oblique photos do not allow an exact
measurement. To switch them off: `CROSSES_BELOW`.

### Surfaces

From photos: swirled finish on the sheet metal of cowling and nose [1][4], black cylinders with bright crankcase and
bright push rods [1], clamping band with turnbuckles on the cowling, fabric-covered wheel discs, propeller with a dark
lacquer.

Assumed: wood layers 19 mm thick, alternating light and dark (the propeller looks more uniform in the photos), ash for
the tail skid, all color tones (the photos are black and white), oil, dirt and rust. The glue lines follow from the
blade shape (`propeller_shape.py`) and are therefore geometrically correct.

## Movement

Control values (-1 to 1) are properties of the empty object `Fokker_E3`; drivers move surfaces and wires. Rotate the
rotor (Y) and the wheels (local X axis) directly.

| Control value | +1 means | full travel (assumption) |
|---|---|---|
| `Warp` | roll right, left trailing edge down | 8° at the tip, 0° at the root |
| `Elevator` | pull | 25° |
| `Rudder` | right | 25° |

- The wing turns about the front spar, the twist grows evenly toward the tip. The front wires stay fixed.
- The rear wires follow the rear spar and get 18 to 31 mm longer or shorter at full travel. On the real aircraft the
  cable runs over the pylon and the lower apex; the pulleys and levers there are not modeled.
- In the cockpit these move along: stick (14° lateral, 11° longitudinal), warping shaft, rudder bar (18°) and their
  cables. These travels are assumed.
- Intermediate positions blend linearly: up to 3 mm off a true rotation, at ribs and cable ends.
- Corrected after the movement test: pivot of the rudder at the center of the rudder tube (3 mm ahead of it before),
  rudder horn 12 px higher as in the side view (it touched the elevator before).

Check: `test_movement.py`.

## Cockpit

The drawing only shows the opening and the coaming. The equipment follows photos:

| Part | Evidence |
|---|---|
| Cartridge case box with hatch, grip ring with thumb trigger and cut-out button, panel with pressure gauge, oil glass and two fuel taps, air pump | interior photo of an E.III [5], photo 288-2 |
| Position of stick, longitudinal shaft, seat, tanks and rudder bar | factory photo of the open frame [5], photo 286-1 |
| Position and slope of the air pump, floor hatches with leather loops | E.III W.Nr. 429 [5], photo 287-2 |
| Compass in the right wing root | [5], photo 289-2; the drawing shows the round opening, too |
| Sand-colored tubes, curved seat tubes | surviving E.III 210/16 [6] |
| Altimeter on the left | bracket for a 5000 m altimeter on E.III 196/16 [5]; position after an E.IV, photo 353-1 |

Scale in the factory photo: distance of the longerons (266 px of the drawing = 250 px in the photo). Firewall and front
edge of the opening then fit to about 1 to 3 cm. The photo is not free of distortion, so positions in the cockpit are
accurate to a few centimeters, not to millimeters.

Assumed:

- Widths across the fuselage, tube diameters, shape of tank and ammunition box.
- Lettering and graduation of the dials, brass and copper, color of the leather.
- Lap belt: not recognizable in the photos.
- Eye point of the pilot 0.80 m above the seat (object `Pilot_eye`).

Left out:

- Fuel gauge: position in the E.III not documented. The scoop on the left ahead of the cockpit is ruled out because the
  arch behind it hides it from the pilot.
- Tachometer: no evidence found.
- Barrel tank behind the seat: hidden by the rear wall.

Improved for the cockpit view in the game (outer dimensions unchanged):

- Inner wall 4 px instead of 2.5 px below the fuselage side: the wing roots stuck out 2 mm into the cockpit before.
- The upper ends of the main landing gear struts end inside the wall (15 mm inside the cockpit before).
- Compass 4 mm higher: the curved upper wing surface covered the front rim of the card.
- The compass is hidden from the eye point. It becomes visible when the pilot leans about 20 cm to the right and sits
  up by 10 cm.

Moving in the game:

- The needles are separate parts (`Needle_Gauge`, `Needle_Altimeter`) instead of painted ones. They rest at zero;
  travel to the last scale value 260° (0.5 atm) and 300° (5 km), values in `atlas.py` (`NEEDLES`).
- Engine and propeller turn clockwise as seen by the pilot, matching the pitch of the blades.
- Warp, elevator and rudder are exported as end poses (+1 and -1), including stick, pedals, cables and wires. The
  wheels are still fixed in the game.
- The compass card is a separate part (`Compass_card`, radius 80 mm) above the bottom of the bowl. It turns freely
  (travel 360°) and moves along with the wing warping. The lubber line is painted on the rim of the bowl.

`test_movement.py` checks the corrections and the needles, `export_redbaron.py` takes along cockpit texture, eye point,
axes, end poses and the occlusion of the interior.

## Coordinates in the model

Nose = -Y, left wing (as seen by the pilot) = +X, up = +Z. Origin: propeller axis at the station of the wing leading
edge.

## Sources

- https://en.wikipedia.org/wiki/Fokker_E.III (length, height, wingspan 9.52 m, area, chord)
- https://riseofflight.com/store/aircraft/fokker-eiii/ (wingspan 10 m)
- [1] https://commons.wikimedia.org/wiki/File:Fokker_E.111_(M.14V)_monoplane_downed_behind_Allied_lines_in_France_in_WWI_(29419242013).jpg
- [2] https://commons.wikimedia.org/wiki/File:Fokker_E.II_69_15.jpg
- [3] https://commons.wikimedia.org/wiki/File:Fokker_E_II_Nowarra_photo_(21447232021).jpg
- [4] https://commons.wikimedia.org/wiki/File:1915_Fokker_E.I.jpg
- [5] https://flyingmachines.ru/Site2/Arts/Art62249.htm (Herris/Scott, Fokker Aircraft of WWI, vol. 2, photos with captions)
- [6] https://commons.wikimedia.org/wiki/File:Fokker_E.III_Eindecker_(210-16)_(18847045099).jpg
