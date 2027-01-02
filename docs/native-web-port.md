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
  handoff in the public Godot UI. A control-lease seam is now implemented
  in the transport and native frame loop, pending full Godot UI integration.
  Neither the bridge nor this increment uploads asset data.
* The pinned `native-wasm-client.yml` workflow cross-compiles the graphics
  and Python SDKs, links the production client and probes the result in
  Chromium. All target archives must have wasm32 objects. Graphics SDK
  and CPython have reached the archive gate; Boost and the complete client
  link still need CI verification. Private PAK resources are selected
  locally by the user, never packaged in CI.
* The JS/native control seam requests exclusive ownership only after a full
  snapshot acknowledgement, commits changes before SDL events, and drains
  bounded tactical orders through the existing native validator before the
  authoritative single-player combat tick. Scenario invalidation revokes
  ownership. The UI is still read-only until Godot command/selection/camera
  wiring and the complete integration test are finished. Pause, save/restore,
  browser reload and cockpit/city/multiplayer handoffs remain release gates.
* Publish only a genuine browser build of the client after full CI,
  independent review, and browser acceptance: 100 SDL/Godot/SDL switches
  without lost or duplicated orders or divergent native simulation hashes,
  same terrain/assets with user-provided resource files, and visual testing.
  The component CI introduced here is not that publication gate.
