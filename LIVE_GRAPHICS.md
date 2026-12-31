# Native live graphics experiment

Start the regular Linux client with the original game data configured. The
classic indexed display is the default. Tap F10 or choose **Toggle 3D view**
in Options. Use an unbound SDL key name in DOON_GRAPHICS_KEY to override F10. Unknown keys and reserved game bindings fall back to F10.
Set DOON_GODOT to the Godot 4 executable if it is outside PATH. For a relocated
installation set DOON_GODOT_PROJECT to the directory containing live_view.gd.

The native client owns the game, clocks, sound, camera, order queue, controls
and saves. MapWidget applies the original exploration check. For each visible
supported object, ObjectClass offers an immutable record with ID, model, pose,
screen bounds and house color. Only ID, model and orientation cross the process
boundary. Godot uses the GLB rig rest pose, an orthographic projection and a
software depth buffer. SDL caches the resulting transparent tiles by model and
orientation, applies team colors and clips each view separately. The helper
never opens a gameplay session. The standalone field scene and battle_link
retain their separate preview and command-driven workflows.

Trikes, Harvesters, Windtraps and Refineries use GLB rigs. The live view
uses procedural low-poly shapes for the remaining registered unit, building
and city types. Aliases share a model. Sand, dunes, rock, mountains and both spice densities use cached height
meshes layered over the explored native map before roads and shroud. Effects,
cockpit, HUD and Mentat retain native presentation. The helper
is optional. While it loads, or on launch failure, lost process, invalid PNG
or a ten-second request timeout, the client draws original sprites. Toggle
again to retry. This does not implement a second full 3D world, animated
Godot rig playback, a new save format or a new replay subsystem.

## Build and verification

Use libeastwood with LIBEASTWOOD_BUILD_GPL_DUNEMAP=ON when the map generator
is packaged separately. Point CMAKE_PREFIX_PATH and PKG_CONFIG_PATH at its
installation. Configure DOONLUNACY_RETAIL_TEST_DATA with a local PAK directory
for campaign, split-screen and multiplayer coverage. DOONLUNACY_GODOT_EXECUTABLE
enables the real headless tests. The classic build has no Godot link dependency.

The live-graphics-determinism test replays two tax orders in separate native
processes with isolated configuration directories and compares matchStateDigest
after each of 4096 fixed updates. It saves and reads city campaign progress.
The digest covers selected player, entity and city state. It is not a complete
serialization of RNG, EMC, fog or queues. The test with Godot installed also
requires 100 observed presentation transitions, including an enhanced pose
on every switch into the Godot view. The separate
godot-live-view test verifies indexed pixels for all 46 model types and six terrain surfaces. The
godot-field-headless test exercises only the standalone scene.

## Godot battle map

Launch `godot --path godot -- --battle-engine=/absolute/path/to/doonlunacy-godot-battle`
with the native data directory configured. The C++ child owns the match.
On the tactical map, F10 keeps volumetric actors and projectiles in 3D at
strategic zoom. Press it again for the adaptive sprite overview. This switch
belongs to the Godot client. It does not transfer a running SDL session.

The field builds connected terrain from visible native tile classes. Each
16 × 16 chunk shares edge heights with its neighbours. Reveals and terrain
changes refresh affected chunks. Unexplored cells have no elevation detail
or source texture index. Map orders and placement use the projected surface,
while the simulation still decides whether a destination or build is legal.
Heights are visual approximations. The native map retains its movement rules.

Run `godot --headless --path godot --script res://tests/battle_terrain_test.gd`
for a synthetic snapshot, seam, fog, camera and strategic zoom check.

## Read-only 3D view of an SDL battle on Linux

Use one fresh private directory per local single-player session. Start the
observer from the source tree and open a regular campaign in SDL.

```sh
session=$(mktemp -d) || exit 1
godot --path godot -- --observe-sdl="$session" &
viewer=$!
DOON_OBSERVER_DIR="$session" build/client/src/doonlunacy
kill "$viewer" 2>/dev/null || true
wait "$viewer" 2>/dev/null || true
rm -f "$session/frame" "$session/writing" "$session/reset" "$session/next"
rmdir "$session"
```

The second window follows the center and current visible single/group selection
of the SDL tactical map. Removed units and scenario changes clear stale markers;
the observer never automatically selects a replacement. Keep issuing orders in SDL. This mode is separate from F10 and the standalone battle engine.
The observer stops receiving updates outside the tactical map, including in
the cockpit and city mode. Split-screen and network play are unverified.

The SDL thread answers at most one request every 50 ms. The first response
contains the map, atlas and visible objects. Later frames carry tile deltas,
visible objects and any new sheets. A disconnected reader leaves at most one
pending frame. Reopening the viewer requests a complete refresh. Keep this
directory private and local because frames can contain original artwork.
