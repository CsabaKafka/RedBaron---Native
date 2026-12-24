# Red Baron Native

Private, faithful reimplementation of Red Baron (Dynamix, 1990) as a native Windows 11 program without DOSBox. Reads
the original files from the GOG installation at runtime.

## Rules
- Everything in this repository is in English (American spelling): code, comments, messages, documents, commit
  messages. We talk to each other in German.
- Documents describe the project as our own. Reasons for a change are "our choice", "our addition" or "deliberate
  change from the original"; facts observed in the original are "confirmed by playing the original".
- Game data: `F:\Red Baron - Neu`. **READ ONLY**, never change or create anything there.
- No original data and no images exported from it in the repository.
- Do not take over code from ScummVM or other projects. The basis is `docs/FORMATS.md`.
- Invent nothing: mark what is not confirmed as `ASSUMPTION` in the code and in `docs/OPEN.md`.
- Read files with range checks (`formats/bytes.h`). Broken data → `FormatError`, no crash.
- The check values in `tests/test_gamedata.cpp` are fixed: if they differ, correct the code.
- Look at exported images before calling something finished.
- One stage at a time. Stages 6 to 9 only start once we have decided to.
- `.blend` files stay out of the repository; the scripts in `model-sources/` create them.
- `referenz/` (screenshots and drawings), `redbaron.ini`, `graphics.ini` and `grafik.ini` next to the EXE are personal
  files: never change or commit them. The comparison tests skip themselves without `referenz/`.

## Building and testing
CMake is in `C:\Program Files\CMake\bin`.
```
cmake --preset default
cmake --build --preset release
ctest --preset release
```

## Structure
- `src/formats` file formats, without SDL
- `src/render` framebuffer, text, rasterizer, menu elements, refined and textured models, without SDL
- `src/audio` sound synthesis (AdLib), without SDL
- `src/app` screens (without SDL), command line, `main.cpp` with SDL3
- `tests` doctest: `synthetic` without, `gamedata` with game data, `ui` screens and comparison with screenshots
- `tools` helper scripts for inspection
- `models` finished models (`.rbm`), copied next to the EXE by the build
- `model-sources` Blender scripts for them: `aircraft/`, `buildings/`, `nature/`, shared code in `common/`
- `docs` `MANUAL.md` (operation), `FORMATS.md` (file formats), `OPEN.md` (assumptions, open questions)

## Status
Numbering of the stages as in `README.md`.
- **Stage 1** done: format readers, image viewer (F2), 3D viewer (F3), command line, tests, main menu and FLY SINGLE
  MISSION (`render/menustyle.*`, `app/menu.cpp`), VIEW AIRPLANES (`app/airplanes.cpp`, `formats/fighters.*`), Famous
  Aces (`app/aces.cpp`, `formats/aces.*`, liveries in `app/aceliveries.h`), landscape from PTPLANE.TBL/.WLD.
- **Stage 2** done: GRAPHICS OPTIONS (`app/graphics.cpp`, G key everywhere), saved in `graphics.ini`.
- **Stage 3** in progress: refined models after three-view drawings (`kTemplates` in `render/mesh.cpp`, shown are
  `kDetailedModels`: Albatros D. II, D. III, Fokker Eindecker, Halberstadt D. II), box fuselage for the Dr. I prepared
  (`kBoxFuselage`). Textured Fokker Eindecker from Blender (`models/FOKE3.rbm`, `formats/rbm.*`, `render/textured.*`).
- **Stage 4** in progress: cockpit of the Fokker E. III (`app/cockpit.*`), engine, needles, stick, rudder, throttle, blip
  and gun (`app/motion.*`), joystick and pedals (`app/joystick.*`), sound (`formats/sound.*`, `audio/*`). Features are
  built for all airplanes, the Fokker is the first one to use them. Flying shall later feel like the original.
- **Stage 5** in progress: wooden hangar (`models/PTPLANE-5-*.rbm`), German tent hangar (`models/PTPLANE-6-0.rbm`, the
  Allied side keeps the original tent), watch tower for both sides (`models/PTPLANE-10.rbm`), flagpole
  (`models/PTPLANE-8-*.rbm`). Next: trees, ground.
- Stages 6 to 9: terrain, flying, air combat with AI and damage, career with missions and Mission Builder.

Checking images: `redbaron.exe --export-images` / `--render-model` / `--render-screen` into a folder outside the
repository, then `tools/contact_sheet.py`.
