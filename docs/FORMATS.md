# File formats

All numbers are little endian. u8/u16/u32 are unsigned, s16 is signed. Facts we checked against the data
ourselves are marked **[verified]**. Open questions are in [OPEN.md](OPEN.md).

## Containers: VOLUME.RMF and VOLUME.001 to .007
`VOLUME.RMF`: skip 4 bytes, u16 number of volumes, then per volume: char[13] name (null-terminated), u16 number
of entries, per entry u32 hash and u32 offset. VOLUME.008 is listed, has 0 entries and does not exist. That is
normal.

At the offset in the volume file: char[13] file name, u32 size, then the data. Result: 319 entries, 316
different names. The hash is not needed.

- **[verified]** SIMSNDS.SNG (3 times) and PROMOTE.SNG (2 times) are duplicates with identical content.
- **[verified]** 17 loose files also exist in the volume, all with different content (among them HEADS.BMP,
  FOKD7.TBL, FOKD7.CLG, PTPLANE.TBL).

## Chunks (PAL, SCR, BMP, FNT)
char[3] tag + ':', u32 size. If bit 31 of the size is set, it is a container: skip only the header and continue
reading right after it.

Packed data: u8 method, u32 unpacked size, data.

| Method | Meaning |
|---|---|
| 0 | uncompressed |
| 1 | RLE: byte c; `c & 0x80` → next byte (c & 0x7F) times, otherwise copy c bytes |
| 2 | LZW |

**[verified]** All SCR, BMP and FNT files use only method 2.

### LZW
Bits LSB first, code width 9 to 12, code 256 = reset, first new code = 257.

```
reset: table = 0..255 single bytes, 256 reserved; width=9; cur=empty; full=false; block=0
loop until the target size is reached:
  c = read(width); block += width; if block >= width*8: block -= width*8
  if c == 256: if block > 0: skip (width*8 - block) bits; reset; continue
  e = (c >= table size) ? cur + cur[0] : table[c]
  output += e
  new = cur + e[0]
  if length(new) >= 2 and not full:
    if table size == 4096: full = true
    else: append new; if table size == 2^width and width < 12: width++, block=0
  cur = e
```
Skipping the bits after code 256 is important, otherwise the rest turns into garbage.

## PAL
Chunk VGA: 256 x RGB, 0..63 each. Conversion: value*255/63. Not packed.

## SCR (full screen) and BMP (Dynamix format, not a Windows BMP)
SCR: always 320x200, chunks BIN and VGA. BMP: chunk INF = u16 count n, u16 width[n], u16 height[n], then BIN and
VGA or AMG. All single images lie one after the other in a shared pixel stream.

- BIN: 4 bits per pixel = lower half of the color index, upper nibble first.
- VGA: 4 bits per pixel = upper half, same order.
- AMG instead of VGA (only SE-PICT1, SE-PICT2, SE-PICT5, SIMEND.BMP): 1 bit per pixel, MSB first, color
  index = (bit << 4) | BIN nibble.

The loose file INSTALL.SCR is a batch file and not an image **[verified]**.

### Palettes
Same base name if it exists. Otherwise CREDIT.SCR → CREDITS.PAL, HEADS.BMP → PS.PAL, cockpit, instruments,
explosions and 3D models → BARON.PAL. Further assignments are assumptions, see OPEN.md.

### Menu elements [verified with screenshots]
The main menu and FLY SINGLE MISSION show images from PARTS.BMP unchanged, color index 0 transparent, some of
them mirrored horizontally: 5 crest disc, 6 side of the title plate, 7 lower tip, 8 and 9 ends of the bars,
10 divider (224x2). Image 0 of ESNTL.BMP (same as PARTS.BMP image 0) is the mouse pointer, its tip is at the top
left. The positions are in `app/menu.cpp`.

## FNT
Chunk FNT: u8 0xFF, u8 maximum width, u8 height, u8 baseline, u8 first character, u8 count, u16 data size, then
packed data. Unpacked: u16 offset[count], u8 width[count], bitmaps. Offsets count from the start of the bitmaps.
1 bit per pixel, MSB first, (width+7)/8 bytes per row.

## TBL (3D models)
Valid for single models: first u16 == 8 and the following 6 bytes all 0, except SMOKE.TBL. That is 29 models from
the volumes and 5 loose files (FOKD8, HALBD2, NIEU11, NIEU28, SIEMENS), 34 in total. FOKD7 exists twice.
Collections of several objects (PTPLANE, TERR1-5, MISC) see below; BALLOON, EXPLO, FLAK and SMOKE have not been
examined yet. Offsets count from the start of the file.

| Offset | Content |
|---|---|
| 0x08 | u8 scale: points times 2^n give world units **[verified]** (airplanes 0; see collections) |
| 0x09 | u8 kind (not understood) |
| 0x0C | u16 radius |
| 0x14 | u16 number of detail levels |
| 0x16 | u16 offset of the detail table |

- **Detail table**, 6 bytes each: u16 threshold (3..255), u8 tag byte, u8 number of parts, u16 offset. Last entry =
  finest level. **[verified]** All airplanes have 4 levels, only ZEPPELIN has 3. The tag byte is always 0x40 for
  airplanes; 0x00 for flat ground areas (airfield in PTPLANE); 0x80 occurs in TERR1-5 (meaning open, rejected).
- **Part**, 10 bytes: s16 damage group (-1 = none), u8 unknown, u8 number of points, u16 offset of the points,
  u8 number of face groups, u8 unknown, u16 offset of the face groups.
  - **[verified]** The face groups of a part are **alternatives**: only one of them applies at a time. The "damage
    group" is the number of the switch that selects it:

    | Switch | Meaning | Evidence |
    |---|---|---|
    | -1 | no switch, group 0 applies | BE2, BRISTOL, DH4, MORANE, RE8 have a second group with bent geometry |
    | 0 | propeller phase | always 2 groups, 4 for the ZEPPELIN |
    | 1 | airframe: 0 = intact, 1 = broken | upper wing flat or folded up steeply, struts vertical or slanted |
    | 2 | emblems of individual aces | 1 to 4 groups; rendered for every ace airplane and compared with ps_028 to ps_074, for example FOKE3 0 = Udet's stripe, FOKD7 0 = Udet's "LO", 1 = Degelow's stag, 2 = Berthold's sword. VIEW AIRPLANES shows no group (ps_075 to ps_096) |

    If all groups are drawn at once, the intact and the broken wing both appear. The face counts in the check
    values include all groups.
- **Points**: 3 x s16 each (x = across, y = along, nose at +y, z = up). Also contains normals.
- **Face group**, 7 bytes, one right after the other:
  - Type 0: u8 0, u8 number of faces, u8 unknown, u16 offset of the faces, 2 bytes unknown
  - Type 1 (filled circle): u8 1, u16 radius, u8 point index, u8 color, 2 bytes unknown
- **Face**, 8 bytes: u8 flags (0x80/81/A0/A1, occasionally 00), u8 color1, u8 color2, 2 bytes (presumably EGA
  colors), u8 normal index, u16 offset of the index list.
  - Index list: u8 point indices up to 0xFF. 2 points = line, 3 and more = polygon.
  - Flag bit 0: normal index valid, points into the point list of the part, length 2048. The normal equals MINUS
    the cross product (p1-p0)x(p2-p0) and points outward. It is used to hide back sides. Without bit 0 the face is
    visible from both sides.
  - **[verified]** For some faces the first three points lie on a straight line. So always use the stored normal
    and never compute it.
  - **[verified]** Some polygons are concave or not completely flat.

### Collections (PTPLANE, TERR1-5, MISC) **[verified]**
- **Directory** at the start of the file: u16 offset, u16 segment per object (a DOS pointer). It reaches up to the
  first object (smallest segment times 16). Base of an object = segment times 16; all offsets in it (header, detail
  table, parts, faces) count from this base. The header lies at base + offset and is structured as for single models
  (single model = base 0, offset 8). Empty objects have 0 detail levels.
- Scale (header byte 0) in PTPLANE: hills 7, airfield 2, tower 1, hangars, flag, trees and shadows 0.
- **PTPLANE.TBL** (landscape of VIEW AIRPLANES), 32 entries: 0, 4, 11 empty; 1 to 3 hills (colors 112 to 116); 5, 6
  and 7 hangars, 8 flag on a base (switch 0: group 0 German, group 1 British; for the hangars the roof color);
  9 airfield (ground areas 44, 127, 125); 10 tower on stilts; 12 group of trees (trunks, and circles as crowns);
  13 to 31 black airplane shadows (not used in the WLD).
- TERR1-5 and MISC: in TERR4 and MISC some objects do not match this structure (see OPEN.md).

## WLD (placement of a landscape) **[verified]**
20 bytes per object: u32 object number (index in the directory of the TBL with the same name), u32 rotation about
the vertical axis (2^32 = full circle, counterclockwise; direction checked on the groups of trees), s32 x, y, z.
World: x, y horizontal, z up, ground at z = 0; model points times 2^scale, rotated, plus position. PTPLANE.WLD has
18 objects: airfield (−5632, 1024), four hangars (object 6) at x = 1224 and y = 4096, 2048, 0, −2048, hangar 5 at
(−3300, −5150), flag (−124, −4991), tower (−1423, 6838), six groups of trees 5000 to 21000 units away and four
hills 280000 to 470000 units away. The sizes of TERR1-5.WLD are multiples of 20.

## CLG (livery, belongs to the TBL with the same name)
6 x u16 count, then 6 lists with u16 offsets. Offset + 8 = position of a face record in the TBL. In the TBL the 6
zones have the placeholder colors C2, FF, CE, D3, F3, E0.

**[verified]** 22 of the 34 models have a CLG. The loose FOKD7.CLG belongs to the loose FOKD7.TBL: always load TBL
and CLG from the same source. Without a CLG are AVIATIK, BE2, BRISTOL, DH4, FE2, GOTHA, HANDLEY, JUNKER, RE8,
ROLAND, RUMPLER and ZEPPELIN.

## FIGHTER.DAT and FTEXT.DAT (VIEW AIRPLANES)
The loose file and the volume differ: loose 22 airplanes (497 bytes), volume 17 (367 bytes). Names in the loose file
with spaces ("Airco D. H. 2"), in the volume without ("Airco D.H.2").

**FIGHTER.DAT** **[verified]**: n entries of 9 bytes, then n null-terminated names.
- u16 position of the name, counted from the end of the table (n·9)
- u8 design, presumably 0 biplane, 1 triplane, 2 monoplane, 3 pusher
- u8 month and u8 year − 1900 of introduction (bytes 3 and 4) **[verified]** as the sort key of the list in VIEW
  AIRPLANES (ps_075 to ps_096); ASSUMPTION: month from 0 = January
- 4 bytes not understood
- n is not in the file. The list of names has a different order than the table.

**FTEXT.DAT** **[verified]**: n u16 positions, counted from the end of the table (n·2), then the texts in ASCII.
0 separates lines; a text reaches up to the start of the next one. Same order as the table in FIGHTER.DAT. The
original ignores the line ends and wraps the text anew (ps_004).

## ACE.DAT and APLANE.DAT (Famous Aces)
Loose 25 aces (ACE.DAT 13135 bytes), volume 19. The loose files take precedence.

**ACE.DAT** **[verified]**: n records of 93 bytes, each starting with 0xFE; then 0xFD and the text section. n is not
in the file, it is the number of 0xFE records.
- u8 side (0 German, 1 Allied), u8 nation (ASSUMPTION: 0 Germany, 1 Britain, 2 France, 4 Canada, 5 USA),
  u8 victories, u16 position of the text block (from the byte after 0xFD)
- 87 bytes career, presumably pairs (unit, airplane number) per month, 0xFF = no entry, at the end 7 bytes not
  understood (dates?)
- Text block: exactly 11 null-terminated strings: name, short name (for the title "VON RICHTHOFEN'S PLANES"), 7 lines
  of biography (including empty ones), 2 lines for the dogfight
- Portrait: image n in HEADS.BMP (loose file with 27 images, confirmed for Richthofen 0, Udet 1, Hawker 15,
  Dallas 24; HEADS.BMP in the volume has only 21)

**APLANE.DAT** **[verified]**: n u16 positions (from the end of the table), same order as ACE.DAT. Per ace airplanes
made of u8 airplane number, null-terminated lines and 0xFD; another 0xFD ends the ace.

**Airplane number**: 0..11 the Allied fighters, 18..27 the German ones, each in the order of the table in FIGHTER.DAT
(German: number − 6). Confirmed by all texts in APLANE.DAT (for example Mannock 2 = Nieuport 17, 6 = S.E.5a;
Richthofen 20 = Albatros D.III). ASSUMPTION: 12..17 are the Allied two-seaters and multi-seaters.

**Order of the list** (ps_017 to ps_022): first German, then Allied, per side a selection sort by victories in
descending order, for ties the last equal value wins. This explains both ties in the screenshots.

**Livery of the ace airplanes**: not in these files. The source is still unknown; for now measured in the
screenshots ps_028 to ps_074 (`src/app/aceliveries.h`). The same goes for the horizon row per ace.

## SNG and SXCODE2.OVL (sounds for AdLib)
Both are containers `SSM:` with packed parts (method, size, data as in the chunks).

**SIMSNDS.SNG** **[verified]**: 30 parts `SNG:`, one sound each, plus `INF:` (60 bytes, meaning open). A sound
unpacked: `84 00`, then per device a number (0 = AdLib, 0x0C = MT-32, 0x12 = PS/1, 0x13 = PC speaker) and tracks of
6 bytes (u8 0, u8 tag, u16 start, u16 length), ended by `FF`; at the end of the list another `FF`. The start counts
from byte 2. Track: u8 channel, u8 voices, then events as in MIDI with the waiting time in front (`F8` = long pause),
running status, end `FC`. Sound 2 = engine from the cockpit (instrument 4, note 24, velocity 64), sound 3 = engine
from outside (instrument 5, note 24, velocity 127), both as sustained notes without a release. Sound 1 = shot of the
player's gun (instrument 3, note 14, velocity 127, released after 6 ticks; ASSUMPTION: 60 ticks per second).

**SXCODE2.OVL** **[verified as far as used]**: sound driver and instruments per device. `ADL:` = driver for AdLib (tag
`06 adldrv` from 0x09); table of frequency numbers from 0x22A (u16, 48 per octave, so quarter semitones), level table
from 0x624 (64 bytes). `003:` = instruments: 19 bytes header from `89`, 48 instruments, `AB CD`, another 48. An
instrument (28 bytes): twice 13 bytes (modulator, carrier): KSL, multiple, feedback, attack, sustain level, hold,
decay, release, attenuation, tremolo, vibrato, KSR, phase modulation (0 = add); then two waveforms.

Volume: level = ((table[channel/2]+1) · (table[velocity/2]+1) >> 6) − 1; attenuation of the carrier =
63 − level · (63 − attenuation) / 63. Pitch: step = 4 · note + (bend − 8192) / 171, octave = step / 48 − 1.

## RBM (our own format, no original data)
Textured models made from our Blender models in `model-sources/`: airplanes in `models/<TBL name>.rbm`, objects of the
landscape in `models/PTPLANE-<object number>-<side>.rbm` (side as in switch 0: 0 German, 1 Allied), or
`models/PTPLANE-<object number>.rbm` for both sides if there is no file for the side (origin and axes like the
original object, 64 units per meter in the game, without the scale of the original object). The files are written by `export_redbaron.py` in the
folder of each model and read by `formats/rbm.*`. Meters, x right, y toward the nose, z up. Everything lies one after
the other without gaps, and the file size has to match the header exactly.

| Content | Structure |
|---|---|
| Header | char[4] "RBM1", u32 number of parts, materials, groups, wires, vertices, vertex indices, u32 width and height of the texture (power of two up to 8192), u32 number of poses, u32 sum of their vertices, u32 sum of their wires |
| Part | char[24] name, f32[3] pivot (propeller, wheels, control surfaces), f32[3] rotation axis (length 1, right-handed screw; 0 = fixed), f32 travel in radians (needles: from the first to the last scale value; 0 = turns all the way round). The part `Pilot_eye` has no faces, its pivot is the eye point of the cockpit view. Parts named `MG` or `MG_…` (one per gun) show the muzzle flash at their foremost edge |
| Material | u8 R, G, B (sRGB), u8 tag byte: bit 0 = color from the texture |
| Group | u32 part, u32 material, u32 first vertex index, u32 count (both divisible by 3) |
| Wire | u32 part, u32 material, f32[3] start, f32[3] end, u32 occlusion (0 to 255, as for the vertices) |
| Vertices | first all positions f32[3], then all normals s16[3] (/32767), then all UV u16[2] (/65535, v upward), then all occlusions u8 (share of open sky, 255 = in the open; so far only computed for the interior) |
| Vertex indices | u32, every three form a triangle, counterclockwise seen from outside |
| Poses | End positions of the controls. First all headers: char[24] name (`Warp+`, `Warp-`, `Elevator+`, `Elevator-`, `Rudder+`, `Rudder-`; + = roll right, pulled, right rudder), u32 number of vertices, u32 number of wires. Then all vertices: u32 vertex, f32[3] shift relative to the rest position. Then all wires: u32 wire, f32[3] shift of the start, f32[3] shift of the end |
| Texture | 256 × u8 R, G, B, then width × height u8 color numbers, top row first |

The rotor, needles and compass card are found by their rotation axis and travel. Two names matter for that:
`Compass_card` follows the heading, `Needle_Altimeter` the altitude; all other needles show the fuel pressure.
