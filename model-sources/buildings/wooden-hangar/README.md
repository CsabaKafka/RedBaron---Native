# Wooden hangar

Hangar with the outline of the original one, but with real walls, trusses and three sliding doors. 1654 triangles,
one texture, German and Allied version. Dimensions, sources and assumptions: [MEASUREMENTS.md](MEASUREMENTS.md).

![Inside](preview/persp_inside.jpg)

## Building

Run in this folder:

```
python paint_textures.py
blender --background --python-exit-code 1 --python build_hangar.py
python export_redbaron.py
```

The result is `models/PTPLANE-5-0.rbm` (German) and `models/PTPLANE-5-1.rbm` (Allied).

## Checking

```
blender --background hangar.blend --python-exit-code 1 --python check_hangar.py
blender --background hangar.blend --python render_views.py -- persp_front persp_inside
```

Both load the Fokker E.III as a size reference, so build it first (`aircraft/fokker-e3`).

## Rules

- Dimensions and atlas fields live only in `dimensions.py`.
- Axes as in the Fokker model: door side -Y, up +Z, floor z = 0.
- At most 3000 triangles, one material, one atlas: the game draws on the CPU.
- Property `Doors_open` of the empty object `Hangar`: 0 = closed, 1 = open.
