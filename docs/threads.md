# Threads

Until now, models were loaded on the thread the 3D view and the GUI run on. This document proposes a loader thread, which hands the imported model and its diagnostics over to the render thread.

The proposal:

## Render (main) thread

1. On `init(argv)`, if there is a path, gives it to the loader and wakes the loader up. The watcher (`pyxel::watcher`) belongs to the loader and starts with it, idle until the first import gives it a list of files.
2. Is ready to receive a "load in progress" notification. For now, it only shows "Loading..." in the log; later it will start an animation and freeze the state for the reload.
3. Is ready to receive a new model. For now, it only moves the camera, updates the title and shows the import notes in the log. Later, it will thaw the state and keep, drop or rebuild each part of it (slots and states, but also the sun and the camera's yaw, pitch and pivot point), then render the model with the current setup (camera, sun, the model's own lights, and the configuration: a grid plane, some artificial walls).
4. If the loader reports a failed load, shows the diagnostics and keeps the previous model.
5. May wake the loader up at any time, not only at start-up, from the "Reload" menu item. Unlike a reload from the watcher, it starts the model over: once the new model arrives, its states go back to their defaults and the camera frames it again. A failed reload keeps the old model and its state. The first load, from `init(argv)`, starts over the same way. See [Starting over](#starting-over).
6. May give the loader another path at any time, from the "Open..." menu item (Ctrl+O), then wakes it up as for "Reload": the new model starts over, with what the settings kept of it from the last time it was open. The dialog of the OS answers on a thread of its own, so its answer goes through a `pyxel::handoff` of its own, taken at the start of a frame. The settings keep the model shown under its own path until the new one arrives, and a failed load keeps the old model on the screen. Every result carries the path it was loaded from, so a result of an import started before the change, arriving after it, is dropped.
7. On shutdown, stops the loader, which stops its watcher first, then its own thread (`watcher::shutdown()`, then `task_thread::shutdown()`), as the watcher wakes the loader up.

### Handing the model over

Neither thread waits for the other. The result goes through a slot, `pyxel::handoff`: the loader posts the result into the slot under a short lock and goes on; at the start of each frame, the render thread takes it out under the same lock, if there is one, and uses it on its own, with no lock held during the frame. A result posted over one not taken yet replaces it: only the newest result counts.

The slot is there instead of a lock the render thread would hold for the whole frame, for two reasons:

- the render thread applies the result itself, so the work that must stay on the main thread, such as setting the window title (`SDL_SetWindowTitle`), and later the GPU uploads, never runs on the loader;
- a `std::mutex` is not fair: a render thread releasing the lock at the end of a frame and taking it again at the start of the next one would usually win over a loader woken up in between, and the loader could wait for many frames.

The old model is destroyed on the render thread, as it will hold GPU resources one day. A result dropped from the slot, never taken, is destroyed on the loader.

### Starting over

The reset is not a flag on the wake-up: wake-ups coalesce, and a result in the slot may be replaced by a newer one before the render thread takes it, so a flag could be lost either way. It is a counter instead:

- the render thread bumps the requested resets, then wakes the loader up;
- the loader reads the counter at the start of an import and stamps the result with it;
- the render thread starts the model over when the stamp differs from the last one it applied.

A later result carries the same or a newer stamp, so a result replaced in the slot cannot hide a reset. A failed import stamps nothing: the old model and its state stay, and the next good import still carries the newer stamp.

The "load in progress" notification is an atomic flag the render thread reads each frame. The render thread draws every frame anyway, so nothing needs to wake it up.

## Loader thread

1. Always runs: a `pyxel::task_thread`, started with the application and sleeping until the first wake-up, checking the stop token whenever it wakes up.
2. Runs one task, fixed when the application is created: a `std::function` the application composes from the ready-made pieces (`io::import_model()`, then the hand-over to the watcher and to the render thread). The task reads what to load from the loader object, which keeps the path under a lock of its own, so a new path can be given at any time, not only before the first wake-up. The first run is the model given on the command line: `application::init` gives the loader the path, then wakes it up. After that, the loader only wakes up when woken.
3. Wake-ups come from the render thread (the first one, a reload from the menu) and from `pyxel::watcher`.
4. Imports the model and keeps the model, the diagnostics and the list of resource files, each with the stats it had when it was read (see [Missed changes](#missed-changes)).
5. Hands the result over to the render thread. A result is one of:
   - **loaded**: the model replaces the current one; the import notes go to the log;
   - **loaded, but empty**: a valid file with nothing in it is still a model, and it replaces the current one, like any other;
   - **failed**: there is no model, only the error message; the render thread keeps the old model, if there is one, or keeps showing nothing after a failed first load. The task catches everything: an `io::import_error` also brings the files read so far, for the watcher; any other `std::exception` and anything else bring only a message. An exception leaving the task would end the program.
6. Hands the resource list over to the watcher: after a failed import, the new files are added to the last list; after a clean one, the list is replaced. The watcher always gets the full list of files of interest at the moment.

### Requests while loading

Requests do not queue up. A wake-up that comes in while an import is running sets a "pending" flag, and when the import ends, the loader starts one more. Ten saves during one long import cost two loads, not ten.

### Shutting down

An Assimp import cannot be interrupted. The loader checks the stop token between imports, so `task_thread::shutdown()` waits for a running import to end, drops its result and returns. With a large model, closing the application may take that long.

## Watcher thread

The watcher gets a list of files and wakes the loader up when one of them changed and the changes have settled. How it learns about the changes is up to its backend. Both kinds of backend run on a thread of their own:

- the **polling** backend sleeps between checks of the file stats;
- a **native** backend (inotify on Linux, `ReadDirectoryChangesW` on Windows, FSEvents on macOS) waits for the system to report a change in the directories of the files. It watches directories, not files: most editors save by writing a temporary file and renaming it over the old one, which a watch on the file itself does not survive.

`pyxel::watcher` has both. The native backend is the default; for now, it is there on Windows (`ReadDirectoryChangesW`) and Linux (inotify), and the watcher polls elsewhere. The checks are in `pyxel::watch_list`, which knows no threads, and the sleep of the thread, with what wakes it up, in `detail::notifier`. The watcher:

1. Always runs; sleeps, checking the stop token whenever it wakes up. Another thread wakes it up with a new list, or to stop it.
2. When the list changes, takes the stats of each file from the list, as the loader recorded them. The native backend listens to the directories of the files from then on. If the system cannot tell about one of them (it does not exist yet, there are more than 63 of them on Windows or more than `fs.inotify.max_user_watches` on Linux, the file system sends no notifications), or once it stops telling (the directory was removed or, on Linux, moved), the watcher polls instead, until the next list.
3. Compares the file system stats with the ones it has. For each file, it keeps the stats of the last import and the stats at the last change, nothing older. The polling backend does it every 250 ms. The native backend does it when the system reports a change in one of the directories, and every 5 seconds besides, for a change the system did not report. It does not look at the names of the changed files: a change of another file in the directory only costs a check.
4. If nothing changed, goes back to sleep.
5. If any of the files changed, checks them every 250 ms, until the writes settle (see [Half-written files](#half-written-files)), then wakes the loader up (which sends the "load in progress" notification, loads the model, updates the watch list and hands the model over), and goes back to sleep.

## Messages between the threads

The loader has no queue: a wake-up only sets its "pending" flag, and the data of the request is the application's. The watcher has a message queue, for the lists of files. A thread posting a message locks the queue, adds the message and releases the lock. The owner of the queue, in its `poll()`, takes the whole queue at once, by a `std::swap` with an empty one under the lock, and then handles the messages with the lock released, checking the stop token between messages.

No thread calls into another while holding a lock of its own: the loader posts the new list to the watcher, and the watcher wakes the loader up. No lock is held for longer than a move, the model's slot included (see [Handing the model over](#handing-the-model-over)).

## Problems to solve

### Missed changes

If the watcher took the stats of a new file when the list reached it, it could miss a change:

1. the loader reads `door.bin`;
2. the user saves the model again;
3. the watcher gets the new list and takes the stats of `door.bin`, already of the new version, so it never sees a change.

So the stats are taken while the files are read: the `Assimp::IOSystem` wrapper records the modification time and the size of each file it opens, and the scan for external textures does the same. The list says which version of each file the model was built from, and the watcher compares the files against that version, not against what it finds when the list arrives.

### Half-written files

An exporter writes the `.gltf` first and the `.bin` after it. A reload started by the first change could read a new `.gltf` with an old or half-written `.bin`. So the watcher waits for the changes to settle: it reports a change only once the stats of the changed files stay the same for one more check, 250 ms later.

## Later

### More than one model

For now, the loader serves the Inspector and one model. Later, it will serve every load of the Dollhouse as well, one at a time, on this thread, with a hand-off after each step: the plan, with no models yet; then the model with the id "door"; then the one with the id "balcony door"; and so on, each shown as soon as it is ready.

### More stages

Nothing decodes the images or uploads the geometry to the GPU yet. Once something does, it will run on the render thread at first and cost frame time for large models. Later, the pipeline may get more stages, off the render thread, maybe each on a thread of its own:

```text
[render: init] / [watcher: reload]
  -> [import: Assimp]
  -> [decode: SDL_image]
  -> [upload: GPU buffers]
  -> [draw: the new geometry]
```
