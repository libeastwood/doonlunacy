# Native SDL3 Web port: integration gates

The standalone web handoff demonstration is not the native client. This
increment changes the real `src/main.cpp`, `Application`, and existing
battle snapshot producer; it does not create another simulation.

* Browser main-loop registration calls the same frame, event, state-machine
  and indexed-renderer code as desktop. A suspended tab cannot produce a
  large simulation time step on return; the native timing policy is retained.
* `web/native_observer.js` is a one-slot, same-page mailbox. A same-origin
  Godot iframe explicitly opened with `?observe-native-sdl=1` reads the
  existing native snapshot schema, including the atlas, tiles, sheets,
  visibility, camera and selection. It is observation only, not active
  handoff. Neither the bridge nor this increment uploads asset data.
* The production WASM link is **not yet provided**: target builds of
  libeastwood, SDL3pp, SDL3_mixer, CPython, Boost.Python/filesystem and the
  client are required. Build and runtime must use the same target ABI, not
  host Python or host libraries. Native scripts must be shipped as appropriate
  and private PAK resources must be selected locally by the user.
* The active Godot input path still requires exclusive, acknowledged
  renderer ownership and native pre-tick validation of orders, plus
  pause/scenario reset, save/restore and browser reload coverage.
* Publish only a genuine browser build of the client after full CI,
  independent review, and browser acceptance: 100 SDL/Godot/SDL switches
  without lost or duplicated orders or divergent native simulation hashes,
  same terrain/assets with user-provided resource files, and visual testing.
  The component CI introduced here is not that publication gate.
