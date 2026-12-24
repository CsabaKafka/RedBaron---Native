# Tent hangar

German aircraft tent with the footprint of the original one (object 6), but with a steep roof, a higher opening, a
timber frame, guy ropes and natural canvas. About 1840 triangles, one texture. Dimensions, sources and assumptions:
[MEASUREMENTS.md](MEASUREMENTS.md). In the game on the German side; the Allied side keeps the tent of the original.

![Front](preview/persp_front.jpg)

## Building

Run in this folder:

```
python paint_textures.py
blender --background --python-exit-code 1 --python build_tent.py
python export_redbaron.py
```

The result is `models/PTPLANE-6-0.rbm` (German); rebuild the game so it ends up next to the EXE.

## Checking

```
blender --background tent.blend --python-exit-code 1 --python check_tent.py
blender --background tent.blend --python render_views.py -- persp_front persp_inside
```

Both load the Fokker E.III as a size reference, so build it first (`aircraft/fokker-e3`). Views: `ortho_front`,
`ortho_side`, `ortho_plan`, `persp_front`, `persp_inside`, `persp_rear`, `persp_row` (four tents 32 m apart as in the
original); they end up in `renders/`.

## Rules

- Dimensions and atlas fields live only in `dimensions.py`.
- Axes as in the other models: door side -Y, up +Z, ground z = 0.
- At most 3000 triangles, one material, one atlas: the game draws on the CPU.
- The canvas has an inner side; sagging cells are split into triangles so the inner side never shows through.
