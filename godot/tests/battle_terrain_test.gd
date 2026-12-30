extends SceneTree

const Terrain = preload("res://battle_terrain.gd")
var failures := 0
var checks := 0

func check(ok: bool, message: String) -> void:
    checks += 1
    if not ok:
        failures += 1
        push_error(message)

func _initialize() -> void:
    run.call_deferred()

func run() -> void:
    # Exercise the actual field snapshot and radar path with synthetic pixels.
    var field = load("res://field.tscn").instantiate()
    field.settings_path = "user://test-terrain-%d.cfg" % OS.get_process_id()
    root.add_child(field)
    field.set_process(false)
    field.set_physics_process(false)
    var rows := []
    var textures := []
    for y in 18:
        rows.append("0".repeat(33))
        var line := []
        line.resize(33)
        line.fill(1)
        textures.append(line)
    var snapshot := {"map": rows, "texture_map": textures, "start": [15, 15],
        "atlas": [32, 16, 16, "ffffffff".repeat(512)]}
    field.apply_snapshot(snapshot)
    var land: Terrain = field.battle_tiles
    check(land.chunks.size() == 6, "partial chunks lost")
    check(land.position == Vector3(-30, 0, -30), "wrong native origin")
    var distant: ArrayMesh = land.chunks[Vector2i(2, 0)].mesh
    var near_mesh: ArrayMesh = land.chunks[Vector2i.ZERO].mesh
    field.apply_snapshot({"tiles": [[15,15,2,1], [16,15,2,1], [15,16,2,1], [16,16,5,1]]})
    check(land.chunks[Vector2i(2, 0)].mesh == distant, "unrelated chunk rebuilt")
    check(land.chunks[Vector2i.ZERO].mesh != near_mesh, "missing geometry update")
    var fog := Vector2i(16, 16)
    var flat := true
    for p in land.fan(fog):
        flat = flat and is_equal_approx(p.y, Terrain.BASE)
    check(flat and land.frames[16*33+16] == 0, "fog exposed height or texture")
    check(field.radar.terrain.get_pixel(16,16).is_equal_approx(field.radar.TERRAIN_COLORS[5]),
        "radar disagrees with fog")
    near_mesh = land.chunks[Vector2i.ZERO].mesh
    field.apply_snapshot({"tiles": [[16,16,2,1]]})
    check(land.chunks[Vector2i.ZERO].mesh != near_mesh, "diagonal chunk missed reveal")
    var ridge := land.fan(fog)[0]
    check(ridge.y > .5 and ridge == land.fan(Vector2i(15,15))[2], "split ridge")
    check(ridge == land.fan(Vector2i(15,16))[1] and ridge == land.fan(Vector2i(16,15))[3],
        "chunk corners disagree")
    var target := land.position + land.fan(fog)[4]
    var vertical = land.pick(target + Vector3.UP * 8, Vector3.DOWN)
    check(vertical != null and vertical.distance_to(target) < .001, "vertical peak pick")
    field.focus_point = Vector3.ZERO
    field.view_size = 18
    field.update_camera()
    var slope := (land.fan(fog)[0] + land.fan(fog)[1] + land.fan(fog)[4]) / 3 + land.position
    var screen: Vector2 = field.camera.unproject_position(slope)
    check(field.surface_at(screen).distance_to(slope) < .002, "camera ray missed slope")
    check(field.tile_at(screen) == fog, "wrong native tile under cursor")
    check(land.pick(Vector3(-100,10,-100),Vector3.DOWN) == null, "picked outside map")
    root.size = Vector2i(1100, 680)
    await process_frame
    screen = field.camera.unproject_position(slope)
    check(field.surface_at(screen).distance_to(slope) < .002, "resized camera missed slope")
    var ridge_hit = land.pick(land.position + ridge + Vector3.UP * 5, Vector3.DOWN)
    check(ridge_hit != null and ridge_hit.distance_to(land.position + ridge) < .001,
        "shared vertex did not resolve to the ridge")
    field.apply_snapshot({"tiles": [[16,16,5,1], [0,0,3,0], [32,17,4,0]]})
    check(is_equal_approx(land.fan(Vector2i(15,15))[2].y, Terrain.BASE), "stale ridge")
    # Build the same field independently to catch stale chunk buffers.
    rows[15] = "0".repeat(15) + "22" + "0".repeat(16)
    rows[16] = "0".repeat(15) + "25" + "0".repeat(16)
    rows[0] = "3" + "0".repeat(32)
    rows[17] = "0".repeat(32) + "4"
    textures[0][0] = 0
    textures[17][32] = 0
    field.apply_snapshot(snapshot)
    check(not land.visible and land.is_queued_for_deletion(), "previous battlefield still active")
    var triangles := 0
    for key in land.chunks:
        var a: Array = land.chunks[key].mesh.surface_get_arrays(0)
        var b: Array = field.battle_tiles.chunks[key].mesh.surface_get_arrays(0)
        for channel in [Mesh.ARRAY_VERTEX, Mesh.ARRAY_NORMAL, Mesh.ARRAY_TEX_UV, Mesh.ARRAY_TEX_UV2]:
            check(a[channel] == b[channel], "incremental geometry differs from fresh map")
        triangles += a[Mesh.ARRAY_VERTEX].size() / 3
        var upwards := true
        for n in a[Mesh.ARRAY_NORMAL]:
            if n.y <= 0: upwards = false
        check(upwards, "inverted face")
    check(triangles == 33 * 18 * 4, "missing terrain faces")
    # Geometry must survive strategic zoom without changing the selected actor.
    var scout: Dictionary = field.actors[10]
    var original: Vector3 = scout.body.position
    field.view_size = 48
    field.update_camera()
    check(scout.sprite.visible and not scout.visual.visible, "missing adaptive overview")
    var toggle := InputEventKey.new()
    toggle.keycode = KEY_F10
    toggle.pressed = true
    toggle.ctrl_pressed = true
    root.push_input(toggle, true)
    check(not field.world_3d, "modified shortcut changed mode")
    toggle.ctrl_pressed = false
    root.push_input(toggle, true)
    check(field.world_3d and scout.visual.visible and not scout.sprite.visible,
        "strategic zoom replaced geometry")
    toggle.echo = true
    root.push_input(toggle, true)
    toggle.echo = false
    toggle.pressed = false
    root.push_input(toggle, true)
    check(field.world_3d and scout.lod_tier == 1, "repeat or release changed mesh mode")
    toggle.pressed = true
    root.push_input(toggle, true)
    check(not field.world_3d and scout.sprite.visible and field.selected == 10 and
        scout.body.position == original, "return from 3D changed actor or selection")
    field.queue_free()
    await process_frame
    print("Battle terrain: %d checks, %d failures, %d triangles" % [checks, failures, triangles])
    quit(1 if failures else 0)
