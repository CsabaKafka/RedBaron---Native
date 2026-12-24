# Manual

How to build, start and operate Red Baron Native, and where it deliberately differs from the original. An overview of
the project is in the [README](../README.md).

The program needs the original files of the GOG version. It only reads them and changes nothing.

## Building
You need Git, CMake 3.25 or later and the Visual Studio Build Tools with "Desktop development with C++". The first
time, CMake downloads SDL 3.4.22 and doctest 2.5.3 from the internet.

```
cmake --preset default
cmake --build --preset release
ctest --preset release
```

If Windows says that `cmake` was not found, open a new terminal.

## Starting
Double-click `build\bin\Release\redbaron.exe`. The EXE needs no further DLLs. The folder `models` next to it holds our
own models.

The settings are in `redbaron.ini` next to the EXE:

| Entry | Meaning |
|---|---|
| `data_path` | folder with the original files, for example `F:\Red Baron - Neu` |
| `fullscreen` | `1` starts in full screen |
| `dead_zone` | joystick: travel around the center without effect in percent, 0 to 50 (default 5) |
| `curve` | joystick: 0 = straight, 100 = finest around the center (default 40) |
| `invert_roll`, `invert_pitch`, `invert_yaw`, `invert_throttle` | `1` reverses the direction |
| `button_gun`, `button_blip` | joystick: button for the machine gun (default 37) and for cutting the ignition (39), counted from 1 as in Windows; 0 = none |

Missing entries use their default. The program never changes an existing `redbaron.ini`. The German names of earlier
versions (`datenpfad`, `vollbild` and so on) still work.

## Operation
Everywhere: **Alt+Enter** toggles full screen, **Esc** goes back.
**G** opens the menu GRAPHICS OPTIONS everywhere (our addition, the original does not have it).

### GRAPHICS OPTIONS
A menu in the style of the dialog VIEW WHOSE AIRPLANES? for the display of VIEW AIRPLANES and Famous Aces. Every row
has a button with the name of the option, next to it a button group ON | OFF (like the "Radio Button Group" of
Salesforce; the selected button is pressed in, ON is green) and a short explanation on the right. Every change is
saved in `graphics.ini` next to the program and read at the next start. If the file is missing, the `grafik.ini` of
earlier versions is read, otherwise the defaults apply.

| Button | Effect |
|---|---|
| All Enhancements | ON switches on all options below, OFF switches all off (then it looks like the original); the name button switches all off if all are on, otherwise all on |
| High Resolution | 1280x800 instead of 320x200 as in the original (default off) |
| True Color | true color with light, haze and soft shadow instead of 256 colors (default on) |
| Realistic Sky | darker sky, like a real one, instead of the pale colors of the original (default on) |
| Detailed Models | reworked airplanes (so far Albatros D. II, D. III, Fokker Eindecker and Halberstadt D. II) instead of the original models (default on) |
| Detailed Scenery | reworked buildings (the long wooden hangar, the watch tower, the flag and, on the German side, the four tent hangars) instead of those of the original (default on) |
| CONTINUE, G, Esc, right click | back to the previous screen |

ON and OFF set the option, the name button toggles it. Arrow keys up/down select the row, left selects ON, right OFF,
Enter or space toggle.

### Menu
Rebuilt after the original menu. Arrow keys select a button (up/down cycle column by column, left/right switch to the
other column), the mouse pointer jumps along. Enter or space trigger it, and so does a left click (when the button is
released). Unlike in the original, the button below the mouse pointer is highlighted as well. Esc and right click go
back one level (in the original Esc jumps straight to the main menu); in the main menu they do nothing.

| Button or key | Effect |
|---|---|
| FLY SINGLE MISSION | submenu, RETURN TO MAIN leads back |
| VIEW AIRPLANES | airplane view as in the original |
| QUIT | ends the program |
| F2 | image viewer |
| F3 | our own 3D viewer |
| all other buttons | notice "COMING IN A LATER STAGE" |

### VIEW AIRPLANES
Rebuilt after the original view. First the dialog VIEW WHOSE AIRPLANES? asks for the side (German Air Service, Royal
Flying Corps, Famous Aces; CANCEL leads to the main menu). Famous Aces shows the list of aces with portrait and
biography (ACE.DAT, HEADS.BMP), SELECT shows their airplanes (APLANE.DAT) in their own livery, with emblems such as
Udet's "LO" only for the ace concerned; CANCEL leads back to the dialog, BACK in the viewer back to the list.

The viewer shows name, national insignia and description from FIGHTER.DAT and FTEXT.DAT; the airplane stands on the
airfield. Behind it are hangars, flag, tower, trees and hills from PTPLANE.TBL/.WLD; hangar roofs and flag show the
colors of the side. Dialog and frame match the screenshots pixel by pixel. The landscape is fitted to the screenshots
and mostly within 1 to 3 pixels, the airplane itself is an approximation. The camera keeps its position until the
program ends, as in the original.

| Input | Effect |
|---|---|
| PREVIOUS / NEXT, page up/down | previous / next airplane (wraps around) |
| BACK, Esc, right click | back to the selection of the side (in the original the button is called CONTINUE and leads to the main menu) |
| arrow diamond | hold: the camera glides around the airplane (left/right) or up/down (in the original one step per click, and zoom; our choice) |
| ROTATE, R key | the camera orbits the airplane by itself, press again to stop |
| COCKPIT, C key | view from the pilot's seat, only for the Fokker Eindecker with the new model |
| E key | engine on and off, with sound; only for the Fokker Eindecker with the new model |
| W / S, A / D | stick forward / back, left / right, as long as held; only for the Fokker Eindecker with the new model |
| Y / X | rudder left / right, likewise |
| 1 to 9, 0 | throttle: 1 = idle, 9 and 0 = full throttle; steps of the original |
| mouse wheel | zoom in and out (0.6 to 6 times, for all airplanes) |
| Home | normal size |
| arrow keys | select a button, the mouse pointer jumps along; Enter triggers it, and so does space as long as it does not fire the gun |
| space | fire the machine gun as long as held; only for the Fokker Eindecker with the new model |

#### Joystick and pedals (our addition)
Stick and pedals move the controls continuously in the outside and cockpit view; a small deflection moves them only a
little. Set up are the WinCtrl URSA MINOR (stick, twist grip as rudder, throttle axis) and the Thrustmaster T-Rudder
pedals; for the rudder the larger deflection of the two counts. Other joysticks only move the stick. The devices can be
plugged in and out while the game is running. A held key takes precedence.

For the throttle the last one moved counts, number key or throttle axis. After the start the engine always runs at
idle, even if the lever is further forward; it takes over as soon as it is moved.

Button 39 (blip) cuts the ignition as long as it is pressed: the engine goes silent and loses speed, and comes back
when the button is released. On the ground it stops completely after about 3 seconds; then restart it with E. Button 37
fires the machine gun, 400 rounds per minute with the sound of the original and a muzzle flash. Bullets, ammunition
supply and jams will come with the air combat (stage 8).

#### Engine (our addition)
After pressing E the rotary engine runs at idle together with the propeller (550 rpm), at full throttle with 1200 rpm;
turning fast, both appear as a translucent disc. It keeps running when switching between outside view and cockpit and
stops when paging. The airplane stays where it is.

The engine sound is that of the original, generated from the game data at runtime as on the AdLib card. Its pitch rises
with the engine speed and it runs down after switching off. As in the original it sounds different inside and outside.
It is silent in GRAPHICS OPTIONS and with the window minimized. Without a sound device the program runs silently.

#### Cockpit view (our addition, no flying yet)
The view from the pilot's seat fills the whole image; the airplane stands at the same place in the landscape. Pressure
gauge, altimeter and the compass in the right wing root have dials. With the engine running the fuel pressure rises and
the needles tremble slightly; the altimeter shows zero on the ground; the compass card swings when the engine starts and
turns when the rudder is moved while the engine is running. When looking sideways the pilot leans over, so the compass
can be seen too (look right and down). The numbers are easiest to read with High Resolution, at 320x200 only when zoomed
in.

| Input | Effect |
|---|---|
| E | engine on and off |
| W / S, A / D | stick forward / back, left / right, as long as held; wings, elevator and cables move along |
| Y / X | rudder and pedals left / right, as long as held |
| 1 to 9, 0 | throttle: 1 = idle, 9 and 0 = full throttle |
| space | fire the machine gun as long as held |
| drag the mouse, arrow keys | look around |
| mouse wheel, page up/down | zoom in and out |
| Home | initial view |
| C, Esc, right click | back to the outside view |

#### True color (deliberate change from the original)
The scene is also computed in 16.7 million colors. Faces get brighter or darker with the position of the sun, the sky is
a continuous gradient, ground and landscape fade into haze with distance, the shadow darkens the ground instead of
painting it black. Frame, buttons, text and mouse pointer stay the original graphics.

#### Reworked airplanes (deliberate change from the original)
There are two kinds: a textured model built in Blender (so far the Fokker Eindecker) and meshes the program builds from
the original model while loading (Albatros D. II, D. III, Halberstadt D. II, and the Fokker Eindecker where the textured
model does not apply). The other German airplanes will follow one by one.

**The textured Fokker Eindecker (E. III)** has a covering with ribs, crosses on wings, fuselage and rudder, a rotary
engine, a machine gun and rigging. It is in `models/FOKE3.rbm` next to the EXE, is as long as the model of the game and
not distorted; the wingspan is therefore about 22 % smaller than in the original. With 256 colors a dot pattern mixes the
missing shades of beige. If the file is missing, and for Famous Aces (own livery per ace), the refined mesh appears. The
sources are in [model-sources/aircraft/fokker-e3](../model-sources/aircraft/fokker-e3).

**The refined meshes** have several thousand faces. The fuselage becomes round, wings and tail surfaces get an airfoil,
the spinner becomes a round tip. The wheels are round with tires, a two-blade wooden propeller replaces the arc strokes
of the original, and bracing wires hold wings and landing gear (the biplanes have no wires in the original; Fokker
Dr. I, D. VII and D. VIII stay without wires like the real airplanes, the Eindecker keeps its wires from the original).
The struts are streamlined tubes. Dimensions, outlines, colors and livery stay, crosses and markings lie on the new
surface. In true color the round faces are shaded smoothly. Size and position come from the game, the shapes from
three-view drawings:

- **Fokker Eindecker:** cowling and front fuselage are round and flat at the bottom (section A-A), behind that the
  fuselage turns into a box. The wing is thin and cambered (airfoil D-D), the tail is flat with round outlines. The
  propeller sits a little in front of the cowling on a shaft with a hub, the machine gun lies on the fuselage (cooling
  jacket, receiver, muzzle).
- **Halberstadt D. II:** at the front a fuselage with a flat dome and round lower corners (A-A), behind the cockpit a
  round back above straight sides (B-B), which turns into a box toward the tail (C-C). Airfoil after D-D, flat tail with
  round corners, propeller with a hub in front of the closed nose, thin tubes as tail struts. The engine above the edge
  of the fuselage is coarse: six cylinders with the band of cylinder heads, on it the stubs, the collector and the tall
  chimney on the right. The gun lies on the right shoulder of the fuselage next to the engine.
- **Albatros D. II:** round fuselage at the front (A-A), behind it round at the top with straight sides and a flat arc at
  the bottom (B-B, C-C), a pointed spinner inside the ring of the cowling, a thin cambered airfoil and a round tail.
  Coarse are the two guns in front of the cockpit, the tank above the engine, the radiators on the sides of the fuselage
  and the exhaust, which comes out on the right below the upper wing. The fuselage is wider in the game than in the
  drawing, so the sideways positions of the attached parts are stretched with it.
- **Albatros D. III:** fuselage sections round at the top with straight sides and a flat arc at the bottom, a blunt round
  spinner inside the ring of the cowling, two guns above the engine, the exhaust on the right, the water pipe from the
  engine to the upper wing and the radiator as a black field in the upper wing to the right of the center. The bracing
  wires follow the front view: one cross per bay and side.

#### Other changes
The original has no ROTATE; the text field is narrower for it and one line taller. In high resolution sky, ground,
landscape and airplane are computed at 4 times the resolution; frame, buttons, text and mouse pointer stay the original
graphics, magnified.

### Image viewer (F2)
| Key | Effect |
|---|---|
| arrow left/right, left click | change the image |
| arrow up/down | change the palette |
| P | restore the matching palette |
| space or Enter | overview or single image (BMP only) |
| page up/down | change the single image |
| mouse wheel | magnify the single image |
| Q | file from the volume or loose file |
| H | info line on/off |
| right click | back |

A "?" after the palette means that the assignment is an assumption.

### 3D viewer (F3)
| Key | Effect |
|---|---|
| drag the mouse | rotate |
| mouse wheel | zoom |
| arrow left/right | change the model |
| arrow up/down | detail level |
| D | wireframe |
| R | resolution 320x200 or 4 times that |
| A | rotate automatically |
| S | airframe intact or broken |
| P | propeller phase |
| V | markings |
| 1 to 6, click on a color field | choose the color of a livery zone |
| right click on a color field | reset this zone |
| backspace | reset all zones |
| Q | file from the volume or loose file (FOKD7) |
| Home | reset the view |
| H | overlays on/off |

Empty color fields mean that the model does not have this livery zone.

## Command line
```
redbaron.exe --export-images <folder>
redbaron.exe --render-model FOKDR1 image.png
redbaron.exe --render-model ALBA_D3 image.png --yaw 150 --pitch 30 --detail 4 --damage 1
redbaron.exe --render-screen menu image.png --mouse 100 106
redbaron.exe --render-screen single image.png --mouse 200 125 --click
redbaron.exe --render-screen graphics image.png --mouse 70 32 --click    (GRAPHICS OPTIONS, main switch clicked)
redbaron.exe --render-screen airplane-choice image.png --mouse 150 78
redbaron.exe --render-screen aces image.png 21 --mouse 0 199             (position 21 of the list selected)
redbaron.exe --render-screen ace image.png 0                             (airplanes of ace 0 in ACE.DAT)
redbaron.exe --render-screen airplanes image.png "Fokker Dr. I"
redbaron.exe --render-screen airplanes image.png "Spad 7" --zones 99 96 99 99 98 98 --camera 0.706 1.56 -0.01 0.32 0.164 148.6 0.126 -0.177
redbaron.exe --render-screen airplanes image.png "Fokker D. VII" --marking 0     (with Udet's "LO"; -1 = none)
redbaron.exe --render-screen airplanes image.png "Fokker Dr. I" --high-res       (1280x800)
redbaron.exe --render-screen airplanes image.png "Spad 7" --rotation 88.74       (rotated as in ps_004)
redbaron.exe --render-screen airplanes image.png "Spad 7" --no-scenery
redbaron.exe --render-screen airplanes image.png "Albatros D. II" --level        (level instead of on the tail skid)
redbaron.exe --render-screen airplanes image.png "Spad 7" --original-sky         (pale sky of the original)
redbaron.exe --render-screen airplanes image.png "Spad 7" --256-colors           (color numbers instead of true color)
redbaron.exe --render-screen airplanes image.png "Albatros D. III" --original-models
redbaron.exe --render-screen airplanes image.png "Albatros D. III" --original-scenery
redbaron.exe --render-screen airplanes image.png "Fokker Eindecker" --zoom 2.5   (as with the mouse wheel)
redbaron.exe --render-screen airplanes image.png "Spad 7" --world 633.5 319.8 136.2 -2.3827 132.3 678.7
                 (camera of the landscape: eye x y z, heading, focal length, distance to the pivot)
redbaron.exe --render-screen cockpit image.png --high-res                        (view from the cockpit)
redbaron.exe --render-screen cockpit image.png --high-res --look -85 -50 2       (85 degrees right, 50 down, 2 times: compass)
redbaron.exe --render-screen cockpit image.png --high-res --key E 4 --key D 1    (engine on for 4 seconds, then stick right)
redbaron.exe --render-screen cockpit image.png --high-res --key E 4 --gun 0.01   (muzzle flash)
redbaron.exe --render-engine inside engine.wav                                   (engine sound, 10 seconds; inside or outside)
redbaron.exe --render-engine inside engine.wav --buttons                         (plus gun and blip)
redbaron.exe --dump-model ALBA_D3                                                (model as text: parts, points, faces)
redbaron.exe --help
```
The program never writes to the game folder.

## Further documents
- [FORMATS.md](FORMATS.md): file formats
- [OPEN.md](OPEN.md): assumptions and open questions
- [../model-sources](../model-sources): our own models, with scripts and measurements
