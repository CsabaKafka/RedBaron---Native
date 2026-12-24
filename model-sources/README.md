# Model sources

Everything we build ourselves for Red Baron Native, on top of the original game data. The scripts here create
the models; the finished `.rbm` files the game loads are in [../models](../models).

| Model | Folder | Status | Replaces |
|---|---|---|---|
| Fokker E.III | [aircraft/fokker-e3](aircraft/fokker-e3) | in the game, with cockpit and moving parts | `FOKE3` |
| Wooden hangar | [buildings/wooden-hangar](buildings/wooden-hangar) | in the game, German and Allied version | object 5 in `PTPLANE.TBL` |
| Tent hangar | [buildings/tent-hangar](buildings/tent-hangar) | in the game, German version | object 6 in `PTPLANE.TBL` |
| Watch tower | [buildings/watch-tower](buildings/watch-tower) | in the game, both sides | object 10 in `PTPLANE.TBL` |
| Flagpole | [buildings/flagpole](buildings/flagpole) | in the game, German and British version | object 8 in `PTPLANE.TBL` |
| Trees, ground | [nature](nature) | planned | |

![Fokker E.III](aircraft/fokker-e3/preview/persp_front.jpg)
![Wooden hangar](buildings/wooden-hangar/preview/persp_front.jpg)

## Layout

- `common/`: painting helpers and paths shared by all models.
- One folder per model with the scripts, `MEASUREMENTS.md` (dimensions, sources, assumptions) and `preview/`.
- Textures, renderings and `.blend` files are not in the repository. The scripts create them next to
  themselves; Git ignores them.

## Tools

- Blender 5.3 (other versions are untested). If it is not in `C:\Program Files\Blender Foundation\Blender 5.3`,
  set the environment variable `BLENDER` to the path of `blender.exe`. In the commands below `blender` stands
  for that program.
- Python 3 with `numpy` and `Pillow`.

The file format of the `.rbm` files is described in [../docs/FORMATS.md](../docs/FORMATS.md).

## Adding a model

1. Create a folder below `aircraft/`, `buildings/` or `nature/`, name in lower case with hyphens.
2. Write down dimensions and sources in `MEASUREMENTS.md`. Mark everything without evidence as an assumption.
3. Let the export script write to `MODELS` from `common/paths.py`, then rebuild the game so the file ends up
   next to the EXE.
4. Never commit original game data, images made from it, or pictures with unclear rights.
