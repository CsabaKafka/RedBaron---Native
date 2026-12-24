# Red Baron (1990) – Native Windows Engine

A faithful reimplementation of the engine behind the WWI flight simulator **Red Baron** (Dynamix, 1990) for Windows 11, without DOSBox.

This project contains **no game data**. At runtime it reads the original files from a legally owned copy of the game, for example from the *Red Baron Pack* on GOG.com.

![Our Fokker E.III model](model-sources/aircraft/fokker-e3/preview/persp_front.jpg)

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
| – | Music and sound effects (AdLib) | 🔧 engine and gun sound done, rest planned |

## Features

- Reads the original containers `VOLUME.RMF` and `VOLUME.001` to `.007`, as well as loose files
- Decodes the Dynamix formats for palettes, full-screen images, sprites, fonts and 3D models
- Main menu, VIEW AIRPLANES and Famous Aces, compared pixel by pixel with screenshots of the original
- Our own Fokker E.III with cockpit, moving controls, engine and machine gun, a wooden hangar, tent hangars, a watch tower and a flagpole, all built in Blender
- Joystick, throttle and rudder pedals
- Image viewer for all of the game's graphics
- Rotatable 3D viewer for all aircraft and the Zeppelin, with levels of detail and paint schemes
- Switchable between original and enhanced rendering: resolution, colors, sky, airplanes and scenery
- Automated tests against check values of the decoded original data

## Requirements

- Windows 10 or 11, 64-bit
- An installed copy of *Red Baron* (1990), for example from the GOG *Red Baron Pack*
- To build: Visual Studio 2022 or the Build Tools (MSVC, x64), CMake 3.25 or later, and Git

SDL3 is downloaded automatically during configuration.

## Building

```bash
git clone https://github.com/CsabaKafka/RedBaron---Native.git
cd RedBaron---Native
cmake --preset default
cmake --build --preset release
ctest --preset release
```

## Running

1. Open `build/bin/Release/redbaron.ini` and enter the path to your Red Baron folder, for example `data_path = C:\GOG Games\Red Baron`.
2. Run `build/bin/Release/redbaron.exe`.

The original files are only read, never modified.

All keys, options and deliberate changes from the original are described in the [manual](docs/MANUAL.md).

## Project layout

```
src/formats     Readers for the original formats (no SDL dependency)
src/render      2D output and software rasterizer for 3D
src/audio       Sound synthesis as on the AdLib card
src/app         Menus, viewers, program flow
tests           Automated tests
tools           Helper programs
models          Our own models as the game loads them (.rbm)
model-sources   Blender scripts and measurements for these models
                  aircraft/    Fokker E.III
                  buildings/   wooden hangar, tent hangar, watch tower, flagpole
                  nature/      planned: trees, ground
docs            Manual, format descriptions, open questions
```

The file formats are documented in [docs/FORMATS.md](docs/FORMATS.md), assumptions and open questions in [docs/OPEN.md](docs/OPEN.md), our own models in [model-sources](model-sources).

## Legal

This is a private, non-commercial fan project. It is not affiliated with Mad Otter Games, Dynamix, Sierra, Activision or GOG.

*Red Baron* is a registered trademark of Mad Otter Games, Inc. All rights to the original game, including its graphics, models, text, music and sound effects, belong to their respective owners.

This repository contains no files from the original game. A legally owned copy is required to play.

## Acknowledgements

To Damon Slye, Paul Bowman, Mark Peasley and the whole Dynamix team, for one of the best flight simulators of its time.
