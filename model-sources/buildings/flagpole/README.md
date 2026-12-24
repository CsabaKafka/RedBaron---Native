# Flagpole

Flagpole with the dimensions of the original one (object 8): a wooden pole on a mound of stacked turf, with a waving
flag. German version with the black, white and red flag of the Empire on a grassy mound, British version with the
Union Jack on a mound of sandy earth. About 620 triangles per side, one texture. Dimensions, sources and assumptions:
[MEASUREMENTS.md](MEASUREMENTS.md). In the game on both sides.

![Both sides](preview/persp_both.jpg) ![The mounds](preview/persp_mound.jpg)

## Building

Run in this folder:

```
python paint_textures.py
blender --background --python-exit-code 1 --python build_flag.py
python export_redbaron.py
```

`flag.blend` holds both versions: `Side_0` (German) at the origin, `Side_1` (British) 8 m to the right. The result is
`models/PTPLANE-8-0.rbm` and `models/PTPLANE-8-1.rbm`; rebuild the game so they end up next to the EXE.

## Checking

```
blender --background flag.blend --python-exit-code 1 --python check_flag.py
blender --background flag.blend --python render_views.py -- persp_both persp_mound
```

`persp_both` loads the Fokker E.III as a size reference, so build it first (`aircraft/fokker-e3`). Views:
`ortho_front`, `persp_both`, `persp_flag_0`, `persp_flag_1`, `persp_mound`; they end up in `renders/`.

## Rules

- Dimensions and atlas fields live only in `dimensions.py`.
- Axes: up +Z, ground z = 0, origin on the axis of the pole, the flag flies toward +X. The original stands unrotated,
  so the game takes these axes as they are.
- At most 3000 triangles, one material, one atlas: the game draws on the CPU.
