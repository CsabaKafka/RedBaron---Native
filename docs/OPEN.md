# Assumptions and open questions

What the original does is only certain where we could read it from the data, measure it in screenshots or check it by
playing. This file records everything else. Three terms are used throughout:

- **Confirmed:** measured in the screenshots (ps_000 to ps_096), read from the data or `RB.EXE`, or confirmed by playing
  the original.
- **ASSUMPTION:** plausible, but without proof. Marked the same way in the code.
- **Our choice / our addition:** a deliberate change from the original. All display changes can be switched back in
  GRAPHICS OPTIONS.

The measured numbers for the refined airplanes are in the comments of `src/render/mesh.cpp`, next to the values they
explain. The textured models have their own `MEASUREMENTS.md` in `model-sources/`.

## Reading the data
| Topic | Assumption | Code |
|---|---|---|
| Precedence | Loose files take precedence over files with the same name in the volume | `formats/archive.h` |
| Palettes | CANVAS.SCR → CANVPAL, BRITBODY → B-SALUTE, GERMBODY → G-SALUTE, OFFICER → PRECORD, ESNTL and PARTS → PS. Found by comparing all 35 palettes by eye; OFFICER looks just as right with MEDALS.PAL. The image viewer shows a "?" there | `formats/image.cpp` |
| FIGHTER.DAT: count | The number of entries is not in the file. Chosen is the only number n for which exactly n names follow after n·9 bytes and all name positions are valid (loose file 22, volume 17). The original presumably has the number built in | `formats/fighters.cpp` |
| FIGHTER.DAT: values | Byte 2 = design (0 biplane, 1 triplane, 2 monoplane, 3 pusher) matches all names but is not confirmed. Bytes 3 and 4 are month and year of introduction (confirmed as the sort key), the rest is not understood | `formats/fighters.h` |

## Drawing the 3D models
| Topic | Assumption | Code |
|---|---|---|
| Circle (type 1) | The pilot's head; always drawn as a disc turned toward the viewer | `render/raster.cpp` |
| Switch 2 | Emblems of individual aces. The group per ace airplane is measured in the screenshots (ps_028 to ps_074), VIEW AIRPLANES shows none (ps_075 to ps_096). Where the original takes the group from is unknown; in the code it is a table | `app/aceliveries.h` |
| Missing alternative | If a part does not have the chosen group, it is left out (for MORANE a neighboring part takes over its strut) | `render/raster.cpp` |
| Second group with switch -1 | Never drawn because it contains broken geometry | `render/raster.cpp` |
| Mirroring | +x is on the right in the direction of flight. The models are symmetric and prove nothing. The only hint: this way the SPAD_7 carries a "2" (Guynemer's number), mirrored it would be a "5" | `render/raster.cpp` |
| Hiding | The original presumably had no z-buffer. Coincident faces: the later one in the file lies on top (1.5 units of tolerance, for parallel faces of the same part 4 % of the radius) | `render/raster.cpp` |
| Edge-on view | Two-sided faces that are narrower than a pixel stay visible as a line | `render/raster.cpp` |
| Line width | 1 pixel at 320x200, 2 pixels at 4 times the resolution | `render/raster.cpp` |
| 3D viewer (F3) | Sky color, viewing angle and initial view are freely chosen | `app/modelviewer.cpp` |

## Menus
Code: `app/menu.cpp`, `render/menustyle.cpp`

- **Layout:** panel, buttons, bars, ornaments (PARTS.BMP) and titles are measured in the screenshots ps_000 to ps_003, not
  read from game data. Where the original takes them from (built in?) is unknown.
- **Gradient of the panels:** diagonal sequence of the colors 226 to 237 with period 444 (2 steps per column, −3 per row),
  reproduced by a rule that hits all 444 values. The reference point is the top left corner of the panel, for the title
  plate 5 pixels to the left of it.
- **Buttons, title plate, embossed text:** frame colors and shading (light 243 above, 246 face, 252 lower edge; title 208
  with 227 and 235) read from the screenshots. Descenders reach into the frame line and appear there in color 250
  (confirmed by the "Q" of QUIT and by "Royal Flying Corps"). Horizontal position of the text: x0 + (button width − text
  width + 2)/2, rounded down; confirmed by all buttons, also with an odd width (ps_015).
- **Highlighted button:** confirmed: the original highlights nothing when the mouse passes over it; the look in
  ps_001/ps_003 (darker face, text 1 row higher) belongs to the selection with the arrow keys. **Our choice:** the
  button below the mouse pointer is highlighted here as well.
- **Mouse pointer:** image 0 of ESNTL.BMP, the tip is the top left corner (matches all 4 screenshots). Confirmed: when a
  menu opens, the original puts the pointer on the first button (top left with two columns). **Our choice:** not done for
  now.
- **Mouse:** confirmed: releasing the left button triggers. ASSUMPTION: only if it was pressed and released on the same
  button. Right click (one level back) is our addition.
- **Keyboard:** confirmed: arrow keys select, Enter and space trigger like a left click. Up/down run through all buttons
  column by column (left from top to bottom, then right) and start over at the end. The pointer jumps to the center of
  the selected button every time. Esc jumps straight to the main menu in the original and ends nothing there. **Our
  choice:** Esc goes back only one level (notice → menu → main menu). ASSUMPTION: without a selection the first arrow key
  selects the first button; left/right switch to the other column of the same row. F2 (image viewer) is our addition.
- **Notice "COMING IN A LATER STAGE":** our own design in the style of the buttons; the original does not have this case.

## GRAPHICS OPTIONS (our addition)
Code: `app/graphics.cpp`, `app/ui.cpp`

The G key opens a menu for the display on every screen and closes it again. It is styled like the menus of the game: per
option a button group ON | OFF like the "Radio Button Group" of Salesforce, a selected ON in green, the top row for all
options, and an explanation of at most two sentences on the right.

- **Freely chosen (ASSUMPTION):** design after the dialog VIEW WHOSE AIRPLANES? (ps_015: black background, PS.PAL, dialog
  panel, engraved title, buttons of the game); on the left a button with the name of the option (toggles), next to it the
  group ON | OFF (15 rows high, FONT3, shared divider). Not selected: raised like the buttons of the game (face 249, below
  the pointer 252). Selected: pressed in with light and shadow swapped, ON green, OFF dark copper (237). Also free: the
  position of all parts, the order of the options, and CONTINUE, Esc, right click and G for closing.
- **Green:** PS.PAL has none. In its copy of the palette the menu sets the entries 1 to 4, which it does not use
  (checked), to green (120,205,105 / 52,150,60 / 22,88,30, text 235,255,225).
- **Top row:** ON is selected when all five are on, OFF when all are off, otherwise neither. ON and OFF set all; the name
  button switches all off if all are on, otherwise all on.
- **Saving:** every change writes `graphics.ini` next to the EXE (keys HIGH_RESOLUTION, ORIGINAL_SKY, TRUE_COLOR,
  DETAILED_MODELS, DETAILED_SCENERY with 0/1, through a temporary file); the window reads it at the start. Missing or
  invalid entries give the defaults. It is a separate file because `redbaron.ini` belongs to the player and is never
  written. The `grafik.ini` of earlier versions with its German keys is read as long as there is no `graphics.ini`.
  Commands such as `--render-screen` do not read either, so they give the same images regardless of the settings.

## VIEW AIRPLANES
Code: `app/airplanes.cpp`, scene in `render/raster.cpp`

### Selection dialog
Confirmed (ps_015): first the dialog VIEW WHOSE AIRPLANES? asks for German Air Service, Royal Flying Corps or Famous Aces
(plus CANCEL). Black background, palette PS.PAL, national insignia PARTS 17 (cross), 16 (roundel), 24 (disc); checked
pixel by pixel. Title in FONT3 bold (every glyph twice, shifted by 1 pixel, advance + 1), colors 234/231/225, 11 pixels
from the left edge of the panel (ASSUMPTION: not centered).

Confirmed: in the original CONTINUE leads from the viewer to the main menu. **Our choice:** the button is called BACK;
BACK, Esc and right click lead back to this dialog, and CANCEL leads to the main menu. ASSUMPTION: Esc and right click in
the dialog work like CANCEL; arrow keys cycle through the buttons.

### List, models and texts
- **Order:** loose files take precedence (22 airplanes, 10 German, 12 Allied). Confirmed (ps_075 to ps_096): the
  airplanes of a side are sorted by introduction (FIGHTER.DAT byte 4 year, byte 3 month), selection sort in ascending
  order, for ties the first value wins; this explains both sides including the tie Pup/Nieuport 17. German Air Service
  starts with the Fokker Eindecker, Royal Flying Corps with the Nieuport 11. PREVIOUS/NEXT wrap around.
- **Model and side:** name → TBL model and Allied/Central Powers through a table of names; the files do not refer to each
  other. Roundel PARTS 14 for Allied airplanes (confirmed for the Spad 7), Iron Cross PARTS 15 for German ones (confirmed
  for the Fokker Eindecker).
- **Frame:** title bar, ornaments, lower bar, text field, buttons and arrow diamond measured in ps_004, checked pixel by
  pixel with ps_004 and ps_005 (title, sky, lower bar except the text field). Title centered around x = 161.
- **Text:** confirmed (ps_004, ps_005): the line ends in FTEXT.DAT are ignored and the text is wrapped anew with FONT3
  (color 248, line spacing 6), in the original at a width of 230 to 232 pixels in a field (64,149)-(306,172). **Our
  choice:** the field is narrower to make room for ROTATE, (64,143)-(250,172), wrapped at 182 pixels, with 4 lines from
  y 146 on. Longer texts are cut off at the edge of the field.
- **Livery:** measured per model in the normal view (ps_075 to ps_096, all 22 airplanes): camera fitted to outline and
  shadow, per zone the most frequent color under its pixels. ASSUMPTION: zones that are not visible carry the color with
  the most pixels. The original shades every face (see "Open questions"); here every zone has one color. Models without an
  entry carry the British green (99, 90, 99, 95, 90, 90; our choice).

### Operation
- Confirmed (ps_006 to ps_014): nothing moves without input. In the original every click on the right or left arrow moves
  the camera by about 7.3° around the airplane, and the landscape turns along (measured 7.1/13.8/21.9° after 1/2/3 clicks
  to the right). Up/down zoom; down increases the horizontal distance by the factor 1.21 (ps_011), the eye height stays.
- **Our choice:** the camera glides as long as an arrow is pressed and the pointer stays on it; left/right it orbits the
  airplane, up/down it rises or sinks while it keeps looking at the airplane, and the horizon moves along. No zoom, no
  steps per click. ASSUMPTION: orbiting 1.5 radians per second (about 86°), raising/lowering 0.5 radians per second from
  0.1 below to 0.6 above the initial tilt (about −6° to +34°).
- A pressed button looks like a button below the mouse pointer does here (ps_014, pixel by pixel).
- Confirmed: rotation and zoom are kept when paging (here: rotation and height), the initial view only appears after
  starting the game. So the camera also stays after leaving and opening the view again (ASSUMPTION: also when changing the
  side).
- Arrow keys cycle through the buttons (the pointer jumps along), Enter/space trigger, page up/down page.
- **ROTATE (our addition):** button to the right of the text field, or the R key; the camera orbits the airplane with
  0.7 rad/s until it is pressed again. Switched on it looks like a selected button.
- **Zoom (our addition):** the mouse wheel magnifies the image around the center of the airplane; the camera position
  stays. ASSUMPTION: step 1.15, limits 0.6 and 6, kept when paging, Home sets 1. At 1 the image is unchanged; otherwise
  the original's rule for leaving out objects is switched off, so hangars appear at the edge that the original omits.

### Scene
- Confirmed: sky in bands of 4 rows (color 63 at the horizon to 49, above that 48), ground from the horizon row on 3 rows
  in color 119, below that 125 (ps_075, ps_085 and the backgrounds of all horizons at the left edge; ASSUMPTION: fixed
  number of rows). Airplane on wheels and tail skid with a black shadow (64).
- Confirmed: when paging the background stays exactly the same. Both sides show the airplane with its nose to the left in
  front of hangar and flag at first; German Air Service with horizon 78 (ps_075 equals ps_006), Royal Flying Corps 74, the
  same places as for Udet and Fonck. ps_004 and ps_005 were taken with a rotated camera. Title and sky (rows 0 to 35) of
  all 22 airplanes are checked pixel by pixel.
- ASSUMPTION: camera, focal length and direction of the light were found by comparing outlines; the Allied side has the
  same initial rotation as the German one (small deviation). In the original the camera frames every type a little
  differently. The airplane is tilted so that the first point behind the lowest one touches the ground.
- **Darker sky (our choice):** in VIEW AIRPLANES and Famous Aces the colors 48 to 63 get a gradient from hazy light blue
  (162,182,204) at the horizon to deep blue (70,114,176) at the top (in FIGHTER.PAL a pale gray blue to gray). Color
  numbers and bands stay those of the original, only the RGB values change; airplanes, landscape and frame do not use 48
  to 63 (checked). The colors are freely chosen (ASSUMPTION). Realistic Sky off or `--original-sky` shows the original.

### True color (our addition)
True Color off or `--256-colors` switches back to 256 colors. The color numbers are created unchanged, and the screenshot
tests keep comparing them. Frame, buttons, text and pointer keep their palette colors. All values are chosen by eye
(ASSUMPTION): brightness of a face 0.82 + 0.38 · incoming light (sun as for the shadow, lines and circles 0.95); sky as a
continuous gradient through the colors 63 to 48, the middle of every original band carries exactly its color; ground by
distance from 125 (below 3500 units) to 119 (above 6000, where the original shows its band at the horizon); haze toward
the sky color at the horizon with the share 0.4 · (1 − e^(−depth/60000)), also on the landscape; the shadow halves the
brightness of the ground.

### Landscape
Code: `app/airplanes.cpp`, `render/raster.cpp`

- Confirmed: objects from PTPLANE.TBL, placed by PTPLANE.WLD; switch 0 selects the side (flag, hangar roofs). The
  landscape has its own camera in world units and is drawn before the airplane.
- Confirmed: the camera looks horizontally (flagpole vertical); both sides show the same section, only shifted by the
  horizon row. Measured on the background plates (most frequent pixel value per position over ps_028 to ps_096): eye
  (633.5, 319.8) at height 136.2, heading −2.3827 rad, focal length 132.3 (flagpole, six treetops, hilltop and 21 points
  on the edges of the ground areas below 1 pixel on average).
- ROTATE: the camera orbits a point 679 units in front of the eye (fitted jointly to ps_008 to ps_010 and ps_004/ps_005);
  for ps_004 landscape and airplane camera give the same rotation (88.7° and 88.9°). When it rises, the eye moves so that
  this point stays in place.
- ASSUMPTION: aspect ratio 1.2 as for the airplane; always the finest detail level; ground areas (tag byte 00) first and
  without depth comparison, everything else with its own depth buffer, the airplane always in front.
- ASSUMPTION: an object is left out if its origin lies behind the eye or its circle with the header radius (projected at
  the depth origin + radius) lies completely beside the image. The only evidence: no hangar is visible on the left in
  ps_006/ps_075, but the trees at the right edge are.

### Famous Aces
Code: `app/aces.cpp`, `app/aceliveries.h`

- **List:** confirmed (ps_017 to ps_022): aces from ACE.DAT, first the German, then the Allied ones, by victories in
  descending order (ties: see FORMATS.md), portrait from the loose HEADS.BMP, biography below. Checked pixel by pixel with
  all six screenshots including the pointer. Confirmed: the arrow fields move the selection by one row and the list scrolls
  along. ASSUMPTIONS: the biography is wrapped with FONT1 at 324 pixels but drawn with FONT3 (the only rule that matches
  all four screenshots with a biography); the arrow keys work like the arrow fields; a click on a row selects it; page
  up/down, Home, Enter = SELECT, Esc and right click = CANCEL. In the original CANCEL leads to the main menu; **our
  choice:** back to the selection dialog.
- **Airplanes:** confirmed (ps_023 to ps_074, one image per airplane of every ace): SELECT shows the viewer with the title
  "SHORT NAME'S PLANES", the insignia of the ace's side and the lines from APLANE.DAT. All views show the airplane like
  German Air Service with its nose to the left, even for the Allies. The horizon row depends on the ace (72 to 78, the
  same for all airplanes of an ace, presumably their airfield). Title bar and sky (rows 0 to 39) are checked pixel by pixel
  for all 25 aces, the lower bar with ps_023 and ps_026. Udet's Eindecker (ps_031) equals ps_006 except for the stripe.
- **Livery:** measured per airplane as above. ASSUMPTION: zones that are not visible (mostly 2 and 5) carry the most
  frequent color of the airplane. Patterns within a zone (Bishop's stripes, the red on Ball's S.E.5a) are missing.
  ASSUMPTION: apart from that the camera is as for German Air Service. The lines are joined into one text and wrapped anew
  in the narrower text field.

## Refined airplane meshes (our addition)
Code: `render/mesh.cpp`, `render/raster.cpp`

Shown refined are ALBA_D2, ALBA_D3, FOKE3 and HALBD2; the other German airplanes will follow one by one. The rules below
are written for all German airplanes and checked for all of them (`--dump-model` rebuilds every model). Detailed Models
off or `--original-models` shows the original, the Allied airplanes stay unchanged.

### General rules
- **Fuselage:** the part without switch that has the most polygons in zone 4, plus parts without switch and lines whose
  polygons lie mostly in zone 5, cover both sides and reach the fuselage (nose of HALBD2, SIEMENS, FOKD8). Faces whose
  corners all lie on a larger fuselage face are overlays (cockpit), the others form the hull. Width, upper and lower edge
  come from sections of the hull at fixed y; the colors from the original face hit by a ray from the axis.
- **Wings and tail:** flat faces with a livery zone in a plane x = const or z = const (also tilted up to 15°, deviation at
  most 1 unit), plus flat faces without a zone that are neither wheel nor marking and do not lie in a larger polygon of the
  same plane (white rudder of FOKE3 and FOKDR1, plank struts of the Dr. I, axle fairings, tail skids). Faces without a zone
  inside such an outline are crosses and markings; those close to the hull are markings on the fuselage.
- **Spinner:** a part made only of zone 5 in front of the fuselage.
- **Freely chosen (ASSUMPTION):** cross section as a superellipse with n = 2.4 and 24 corners, smoothed along the length
  over ±18 units, rings every 8 units; airfoil NACA 4 digit, wings (span above 0.35 model radii) 9 % thick with 3.5 %
  camber at 40 %, tail 7 % symmetric, flat faces less than 12 units deep 35 % like the struts; spinner as a half ellipsoid
  to the tip of the original.
- **Wheels:** flat polygons without a zone with at least 6 corners in a plane x = const below the fuselage, raised so that
  the wheel stands on the ground like the original. Tire 22 % of the radius in color 67 (ASSUMPTION: the black 192 of the
  original shows no roundness in true color).
- **Propeller:** the parts with switch 0 are arc strokes in the original (motion blur); instead there is a resting
  two-blade propeller with the radius of the strokes. Without a spinner it sits on a shaft with hub and nut. Freely chosen:
  wood color 40, blade chord up to 13 % of the radius, pitch 20° at 0.75 radius, blade 55° off the vertical, shaft radius
  3 % and hub radius 12 % of the propeller radius.
- **Struts:** every line of the original (except the propeller) becomes a tube with a streamlined section, 7 units deep and
  35 % of that thick; the line stays below it so the strut is visible even where the tube is narrower than a pixel.
- **Wires:** the Eindecker has them in the original (lines in color 72 that end at a wing outside the fuselage and are
  flatter than 1 : 2). Fokker Dr. I, D. VII and D. VIII get none (ASSUMPTION after the real airplanes: cantilever wings).
  For the other biplanes they are **not in the data** (ASSUMPTION after the usual pattern of a braced biplane): in the
  inner bay flying and landing wires, in every further bay a cross between neighboring struts, and a cross between the
  front landing gear struts. Model: front view of the Halberstadt D. II.
- **Box fuselage:** Fokker Eindecker and Dr. I did not have a round fuselage. For FOKDR1 (prepared, not shown yet) only the
  cowling stays round; behind it every section is the outline of the original, sampled in 96 directions, shaded flat. The
  corners are 1.0 (FOKE3) and 0.5 units off those of the original on average. Whether further German types need a box
  fuselage is open.
- Ground height and tilt of the airplane still come from the original model. Broken alternatives stay as in the original.

### Types after three-view drawings
Dimensions and positions stay as in the game, the shapes come from the drawing (`kTemplates`). The scale, all measured
sections and positions and the assumptions about single parts are in the comments of `render/mesh.cpp`. In short:

| Model | From the drawing | Main assumptions | Still missing |
|---|---|---|---|
| FOKE3 | sections A-A to C-C, airfoil D-D (5.2 % thick, 4 % camber), round outlines of the tail, position of the propeller, machine gun | transition to the box from y −30 to −94; part 12 of the original is the gun; tail 3 % thick; roundings 45 % of the shorter edge | ribs, holes in the cooling jacket |
| HALBD2 | sections A-A to C-C, airfoil D-D (4.3 %, 4.3 %), propeller with hub, tail struts, engine with exhaust, gun on the right shoulder | shape A-A up to the cockpit; nose closed by a dome; core between the cylinders; straight stubs; chimney shifted forward by 9.4 units; length and rear end of the gun; colors | ribs next to the engine in the front view (carburetor?), horizontal pipes, radiator, ribs |
| ALBA_D2 | sections A-A to C-C, airfoil D-D (4.5 %, 4.7 %), pointed spinner in the ring of the cowling, two guns, tank, radiators, exhaust | everything on the fuselage stretched sideways by 36/30.5, because the fuselage is wider in the game; engine as a block; the narrow structure above it is a water tank; course of the collector; colors | ribs, slots in the jacket, ventral fin after the drawing, foot below the radiators, pipes above the engine |
| ALBA_D3 | seven sections, blunt spinner, two guns, engine, exhaust, water pipe, radiator in the upper wing | airfoil as D. II (none drawn); stretched sideways by 36/31; lengths stretched from the cowling to the rudder; exhaust as D. II | filler neck of the radiator (would rise 12 units above the original), cutout of the upper wing above the cockpit, the narrow lower wing, ribs |

Engine, exhaust and guns are drawn with a depth offset of 0.3 instead of 1.5, because faces just behind them would cover
them otherwise. `--level` shows an airplane level instead of on its tail skid for comparison with a drawing.

## Textured models from Blender (our addition)
Code: `render/textured.*`, `render/raster.cpp`, `formats/rbm.*`; sources in `model-sources/`

- **Fokker Eindecker:** `models/FOKE3.rbm` takes precedence over the refined mesh; Detailed Models off shows the original.
  Our decision: same length as the game model (461 units, 64 per meter), not distorted, therefore a wingspan of 631 instead
  of 804 units. Nose and wheels lie as in the original; ground height and tilt come from its own wheels and tail skid.
  Famous Aces and `--zones` keep the refined mesh because the texture has no livery zones.
- **Display (ASSUMPTION, by eye):** brightness 0.60 + 0.40 · incoming light, darker than for the plain-colored models
  because the light covering would burn out; ribs as grazing light in the texture; wires 1 pixel wide; color numbers by the
  nearest palette color without 48 to 63 (sky) with a 4x4 dot pattern, deflection 20.
- **Wooden hangar:** object 5 of the landscape (the long hangar) shows `models/PTPLANE-5-0.rbm` (German) or `-1.rbm`
  (Allied); Detailed Scenery off or `--original-scenery` shows the original. Length, depth, ridge, position and width of the
  door, row of windows and roof color per side come from the original (ASSUMPTION: 1 model unit = 1 unit of the landscape).
  Different: door 3.35 m instead of 2.72 m high so the taller airplanes fit through, split into three sliding doors that
  stand open; roof overhang; apron. The Allied roundel runs across the ridge; in the original only its front half lies on
  the roof. Brightness as for the plain-colored objects next to it; the darkness inside is part of the texture. As in the
  original the building casts no shadow on the ground.
- **Tent hangar:** object 6 (the four nearby hangars) shows `models/PTPLANE-6-0.rbm` on the German side, a German
  aircraft tent from `model-sources/buildings/tent-hangar`; the Allied side keeps the tent of the original. Footprint
  and direction of the opening from the original; different: roof 35° steep after
  a photo of 1918, ridge 6.62 m instead of 4.38 m, opening 4.20 m high so an Albatros D.III fits, natural canvas instead of
  green and gray. ASSUMPTION: timber frame, panel width, shade of the canvas, guy ropes and curtains (no regulation or
  dimensioned drawing found; sources in its MEASUREMENTS.md). The darkness inside comes from the share of open sky per
  corner, as for the beams of the wooden hangar. The Allied tent (group 1) is still open.
- **Watch tower:** object 10 shows `models/PTPLANE-10.rbm` on both sides (one file without a side, as the original
  tower is the same for both), a timber tower from `model-sources/buildings/watch-tower`. Legs at the ground, cabin size,
  platform height, top and position from the original; the model is drawn in world units, without the scale 1 of object
  10. Different: a middle frame with a landing at 4.70 m (two X braces per face instead of one, after a photo of
  Boistrancourt, 1918), two windows per side, two ladders and a trap door, a board roof with overhang. ASSUMPTION:
  timber sizes, windows, ladders and the dark color of the frame (sources in its MEASUREMENTS.md).
- **Flagpole:** object 8 shows `models/PTPLANE-8-0.rbm` (German) and `PTPLANE-8-1.rbm` (British), a wooden pole
  with a waving flag from `model-sources/buildings/flagpole`. Height of the pole, height of the flag at the pole, the
  sag of its upper edge and the position from the original. Different: the German flag is the plain black, white and
  red flag of the Empire without the Iron Cross of the original (that war flag dates from 1922 to 1935), the cloth 2:3
  (British 3:5) instead of 3:4, waving folds, a mound of turf (German grassy, British sandy) 1.80 m high instead of the
  pointed pyramid, a ball on top. ASSUMPTION: mound, pole of wood and its fittings, colors of the cloth (no photo of a
  flagpole on an airfield of 1914–1918 used; sources in its MEASUREMENTS.md).
- **Thin bars from afar (our choice):** a triangle of our scenery models that is narrower than a pixel is also drawn as a
  line along its longest edge, in the color of the texture there; otherwise the legs and braces of the tower fall apart
  into dots, where the original draws lines. Applies to the ropes of the tent and to the pole of the flag as well.
- Further objects can be replaced with files after the same naming pattern. The trees are still those of the original.

## Cockpit view (our addition)
Code: `app/cockpit.*`, `render/raster.cpp`

Not a copy of the original cockpit images: the view from the eye point of the Blender model (part `Pilot_eye`). No flying
yet. ROTATE moves up 6 rows for the COCKPIT button, only if the airplane has a cockpit.

ASSUMPTIONS: initial view 20° down, 90° across the image, zoom 0.75 to 6 times, looking around up to 165° to the side; the
head stays upright to the horizon and moves up to 20 cm across and 10 cm higher when looking sideways (only this way the
compass is visible, checked on the model); 1 model unit = 1 unit of the landscape, the airplane stands at the pivot of the
landscape camera; the original's rule for leaving out objects is switched off here; wires 3.5 mm thick; brightness inside
0.4 + 0.6 · square root of the open sky, computed during the export. Labels of the dials: ASSUMPTION, see
`model-sources/aircraft/fokker-e3/MEASUREMENTS.md`.

## Engine, controls and gun (our addition)
Code: `app/motion.*`, `app/joystick.*`

Display and sound only, no flight physics. Built for all airplanes; so far only the textured Eindecker has moving parts.

### Moving parts
E switches the engine, W/S/A/D move the stick with wing warping, elevator and cables, Y/X rudder and pedals (keys for the
rudder: ASSUMPTION). ASSUMPTIONS: spinning up with a time constant of 0.9 s, slowing down with 1.6 s, running down in about
4 s; fuel pressure 0.28 atm from idle on, falling slowly after switching off; needles tremble by a good 1°; altimeter at
zero on the ground; stick at its stop within 0.3 s. Between 12 and 35 rad/s the blades blend into a disc whose opacity is
the share of blades and cylinders per ring (with 256 colors as a dot pattern); its shadow is left out. Normals do not
follow the control surfaces (deflection up to 25°).

Compass card: the airplane stands, its heading does not change. ASSUMPTION: damped swing with a period of 2.6 s, nudged by
the torque at engine start, 12° deflection at full rudder and full engine speed. When flying, the heading would be added.

### Joystick and pedals
Order of the axes X, Y, Z, Rx, Ry, Rz, slider as in SDL/DirectInput; which ones exist is read from the HID descriptions.
ASSUMPTIONS: Z is the twist grip on the URSA MINOR and the rudder on the T-Rudder; positive values mean right and pulled
(not yet confirmed on the devices); dead zone 5 % (the stick reports 2.9 % at rest), curve 0.6 · x + 0.4 · x³, full
deflection from 99 % of the travel, controls follow with a time constant of 0.03 s, changes below 0.1 % count as noise.
Buttons: 37 = gun, 39 = cut the ignition, counted from 1 as in Windows (36 and 38 in SDL), can be changed in
`redbaron.ini`. The mini stick and the other buttons have no function yet.

### Throttle and idle
- Confirmed: manual p. C-5 (1 = idle, 9 = full throttle, + and − in steps); RB.EXE: the keys 1 to 9 set 0, 43, 86, 128, 160,
  180, 200, 232, 256, + and − change it by 20 (not built in here). Engine speed of the original: without airspeed 3/4 of the
  throttle setting, so 0 at throttle 0 while the sound keeps running; that is how it sounds here too. Key 0 = full throttle
  has not been checked in the original.
- **Different:** the visible propeller keeps turning at idle. ASSUMPTION: 550 rpm (500 to 600 on the ground are given by the
  pilot Fred Murrin in HistoryNet, "The Truth About Rotaries", and by a post in the CombatACE forum for rotary engines in
  general; no evidence for the Oberursel U.I), 1200 rpm rated speed of the U.I (Wikipedia), linear in between.
- **Historically disputed:** the manual (C-5) and flugzeug-lexikon.de say that rotary engines or the U.I could not be
  throttled and that the power was controlled with the cut-out button of the ignition (blip); Wikipedia (Rotary engine) calls
  this a misconception, the related Gnome Delta had a Bloctube carburetor. We found no operating manual of the U.I.
- ASSUMPTION for the throttle axis: axis 6 of the URSA MINOR, rear = largest value = idle, 2 % end zone each, takes over
  after moving by 2 %.

### Blip button
Not in the original. Model: the cut-out button of the ignition on the stick of rotary engines (manual p. C-5). While it is
pressed, the engine speed falls as after switching off and the sound stops at once; when released the engine returns to the
selected throttle. ASSUMPTION: the engine recovers at any speed above zero; on the ground, without airflow, it stops after
2.6 (idle) to 3.6 s (full throttle) and has to be restarted with E.

### Machine gun
- Confirmed: space fires (manual p. C-10; here in the cockpit and, our choice, in VIEW AIRPLANES as well, where only Enter
  triggers the buttons for the Eindecker); RB.EXE plays sound 1 of SIMSNDS.SNG for every shot of the player. Register values
  as from the original driver (checked in an emulator).
- ASSUMPTIONS: 60 ticks per second, so the note lasts 0.1 s; 400 rounds per minute. In the original the rate of fire depends
  on the frame rate (MG.DAT: rate of fire 200, counted per frame); german1914.com gives 300 to 400 synchronized and 500 to
  700 free, Wikipedia about 500 for the MG 08. Independent of the engine speed, even with the engine stopped.
- Muzzle flash: our addition, 0.05 s, size and colors by eye, at the front end of the parts `MG` or `MG_…` of the RBM.
- **Still missing, part of the air combat (stage 8):** bullets, hits, ammunition supply, jams and the U key.

## Engine sound
Code: `formats/sound.*`, `audio/*`

- Confirmed in RB.EXE (sound module and engine function): sound 2 of SIMSNDS.SNG, replaced by sound 3 in outside views;
  pitch = 4000 + 11000 · engine speed / 4096; the sound runs down until the speed is below 10. Register values compared with
  the original driver (in an 8086 emulator): equal.
- ASSUMPTIONS: full engine speed on the ground = 3072 of 4096 (full throttle without airspeed, formula from RB.EXE); the
  sound follows the visible engine speed above idle instead of the control loop of the original and goes silent at idle speed
  after switching off; full volume at any distance; high-pass filter 8 Hz.
- The OPL2 reproduction is written from scratch after the known behavior of the chip and differs from another emulator by
  0.5 dB per third-octave band on average.
- Not reproduced: sound 23 of the engine, which RB.EXE plays when flag 8 of the airplane is set (presumably damage), the
  other sounds and the music.

## Provisional
- **Menu:** main menu and FLY SINGLE MISSION match the screenshots pixel by pixel (test `ui`, only runs if the folder
  `referenz/` with the screenshots exists). The other buttons only show a notice.
- **VIEW AIRPLANES:** dialog and frame match the screenshots, the scene is an approximation. For matching further
  screenshots: `--render-screen airplanes` with `--zones` and `--camera`.

## Open questions
- TBL: `color2` differs from `color1` for about 5 % of the faces. `color1` is drawn.
- TBL: flag 0x20; unknown bytes in part and face group; 2 bytes per face (EGA colors?); unit of the detail threshold.
- Where the squadron and ace colors for the 6 CLG zones come from (also the livery in VIEW AIRPLANES).
- Ace emblems (switch 2): how the original chooses the group of an ace (file or built in). Known gaps:
  - Spad 7 and Spad 13: group 0 (line on the wing) is not confirmed by any screenshot. Group 1 of the Spad 7 ("2",
    Guynemer's number) is not even shown on Guynemer's Spad 7 (ps_066).
  - S.E.5a: groups 2 and 3 differ only in a few pixels. Bishop carries 2, Ball 3, measured in ps_059 and ps_070.
- Shading: FIGHTER.PAL consists of color rows from dark to light (among them gray 64–87, green 88–99, blue 100–111, red
  24–35). In ps_004/ps_005 a zone carries several tones of the same row depending on the face (Spad fuselage 98/99, Nieuport
  fuselage 82/84/85/87, horizontal faces brightest). So the original presumably shades by the direction of the face and the
  light. The rule is still open.
- VIEW AIRPLANES: does the original keep the last airplane shown when it is opened again? Does the camera stay when the side
  changes?
- Speed and order of the propeller phases.
- Structure of BALLOON, EXPLO, FLAK and SMOKE.
- TERR1-5: detail tag byte 0x80 (meaning unknown, the reader rejects it). In TERR4 one object and in MISC 10 of 20 objects do
  not match the known structure.
- PTPLANE.GI (and TERR1-5.GI): meaning unknown.
- Landscape in VIEW AIRPLANES:
  - Nearby objects appear about 10 to 15 % taller in the original: the tip of the flag is 3 rows higher (row 59 instead of
    62), the top of the tower in ps_004 3.5 rows; bases, ground edges and hills match. A free aspect ratio (1.05) halves the
    deviation but does not explain it completely.
  - Ground band at the horizon: whether it is a fixed number of rows or haze from a certain distance (then the band would
    change when the camera rises and sinks) is not confirmed (ASSUMPTION: fixed number of rows).
  - Which objects the original leaves out (the rule above is an assumption): ps_010 shows a narrow piece of the hangar at
    1224/0 at the left edge, which is left out here. With a strong rotation (about 160°) a hangar stands close in front of
    the camera here; whether the original shows it is not confirmed.
  - A screenshot with a rotation of about 160° to 180° and one from the side (90°) with a German airplane would test pivot
    and rule further.
  - Meaning of the detail thresholds; here always the finest level.
- Labels such as "LO" on FOKD7 are mirrored in the data and therefore stand the wrong way round on one side of the
  fuselage. That is not an error of the program.
