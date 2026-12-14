# Dollhouse

[![GitHub Release](https://img.shields.io/github/v/release/mzdun/dollhouse?style=for-the-badge&logo=github)](https://github.com/mzdun/dollhouse/releases)
[![Coverage Status](https://img.shields.io/coverallsCoverage/github/mzdun/dollhouse?style=for-the-badge&logo=coveralls)](https://coveralls.io/github/mzdun/dollhouse)
[![GitHub License](https://img.shields.io/github/license/mzdun/dollhouse?style=for-the-badge)](LICENSE)

Your house, your furniture, in one place.

![Dollhouse, drawn as a blueprint](data/assets/social-card.png)

Welcome! Dollhouse turns a plain-text description of your flat into a 3D model you can walk around in. You write down the walls as you measured them, name the rooms, pick the paint and the tiles, and place the furniture, lamps and doors you made in any 3D editor. Dollhouse builds the rest: the floor, the ceiling, the plinths, the openings, and the light switches that actually switch the lights.

> [!NOTE]
> Dollhouse is young and growing. The floor plans already turn into rooms, and the Inspector shows and tests single models, but not every part of the house is built yet. See the [roadmap](docs/roadmap.md) for what is done and what comes next.

## What's inside

- **`dollhouse`**, the viewer: opens a house project and shows it in 3D.
- **`inspector`**, a viewer for a single model (glTF, GLB and other formats), to check how it looks and to play with its switches, doors and lights.
- **`verify`**, a command-line check of the interactive objects of a model.
- **`shapes`**, a Python module for building models from code.

## A house in a few lines

A project is a YAML (or JSON) file, usually called `index.house` or `index.yaml`. Here is a single room, 4 by 3 meters:

```yaml
$schema: https://raw.githubusercontent.com/mzdun/dollhouse/main/schemas/house.schema.json
version: 1
title: My first room

defaults:
  wall-width: 10     # centimeters
  wall-height: 250
  materials:
    floor: oak boards
    walls: mint paint
    ceiling: white paint

walls:
  - { name: north, origin: [0, 0],     direction: 0,   length: 400 }
  - { name: east,  origin: [400, 0],   direction: 90,  length: 300 }
  - { name: south, origin: [400, 300], direction: 180, length: 400 }
  - { name: west,  origin: [0, 300],   direction: -90, length: 300 }

rooms:
  - name: living room
    touches: [north, east, south, west]

materials:
  - { name: oak boards,  type: paint, color: "#b08a5a" }
  - { name: mint paint,  type: paint, color: "#cfe8d8" }
  - { name: white paint, type: paint, color: "#ffffff" }
```

From there you can start walls from other walls, cut doors and windows, lay tiles, and wire a switch to a lamp. Everything is described in the [project format](docs/plans-schema.md); point your editor at the [JSON Schema](schemas/house.schema.json) (the `$schema` line above does that in most editors) to get completion and checks as you type.

## Getting it

Ready-made packages for Windows and Linux are attached to every [release](https://github.com/mzdun/dollhouse/releases).

### Building from source

You will need:

- Python 3,
- [Conan 2](https://conan.io), kept up to date (`pip install -U conan`),
- CMake 4.2 or newer,
- a C++23 compiler: MSVC, GCC or Clang,
- Ninja on Linux, Visual Studio on Windows.

The [proj-flow](https://pypi.org/project/proj-flow/) task runner installs itself on the first run, and Conan then brings in the C++ libraries.

```sh
git clone --recurse-submodules https://github.com/mzdun/dollhouse.git
cd dollhouse
./flow config --rel   # fetch the dependencies and configure
./flow build --rel    # build
```

On Windows, write `flow` instead of `./flow`. On Ubuntu, a few system packages are needed by SDL before the first `config`; the list is in [AGENTS.md](AGENTS.md#building-on-ubuntu).

The programs land in `build/release/bin`. For a debug build, use `--dbg` and look in `build/debug/bin`. To run the tests, use `./flow test --dbg`.

## Using it

Open a project by its root file, or by the directory that holds it:

```sh
dollhouse path/to/my-flat/index.yaml
dollhouse path/to/my-flat
```

Look at a single model, for example one from [examples/models](examples/models):

```sh
inspector examples/models/light_switch_double.glb
```

Every program lists its options with `--help`. On Windows, `dollhouse --register` makes `.house` files open in Dollhouse with a double click.

## Learn more

- [Project format](docs/plans-schema.md): walls, rooms, materials, models and cameras
- [Model interactions](docs/model-interactions.md): switches, doors and lights inside your models
- [Project structure](docs/project-structure.md): how the libraries fit together
- [Roadmap](docs/roadmap.md) and what was [previously on](docs/previously-on.md)

## Contributing

Ideas, bug reports and pull requests are all welcome. Have a look at [CONTRIBUTING.md](CONTRIBUTING.md), the [code of conduct](CODE_OF_CONDUCT.md) and the [commit rules](COMMITS.md) before you start.

## License

Dollhouse is released under the [MIT License](LICENSE).
