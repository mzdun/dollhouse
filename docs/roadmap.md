# Roadmap

Each stage ends with something that runs. Stage 3 (Plans) does not depend on the Inspector and can be worked on in parallel with stages 1 and 2.

## Done so far

- [x] Set up Dollhouse structure
- [x] Set up `pybind11` module for `shapes` exposing `pyxel-models`
- [x] Implement `pyxel-models` up to and including groups
- [x] Simple cube
- [x] Add proper diffusion materials (paints and glass/metal)
- [x] Emissive paints: a color and a strength, written as the `emissiveFactor` of glTF 2 and `KHR_materials_emissive_strength`; the other formats keep the color only
- [x] Solid operations
- [x] Export models with diffusion materials
- [x] Add random number generator with seeding
- [x] Export light sources
- [x] Propose YAML schema for plans

## Stage 0: interactions in models

- [x] Write the [spec](model-interactions.md) of the model extension for interactions
  - [x] Active objects and their names
  - [x] States and the starting state
  - [x] Actions and what triggers them
  - [x] Input and output slots, with their types
  - [x] Variables
  - [x] How states drive the meshes: transforms; visibility (the reserved `visible`) and materials are left to a later version
  - [x] Storage in the glTF file: the `PYXEL_interactions` extra of the root node, written after Assimp, next to `PYXEL_lights_area`
  - [x] JSON Schema of the extra: [interactions.schema.json](../schemas/interactions.schema.json)
- [x] Update [plans-schema.md](plans-schema.md) to link the new spec instead of the "draft available soon" note
- [x] Post-process every glTF 2 export, not only the binary one, with what Assimp cannot write
  - [x] `gltf2-lights`: the lights for `gltf2`, as `glb2-lights` adds them for `glb2`
  - [x] Rename both to `glb2-pyxel` and `gltf2-pyxel`, taking the place of `glb2` and `gltf2`
  - [x] Add the `PYXEL_interactions` extra to both pyxel exporters; each adds everything of ours to the glTF document: `KHR_lights_punctual`, `PYXEL_lights_area` and the `PYXEL_interactions` extra
- [x] Read the area lights back: a glTF 2 importer in `pyxel-io`, taking the place of Assimp's, adds the `PYXEL_lights_area` lights to the scene
- [x] Declare active objects, states, actions, slots and variables in `pyxel-models`
- [x] Expose them in the `shapes` Python module
- [x] Export them to glb and glTF in `pyxel-io`, through `glb2-pyxel` and `gltf2-pyxel`
- [x] Provide rules API for transition runner
  - [x] Parse the rules
  - [x] Diverge for light active objects and for geometry-based active objects
  - [x] Propagate `"*"` (with target type filtering, on lights paths assume `"light"` refers to a slot)
  - [x] For lights, propagate `all` with used channels filtering, using `set` as the only supported channel.
  - [x] Take the `set` rule for `lite` and store it for usage with lights.
  - [x] For geo objects, propagate `all` with used channels filtering.
  - [x] Build lookup table of parsed rules per target.
  - [x] Gather all group rules in a lookup table and all slots in a separate lookup table; for lights put `"light"` into slots.
  - [x] Store both lookup tables with loaded active object
- [x] Fix "Order within a tick" in the spec: step 5 registers only the changes made in steps 1 and 4, so a state change that takes no time (it stops at once in step 2 or 3) never sends its new value along the wires; register every output and variable whose value changed anywhere in steps 1 to 4. Resolve before Dollhouse work (stage 4) starts.
- [x] A CLI tool for quick checks of models: read a `.glb` or `.gltf` file and print its bounding box and active objects, with their states, actions, slots, variables and transitions
- [x] Sample models: a door, a light switch, a lamp
- [ ] **Soon:** visibility, the reserved `visible` group channel (as in `KHR_node_visibility`) and the predefined `visible` slot of geometry-based objects, to show and hide groups by state
- [ ] Document new synthesized input slots for spot lights: the inner and the outer cone angles, to "move the aperture"
- [x] Emissive groups that follow their light (`glows`): a light source names the groups whose emissive fades with it, by its current `enabled` and `intensity`; a group listed by several lights takes the largest factor

## Stage 1: Inspector as a viewer

- [x] Inspector app in `extras/inspector`, behind `DOLLHOUSE_WITH_INSPECTOR` (ON by default): a thin(ish) layer of panels and dock layout; the framework it uses stays in `libs/`, for Dollhouse to reuse
- [x] Application framework
  - [x] Input binding engine (buttons, single-axis wheels, two-axis sticks), designed with controllers in mind
  - [x] Mouse and keyboard
  - [x] Keep the window state between runs
- [x] Dependencies: `sdl`, `stb_image` and `imgui` (docking branch) in `conanfile.txt` (see [Dependencies](ui-framework-analysis.md#dependencies))
- [x] SDL3 backend in `libs/backends/sdl3`, replacing `libs/backends/glfw`
  - [x] Window and the main loop
  - [x] Mouse, keyboard and text events fed to the input binding engine
  - [x] Window position, size and state, for keeping them between runs
  - [x] Verify the application framework against it: an empty Inspector window that opens, takes input, closes and reopens where it was left
- [x] SDL3 GPU backend in `libs/backends/sdl3-gpu`
  - [x] Device, Vulkan first, with the platform's native driver as the fallback; the chosen driver goes to the log
  - [x] Shader pipeline: HLSL sources compiled by DXC into SPIR-V and DXIL at build time, built into the library
    - [x] Decide the source language: HLSL
    - [x] Decide when the shaders are compiled: at build time
    - [x] Get DXC: a pinned release, downloaded while configuring (no recipe on Conan Center)
  - [x] UI pass drawing the ImGui draw data through `imgui_impl_sdlgpu3`
- [x] UI in `libs/pyxel-ui` (Dear ImGui, independent of SDL)
  - [x] ImGui context fed from engine events, with the UI font of the OS (Windows and Linux; ProggyForever elsewhere)
  - [x] Docking, with the Inspector layout kept with the window state
  - [x] Controls for the sun
- [x] Model loader/reloader, with a file watcher (the model and the files it depends on, such as the `.bin` of a `.gltf`)
  - [x] List of the files to watch, from an `Assimp::IOSystem` wrapper used by the import: the files opened, the ones looked for but missing, and the external textures of the materials (Assimp does not open those)
  - [x] The stats of each file, taken when it is opened, before it is read
  - [x] Polling watcher in `libs/pyxel-engine`, waking the Inspector loader once a change settles
  - [x] Native backends
    - [x] `ReadDirectoryChangesW`
    - [x] inotify
- [x] Simplest shaders, with diffusion materials
- [x] Back-face culling and depth test
- [x] Orbit camera around the model
- [x] Metallic and roughness factors of plain-color materials, already read from the model, used by the shaders
- [x] A tone map (Khronos PBR Neutral, with Reinhard and an ACES fit to compare) in place of the clipping, so the highlights fade into white instead of burning out
- [x] A floating-point color target, tone mapped in a pass of its own, so the semi-transparent meshes blend before the tone map, not after it
- [x] Textured materials: base color, normal, metallic-roughness, occlusion and emissive maps
- [x] Fallback sky box (the only one in Inspector)
- [x] Light from the sun, without shadows
- [x] Light sources from the model, without shadows

## Stage 2: Inspector as a tester

Needs stage 0.

- [x] Load active objects, states, actions, slots and variables from the glb
- [x] Log view (notes, warnings, errors): the notes in the color of the text, the warnings in amber, the errors in red
- [ ] Model checks (active objects, slots, slot types), reported in the log view
  - [x] A hand-written model breaking the rules, [rule_breakers.gltf](../examples/models/rule_breakers.gltf): each active object on a cube of its own, colored by what the import does with it, whose `extras` name the object and tell what the import reports (`expect`), checked by `pyxel-io-test`
  - [x] The notes of the import worded and ranked as `verify` reports them: left out is an error, read in part a warning, upgraded a note
  - [x] Report the problems of the model itself, which leave no object to drop (a light with a `.` or a `/` in its name): the importer captures the log of Assimp, which nothing set up before; the Log view shows its warnings and errors, `verify` all but the verbose debug messages (the debug messages and the infos with `-v`)
  - [ ] Two lights sharing a name never reach the rules: `aiProcess_ValidateDataStructure` refuses the whole scene; decide between renaming them on import, dropping the flag, or failing the import, and update the spec, which promises to drop the objects describing them
- [x] Runtime for states, actions and slots of a single model, without wires
- [x] UI
  - [x] Controls for states and actions
  - [x] Controls for inputs (needs storage for edited value ≠ next value)
  - [x] View of outputs
- [x] Interactions
  - [x] Pick the active object under the mouse pointer
  - [x] Highlight the mesh of the picked object
  - [x] Trigger the picked object's action (E, Enter, double-click, controller button)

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
- [ ] Merge touching coplanar faces with the same material
- [ ] Read the sky box and the sun
- [ ] Support `transform` on YAML nodes
- [ ] Hand the house over to the viewer (decide: glb through `pyxel-io`, or in memory), keeping rooms and the openings between them for portal culling

## Stage 4: Dollhouse MVP

- [ ] Reuse the Inspector framework (app and UI), with a minimal set of floating windows and widgets over the house instead of docked panels
- [ ] (Re)load project
- [ ] Project observer, reusing the Inspector file watcher (reload when any file of the project changes), watching:
  - the main project file
  - includes
  - textures and bump maps
  - sky box pictures
  - models and the files they depend on (reused from Inspector)
- [ ] Show the house built by Plans
- [ ] Frustum culling of rooms and nodes
- [ ] Place nodes with external models, in their starting states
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
- [ ] Move `shapes` and `verify` to `extras/`, each behind a CMake option, ON by default (`DOLLHOUSE_WITH_SHAPES`, `DOLLHOUSE_WITH_VERIFY`)
  - [ ] `add_subdirectory()` and `add_to_coverage()` of each behind its option
  - [ ] `DynModulesInstall` skips a module whose option is off, and still fails when an enabled module is missing
  - [ ] `.*/extras/.*` in `FILTER_REGEX_INCLUDE` of `linter.yml`
  - [ ] Paths in `.flow/config.yml`, the docs and `AGENTS.md`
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
- [ ] Wires within one model, still in version 1.0 of the interactions: a bedside lamp with a switch on it wires the `enabled` output of its switch to the bulb inside it in the model itself, not in the floor plan
- [ ] Several switches for one light, still in version 1.0 of the interactions: find a way to model two-way (staircase) and intermediate (cross) switches, where flipping any of them toggles the light
- [ ] MacOS implementation
  - [ ] Shader pipeline: MSL for Metal, once macOS is built (SDL_shadercross from the SPIR-V)
  - [ ] Native file watcher backends base on FSEvents
- [ ] Advanced glTF import
  - [ ] `KHR_materials_transmission`
  - [ ] `KHR_materials_volume`
  - [ ] `KHR_materials_specular`: the strength and the color of the reflection of the dielectrics, in place of the 4% of glTF 2
  - [ ] The `texCoord` of `KHR_texture_transform`, which picks another set of texture coordinates
