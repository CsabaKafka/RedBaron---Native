# Red Baron (1990) – Native Windows Engine

**Deutsch:** [README.de.md](README.de.md) (Bedienung, Tasten, Abweichungen vom Original)

A faithful reimplementation of the engine behind the WWI flight simulator **Red Baron** (Dynamix, 1990) for Windows 11, without DOSBox.

This project contains **no game data**. At runtime it reads the original files from a legally owned copy of the game, for example from the *Red Baron Pack* on GOG.com.

<!-- Add a screenshot, e.g.: ![Model viewer](docs/images/viewer.png) -->

## Goals

- Keep graphics, sound and gameplay feel as in the original
- Run natively on Windows 11, with no emulator
- Modern technology: C++20, CMake, SDL3
- Optional enhancements that can always be switched back to the original

## Status

| Stage | Scope | Status |
|---|---|---|
| 1 | Reading game data, images, fonts, main menu, 3D model viewer | ✅ done |
| 2 | Additional menu for graphics configuration and settings | ✅ done |
| 3 | Improving and redesigning the 3D aircraft models | 🔧 in progress |
| 4 | Cockpits for all flyable aircraft (first one: Fokker E.III) | 🔧 in progress |
| 5 | Improving and redesigning the 3D buildings and nature (trees etc.) | 🔧 in progress |
| 6 | Terrain | ⏳ planned |
| 7 | Flying | ⏳ planned |
| 8 | Air combat, AI, damage | ⏳ planned |
| 9 | Career, missions, mission recorder, Mission Builder | ⏳ planned |
| – | Music and sound effects (AdLib) | 🔧 engine sound done, rest planned |

<!-- Adjust the status as needed -->

## Features

- Reads the original containers `VOLUME.RMF` and `VOLUME.001` to `.007`, as well as loose files
- Decodes the Dynamix formats for palettes, full-screen images, sprites, fonts and 3D models
- Main menu with the original background and font
- Image viewer for all of the game's graphics
- Rotatable 3D viewer for all aircraft and the Zeppelin, with levels of detail and paint schemes
- Switchable between original and enhanced rendering:
  - **Resolution:** 320 × 200 or higher
  - **Colors:** original palette or enhanced
  - **Models:** original polygons or reworked models
- Automated tests against checksums of the decoded original data

## Requirements

- Windows 10 or 11, 64-bit
- An installed copy of *Red Baron* (1990), for example from the GOG *Red Baron Pack*
- To build: Visual Studio 2022 or the Build Tools (MSVC, x64), CMake 3.25 or later, and Git

SDL3 is downloaded automatically during configuration.

## Building

```bash
git clone <URL of this repository>
cd <project folder>
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```

## Running

1. Enter the path to your Red Baron folder in the configuration file. <!-- Add file name and example -->
2. Run the generated EXE from `build/Release`.

The original files are only read, never modified.

### Controls

<!-- Copy the table from the project README -->

## Project layout

```
src/formats   Readers for the original formats (no SDL dependency)
src/render    2D output and software rasterizer for 3D
src/app       Menus, viewers, program flow
tests         Automated tests
tools         Helper programs
docs          Format descriptions and open questions
```

The file formats are documented in [`docs/FORMATE.md`](docs/FORMATE.md), open questions in [`docs/OFFEN.md`](docs/OFFEN.md).

<!-- If you translate these docs, rename them to e.g. FORMATS.md and OPEN.md and update the links -->

## Legal

This is a private, non-commercial fan project. It is not affiliated with Mad Otter Games, Dynamix, Sierra, Activision or GOG.

*Red Baron* is a registered trademark of Mad Otter Games, Inc. All rights to the original game, including its graphics, models, text, music and sound effects, belong to their respective owners.

This repository contains no files from the original game. A legally owned copy is required to play.

## Acknowledgements

To Damon Slye, Paul Bowman, Mark Peasley and the whole Dynamix team, for one of the best flight simulators of its time.
