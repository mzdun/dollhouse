# Previously on&hellip;

The finished stages and items of the [roadmap](./roadmap.md) are kept here, so the roadmap lists only the work still open.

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
- [x] Move `shapes` and `verify` to `extras/`, each behind a CMake option, ON by default (`DOLLHOUSE_WITH_SHAPES`, `DOLLHOUSE_WITH_VERIFY`)
  - [x] `add_subdirectory()` and `add_to_coverage()` of each behind its option
  - [x] `DynModulesInstall` skips a module whose option is off, and still fails when an enabled module is missing
  - [x] `.*/extras/.*` in `FILTER_REGEX_INCLUDE` of `linter.yml`
  - [x] Paths in `.flow/config.yml`, the docs and `AGENTS.md`
- [x] Wires within one model: a bedside lamp with a switch on it wires the `enabled` output of its switch to the bulb inside it in the model itself, not in the floor plan
  - [x] Propose the changes to the [spec](model-interactions.md#wires-within-a-model): `wires` of a geometry-based object in `PYXEL_interactions`, from its own output slots to `"<object>.<slot>"` of the same model, still in version 1.0
  - [x] Read and write `wires` in `pyxel-models`, `pyxel-io` and `shapes` (`add_active_object(wires=[...])`), checked on export; on import, a broken wire is dropped alone
  - [x] Wires and the startup burst move from Stage 4 to the Inspector, which needs them to run a single model
  - [x] A wire into a variable moves it with the transition of its `set` channel, timed on its own; of a state and a wire, the later one takes the slot over
  - [x] `verify` test of the broken wires within one model
- [x] Model names: reject `\0`, `:` and the reserved names of Windows (`CON`, `NUL`, ...), which still pass the check of the output directory
- [x] `python -m shapes` started in the scripts directory without `-d` still has it as `sys.path[0]` (set by Python itself); document `python -P -m shapes`, or `PYTHONSAFEPATH=1` in the help of `-d`
- [x] Packages and the variant file of `shapes`
  - [x] Install the `.pyi` stubs with the module (CPack)
  - [x] Leave the MSVC import library (`shapes.lib`) out of the packages: the module is built as a `MODULE` library, which has none
  - [x] `dirty` in `__init__.variant.json` ignores the untracked files (`git status --porcelain --untracked-files=no`)
  - [x] Expose the variant to the module users (`shapes.__variant__`), read from the file next to the binary on import; typed, not valued, in the stubs
- [x] Range-checked unit conversions: `value_cast`, `round` and the converting constructor of `pyxel::math::value` have undefined behavior for NaN, infinity and out-of-range values when converting to integral storage, and for an overflow towards a finer integral unit
  - [x] A checked variant: `checked_cast` and `checked_round` return an empty `std::optional` for a value the target cannot hold; `format_dyn` uses `checked_round` in place of its own check
  - [x] The unchecked ones stay `noexcept` and assert on the range in Debug builds; at compile time, a value out of range does not compile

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
- [x] Model checks (active objects, slots, slot types), reported in the log view
  - [x] A hand-written model breaking the rules, [rule_breakers.gltf](../examples/models/rule_breakers.gltf): each active object on a cube of its own, colored by what the import does with it, whose `extras` name the object and tell what the import reports (`expect`), checked by `pyxel-io-test`
  - [x] The notes of the import worded and ranked as `verify` reports them: left out is an error, read in part a warning, upgraded a note
  - [x] Report the problems of the model itself, which leave no object to drop (a light with a `.` or a `/` in its name): the importer captures the log of Assimp, which nothing set up before; the Log view shows its warnings and errors, `verify` all but the verbose debug messages (the debug messages and the infos with `-v`)
  - [x] Two lights sharing a name never reach the rules: `aiProcess_ValidateDataStructure` refuses the whole scene, so the import fails, as the spec now says
- [x] Runtime for states, actions and slots of a single model, without wires
- [x] UI
  - [x] Controls for states and actions
  - [x] Controls for inputs (needs storage for edited value ≠ next value)
  - [x] View of outputs
- [x] Interactions
  - [x] Pick the active object under the mouse pointer
  - [x] Highlight the mesh of the picked object
  - [x] Trigger the picked object's action (E, Enter, double-click, controller button)
