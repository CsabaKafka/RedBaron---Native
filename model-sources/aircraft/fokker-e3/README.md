# Fokker E.III

Monoplane from 1915 with cockpit, modeled after a three-view drawing and period photos. About 47,000 triangles,
three textures. Dimensions, sources and assumptions: [MEASUREMENTS.md](MEASUREMENTS.md).

| | |
|---|---|
| ![Cockpit](preview/cockpit_front.jpg) | ![Engine](preview/detail_engine.jpg) |

## Building

Run in this folder:

```
python paint_covering.py
python paint_parts.py
python paint_cockpit.py
blender --background --python-exit-code 1 --python build_fokker_e3.py
python export_redbaron.py
```

The three painting scripts may run at the same time. The result is `models/FOKE3.rbm`.

## Checking

```
blender --background fokker_e3.blend --python-exit-code 1 --python test_movement.py
blender --background fokker_e3.blend --python render_views.py -- persp_front cockpit_front
```

`test_movement.py` checks wing warping, control surfaces, wheels, rotor and cockpit for collisions and correct
directions. `compare_drawing.py` overlays the orthographic renderings on the drawing; the drawing is not in the
repository (see MEASUREMENTS.md).

## Files

| File | Purpose |
|---|---|
| `build_fokker_e3.py` | geometry, materials, UVs, moving parts |
| `atlas.py` | layout of the three textures |
| `propeller_shape.py` | blade shape, shared by geometry and texture |
| `paint_*.py` | textures |
| `export_redbaron.py` | writes the `.rbm` file |
| `render_views.py`, `compare_drawing.py`, `test_movement.py` | checks |

## Names the game relies on

`MG` (muzzle), `Pilot_eye` (eye point), `Compass_card`, `Needle_Altimeter`, `Needle_Gauge`, and the end poses
`Warp+/-`, `Elevator+/-`, `Rudder+/-`. Do not rename them without changing the game as well.
