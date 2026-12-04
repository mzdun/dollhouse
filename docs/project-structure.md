# Dollhouse

The libraries fall into two kinds:

- **Pure libraries** know no window system and no GPU API. They hold the logic and the data, and are tested with a fake backend, so they count towards the coverage.
- **Backends** under `libs/backends/` are the concrete SDL3 code: thin, and the only places where SDL is called.

```mermaid
flowchart BT
    models["pyxel-models"]
    io["pyxel-io"]
    engine["pyxel-engine"]
    ui["pyxel-ui"]
    sdl3["backends/sdl3"]
    gpu["backends/sdl3-gpu"]
    plans["floor-plans"]
    shapes["shapes"]
    verify["verify"]
    inspector["inspector"]
    dollhouse["dollhouse"]
    io --> models
    shapes --> io
    verify --> io
    engine --> io
    ui --> engine
    sdl3 --> engine
    gpu --> sdl3
    plans --> engine
    inspector --> ui
    inspector --> gpu
    dollhouse --> plans
    dollhouse --> ui
    dollhouse --> gpu
```

The reasons behind this split, the libraries considered and the event flow are in [ui-framework-analysis.md](ui-framework-analysis.md).

## Pyxel models

- uses `pyxel` namespace
- contains 3D graphics math
  - based on glm
  - uses strong typedefs for angles, lengths, offsets and sizes, inspired by std::chrono
- defines 3D objects, some anonymous, some named; named object may have event handling (mostly: activate). Think light switches, doors opening/closing.
- defines materials: paints, textures, allows wrapping a texture on a group
- defines directional, spot and point lights

## Pyxel I/O

- uses `pyxel::io` namespace
- depends on `pyxel-models`
- uses assimp to load/store objects
- reads and writes what Assimp cannot: area lights and the interactions of active objects, in glTF 2 (`glb2-pyxel`, `gltf2-pyxel`)

## Pyxel engine

- uses `pyxel` and `pyxel::app` namespaces
- depends on `pyxel-io`
- knows no window system, no GPU API and no ImGui
- allows watching file changes to notify the upper layers to refresh their logic (`pyxel::watcher`)
- registers the file types of an application with the shell, on Windows in the registry of the user, and takes them back (`pyxel::app::register_file_type()`, `unregister_file_type()`)
- defines the application lifecycle (`setup`, `update(dt)`, `draw`, `shutdown`), with the backends picked by the application
- defines its own events and key codes; the backends translate theirs into these
- defines the input binding engine: buttons, wheels and sticks from the keyboard, mouse and gamepads, mapped to commands; gameplay bindings use scancodes, shortcuts use keycodes
- defines the window and platform interfaces, and the window state kept between runs (position, size, maximized, monitor)
- defines cameras (free-flying or player-bound)
- enables object collisions to enable the player-bound movement
- describes what is drawn, as data with no GPU calls: the scene with its meshes, materials, lights, textures and sky boxes, and the order of the passes
- runs the loading off the render thread: `task_thread` runs a task the application composes each time it is woken up, and `handoff` passes the newest result to the render thread (see [threads.md](threads.md))

## Pyxel UI

- uses `pyxel::ui` namespace
- depends on `pyxel-engine` and Dear ImGui (docking branch)
- owns the ImGui context, feeds ImGui from engine events (not through `imgui_impl_sdl3`), sets up docking and the font: the UI font of the OS, from the platform interface, or ProggyForever (embedded in ImGui) when the platform has none
- sends the cursor shape and the text input (with the place for the IME) back through the window interface, and reaches the clipboard through the platform interface
- hands over ImGui's draw data each frame without drawing it, so it runs headless in the tests
- does not wrap the widgets; panels call ImGui directly
- ImGui stays out of the public headers of the engine

## SDL3 backend

- uses `pyxel::sdl3` namespace
- lives in `libs/backends/sdl3`
- depends on `pyxel-engine` and SDL3
- implements the window and platform interfaces: creates the window, drains the SDL event queue and translates it into engine events (keys by their place and by their label on the layout, mouse, text, focus, gamepad hotplug, buttons and axes), reads and applies the window state, sets the cursor shape, starts and stops the text input, reads and writes the clipboard, and hands over the UI font of the OS (Windows, and Linux through the XDG Desktop Portal and fontconfig)
- knows nothing about the GPU; owns no camera, HUD or font

## Dialogs backend

- uses `pyxel::dialogs` namespace
- lives in `libs/backends/dialogs`
- depends on mbits-args
- says what an application has to say before it has a window: the help, the version and the errors; a WIN32 application on Windows has no console, so there it shows a dialog box (the help in a monospace text box), and elsewhere it prints to stdout or stderr
- `args_hooks` sends the help and the errors of the command line parser there, through the hooks of mbits-args

## SDL3 GPU backend

- uses `pyxel::sdl3::gpu` namespace
- lives in `libs/backends/sdl3-gpu`
- depends on `backends/sdl3`, on `pyxel-ui`, and on Dear ImGui for `imgui_impl_sdlgpu3`
- the only library calling the SDL GPU API
- creates the device, Vulkan first, falling back to the platform's native driver (D3D12, Metal), and claims the window for it
- shaders are written once, in HLSL (`src/shaders/`), compiled by DXC at build time into SPIR-V and DXIL, and built into the library as byte arrays (`add_shaders()` in `.flow/cmake/shaders.cmake`)
- owns the shaders, buffers, textures and pipelines, and runs the passes the engine describes: the scene, the overlay, and the UI (the draw data of `pyxel-ui`)
- its caches are objects created by the application and passed down, not singletons
- puts the platform, the window, the device, the renderer, the scene pass, the ImGui context and the ImGui pass together in the right order of destruction (`imgui_stack`), as the stack the applications pick

## Shapes (python package)

- uses `shapes` namespace
- depends on `pyxel-io`
- a Python 3 package exposing `pyxel-models`
- is a tool (has a `__main__`), so it can be used directly
- batch and single mode, plus `--watch` mode

## Verify (tool)

- depends on `pyxel-io`
- reads a `.glb` or `.gltf` file and prints its bounding box and active objects, and emulates their actions

## Floor plans

- uses `plans` namespace
- depends on rapidyaml for the project files, YAML and JSON alike, and on `pyxel-engine`, once it puts the scene together
- main responsibility is to define the YAML parser and putting the whole scene together
- finds the root file of a project given as a directory (`plans::root_file()`)
- reads a project (`read_project`): the root file and its includes, combined into one project as [Combining files](plans-schema.md#general-notes) says; every combined entry keeps the file and the place it came from, for the relative paths and the messages
- reads the files through `file_system`: the disk, with the case of every name checked, or the memory in the tests
- verifies a project (`verify_project`): every file against `schemas/house.schema.json`, built into the library, and then the project as a whole: the required values, the names of nodes and openings, the references between the entries and the walls starting from one another
- checks the JSON Schema itself (`json_schema`): the keywords of draft 2020-12 the house schema uses, over the rapidyaml trees, with the scalars of YAML typed by the core schema of YAML 1.2, so every error keeps its line and column

## Inspector (app)

- depends on `pyxel-ui`, `backends/sdl3-gpu` and `backends/dialogs`
- views and tests a single model
- a tool UI: most panels (log, sun, states, actions, inputs, outputs) are docked around the 3D view, and the dock layout is kept with the window state

## Dollhouse (app)

- uses `house` namespace
- depends on `floor-plans`, `pyxel-ui`, `backends/sdl3-gpu` and `backends/dialogs`
- selects the backends for engine
- runs the application
- keeps the house in front: a minimal set of floating windows and widgets over the 3D view, each listed in the View menu
- keeps its settings between runs in `~/.dollhouse`

## Rules

- The window is only a window. Cameras, HUD, messages and fonts live in the application or the renderer.
- No singletons; services are created in `main` or by the application and passed by reference.
- No string-addressed widgets; panel code reads the application state directly.
- A header of a lower layer never includes a higher one.
- Every SDL and ImGui pointer is owned by a `std::unique_ptr` whose deleter is an empty type, so the handle is the size of the pointer. GPU resources, released through their device, are the one exception (see [Handles](ui-framework-analysis.md#handles)).
