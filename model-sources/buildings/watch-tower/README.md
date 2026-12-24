# Watch tower

Timber watch tower with the dimensions of the original one (object 10): splayed legs with X braces, a landing at half
the height, ladders and a boarded cabin with two windows per side. About 1040 triangles, one texture. Dimensions,
sources and assumptions: [MEASUREMENTS.md](MEASUREMENTS.md). In the game on both sides.

![Front](preview/persp_front.jpg) ![From below](preview/persp_below.jpg)

## Building

Run in this folder:

```
python paint_textures.py
blender --background --python-exit-code 1 --python build_tower.py
python export_redbaron.py
```

The result is `models/PTPLANE-10.rbm`, one file for both sides; rebuild the game so it ends up next to the EXE.

## Checking

```
blender --background tower.blend --python-exit-code 1 --python check_tower.py
blender --background tower.blend --python render_views.py -- persp_front persp_below
```

`persp_front` loads the Fokker E.III as a size reference, so build it first (`aircraft/fokker-e3`). Views:
`ortho_front`, `ortho_side`, `persp_front`, `persp_below`, `persp_cabin`, `persp_rear`; they end up in `renders/`.

## Rules

- Dimensions and atlas fields live only in `dimensions.py`.
- Axes: up +Z, ground z = 0, origin on the axis of the tower, the side toward the airfield is -Y. The original stands
  unrotated, so the game takes these axes as they are.
- At most 3000 triangles, one material, one atlas: the game draws on the CPU.
