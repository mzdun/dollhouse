# Roadmap

Each stage ends with something that runs. Stage 3 (Plans) does not depend on the Inspector and can be worked on in parallel with stages 1 and 2.

## Done so far

Each finished stage is moved to the [_Previously on..._](./previously-on.md) document. Only open items stay here.

## Stage 0: interactions in models

See also [Stage 0](./previously-on.md#stage-0-interactions-in-models) in _Previously on..._

- [ ] **Soon:** visibility, the reserved `visible` group channel (as in `KHR_node_visibility`) and the predefined `visible` slot of geometry-based objects, to show and hide groups by state
- [ ] Document new synthesized input slots for spot lights: the inner and the outer cone angles, to "move the aperture"

## Stage 1: Inspector as a viewer

See [Stage 1](./previously-on.md#stage-1-inspector-as-a-viewer) in _Previously on..._

## Stage 2: Inspector as a tester

See [Stage 2](./previously-on.md#stage-2-inspector-as-a-tester) in _Previously on..._

## Stage 3: Plans geometry

Independent of stages 1 and 2; a library, tested without UI.

- [ ] Read the project: `include`, combining files, named entries and single values
- [ ] Project verifier, errors: JSON Schema plus project-wide checks (names, references, wall cycles), from the project files alone
- [ ] Place the walls on the plan (measurements, walls starting from other walls, inferred direction and side)
- [ ] Build the floor plan: split it into rooms, including invisible walls
- [ ] Build the walls: merged walls on one line, lower and elevated walls
- [ ] Cut the openings, with doorways and thresholds
- [ ] Synthesize nodes for openings with models
- [ ] Assign faces to rooms and walls
- [ ] Paint materials, with room defaults and face overrides
- [ ] Merge coplanar faces, as described in [Materials](./plans-schema.md#materials)
- [ ] Read the sky box and the sun
- [ ] Support `transform` on YAML nodes
- [ ] Build the house model in memory and hand it over to the viewer, keeping rooms and the openings between them for portal culling

## Stage 4: Dollhouse MVP

- [ ] Reuse the Inspector framework (app and UI), with a minimal set of floating windows and widgets over the house instead of docked panels
- [ ] (Re)load project
- [ ] Project observer, reusing the Inspector file watcher (reload when any file of the project changes), watching:
  - the root file
  - includes
  - textures and bump maps
  - sky box pictures
  - models and the files they depend on (reused from Inspector)
- [ ] Show the house built by Plans
- [ ] Frustum culling of rooms and nodes
- [ ] Place nodes with external models, in their starting states
- [ ] Set up each external model once, for every node placing it, as [specified](plans-schema.md#model-setup): a `models` entry with a `file` and a `transform`, placed through a synthesized node, invisible when locating active objects
  - [x] Propose the shape of a `models` entry in the [plans schema](plans-schema.md#external-models) and in [house.schema.json](../schemas/house.schema.json)
  - [ ] Read the setup with the project
  - [ ] Build the setup matrix once per model and draw each placed copy with the matrix of its node times the setup matrix, in place of a synthesized node
- [ ] Spectator camera
  - [ ] Jump between the project cameras
- [ ] Pick the active object under the crosshair
- [ ] Move the runtime into the libraries and run the full tick: wires, changed outputs, queued actions, lights per tick and the startup burst
- [ ] Wire nodes together
- [ ] Project verifier, hard warnings: read the external models and check model files, active objects, slots and slot types
- [ ] Show errors and warnings in the log view
- [ ] Extend the window state with per-project session data: slot values, variables, the last selected camera (if any), the current camera type and its setup

## Stage 5: looks

- [ ] Shadows from the sun
- [ ] Shadows from the model lights
  - [ ] Spot
  - [ ] Point
- [ ] Use the sun and sky box from the project
  - [ ] `cube` (six pictures)
  - [ ] `cross` (one unfolded cube)
  - [ ] `panorama` (equirectangular)
  - [ ] `hdri` (HDR panorama), with the sun found in the picture
- [ ] Build plinths and moldings
- [ ] First-person camera

## Stage 6: textures

- [ ] Solid face identification (for textures)
- [ ] UV mapping/unwrapping
  - [ ] Automatic for floor and wall tiling
  - [ ] Automatic for foil on furniture boards
  - [ ] By hand
- [ ] Export texture materials without bumps and normals
- [ ] Export texture materials with bumps and normals
- [ ] Emissive textures on paints, multiplied by the emissive color and strength
- [ ] Textures in the shaders (Inspector and Dollhouse)
- [ ] Tiling materials in Plans, with the pattern continued across neighboring faces

## Stage 7: polish

- [ ] Wires overlay (à la Scrap Mechanic), with markers for problems in the models
- [ ] Camera overlay (toggleable frustums, à la Blender)
- [ ] Xbox and PlayStation 5 controllers (detect the type, map Xbox A to PlayStation Cross)
- [ ] Strict mode, like `-E w-error=on`, turning hard warnings into errors
- [ ] Shadows from area lights

## Stage 8: performance

Driven by measurements, not done up front.

- [ ] Profiling: frame time, draw calls, triangles, on a large sample house
- [ ] Portal culling: from the camera's room, draw only the rooms seen through the openings
- [ ] Instancing of repeated models
- [ ] Fewer draw calls for the static geometry of the house

## Any time

See also [Done so far](./previously-on.md#done-so-far) in _Previously on..._

- [ ] Prepare free-threaded Python module; until then, `shapes` declares itself GIL-free only with `-E freethreaded-shapes=on` (`DOLLHOUSE_FREE_THREADED`), so a free-threaded interpreter turns the GIL on when importing it
  - [ ] Set up a version of environment with 3.14t (`uv python install`)
  - [ ] Avoid per-thread `library`, output directory on one thread _needs_ to be used in `build_models()` on another
  - [ ] Put a `mutable std::mutex m;` on each modifier.
    - [ ] Release it before calling a model function: the model calls back into the module (`register_paint`, nested `library` calls)
  - [ ] For main, prepare better library separation.
  - [ ] Scope stack of the sinks (`python_scopes()`, with its lease ids) per thread: unlike the library, a scope belongs to an `output` call, which runs on one thread
  - [ ] `detach_wrappers` under the locks of pybind11 (`with_instance_map`) or `py::scoped_critical_section`
  - [x] Critical sections on the mutable declarations of active objects (`state`, `transitions`) and on the active objects of a `group`
  - [ ] Check the global state of `pyxel-models` and `pyxel-io` (paint registry, exporter list, Assimp)
  - [ ] Tests with several threads building models and outputting objects, run on 3.14t in CI
  - [ ] Turn `DOLLHOUSE_FREE_THREADED` on by default, or drop the option
- [ ] Bundle `shapes` binaries for Python 3.12, 3.13, 3.14 and possibly 3.15 into one archive, once `shapes` has users other than its author
- [ ] Exact normals from the solid generators, in place of the ones the exporter averages by area and corner angle within the smoothing angle of the group
  - [ ] `prism`, `revolve`, `sphere` and `rounded_cube` know the true normal of each corner: the sides of a prism radial, a sphere from its center, the rounding of a box from the center of its arc
  - [ ] Keep the normals through the solid operations (CSG), interpolated on the faces they split
  - [ ] Mark the edges a generator knows to be sharp, such as the rim of a prism, instead of deciding by the angle
- [ ] Evaluate corefinement libraries (Manifold, CGAL, mcut) to replace the quadratic BSP in solid operations
  - [ ] Speed on dense solids
  - [ ] License compatible with MIT
  - [ ] Bit-identical results across builds
  - [ ] Available in Conan
- [ ] Python tests: add docstrings and factor the repeated model building into a `conftest.py` helper, then re-enable the `missing-*-docstring` and `duplicate-code` checks in `.github/linters/.python-lint`
- [ ] Model names: reject `\0`, `:` and the reserved names of Windows (`CON`, `NUL`, ...), which still pass the check of the output directory
- [ ] `python -m shapes` started in the scripts directory without `-d` still has it as `sys.path[0]` (set by Python itself); document `python -P -m shapes`, or `PYTHONSAFEPATH=1`
- [ ] Packages and the variant file of `shapes`
  - [ ] Install the `.pyi` stubs with the module (CPack)
  - [ ] Leave the MSVC import library (`shapes.lib`) out of the packages
  - [ ] `dirty` in `__init__.variant.json` ignores the untracked files (`git status --porcelain --untracked-files=no`)
  - [ ] Expose the variant to the module users (`shapes.__variant__`)
- [ ] Add `pyyaml` to the Python environment of the tests, so `test_listing_is_yaml` is not skipped
- [ ] Range-checked unit conversions: `value_cast`, `round` and the converting constructor of `pyxel::math::value` have undefined behavior for NaN, infinity and out-of-range values when converting to integral storage (see the comment on [`detail::convert`](../libs/pyxel-models/include/pyxel/math/value.hpp#L65)); decide between throwing, clamping or a checked variant
- [ ] Wires within one model: a bedside lamp with a switch on it wires the `enabled` output of its switch to the bulb inside it in the model itself, not in the floor plan
  - [x] Propose the changes to the [spec](model-interactions.md#wires-within-a-model): `wires` of a geometry-based object in `PYXEL_interactions`, from its own output slots to `"<object>.<slot>"` of the same model, still in version 1.0
  - [x] Read and write `wires` in `pyxel-models`, `pyxel-io` and `shapes` (`add_active_object(wires=[...])`), checked on export; on import, a broken wire is dropped alone
  - [ ] Wires and the startup burst move from Stage 4 to the Inspector, which needs them to run a single model
- [ ] Several switches for one light, still in version 1.0 of the interactions: find a way to model two-way (staircase) and intermediate (cross) switches, where flipping any of them toggles the light
- [ ] Bring an already opened model or project to the front: on start, the Inspector and Dollhouse look for a running instance showing the same file, bring its window to the front and exit, so that two runs do not conflict over the [storage kept between runs](./model-interactions.md#keeping-the-storage-between-runs). Files are compared by their canonical paths; a Dollhouse project opened from a directory is compared by its [root file](./plans-schema.md#general-notes)
- [ ] MacOS implementation
  - [ ] Shader pipeline: MSL for Metal, once macOS is built (SDL_shadercross from the SPIR-V)
  - [ ] Native file watcher backends base on FSEvents
- [ ] Advanced glTF import
  - [ ] `KHR_materials_transmission`
  - [ ] `KHR_materials_volume`
  - [ ] `KHR_materials_specular`: the strength and the color of the reflection of the dielectrics, in place of the 4% of glTF 2
  - [ ] The `texCoord` of `KHR_texture_transform`, which picks another set of texture coordinates
