extends SceneTree

func _initialize() -> void:
    run.call_deferred()

func run() -> void:
    var field = load("res://field.tscn").instantiate()
    root.add_child(field)
    var observer = field.get_node("SDLObserver")
    var deadline := Time.get_ticks_msec() + 20000
    var seen := 0
    var fog_light := 0.0
    while Time.get_ticks_msec() < deadline:
        await process_frame
        if observer.frames == seen: continue
        seen = observer.frames
        if not field.world_3d or field.is_physics_processing() or field.is_processing_input() or \
                field.is_processing_unhandled_input() or not field.bridge.process.is_empty() or \
                field.bridge.connected_to_battle or not field.bridge.orders.is_empty() or field.sim_time != 0:
            push_error("Observer acquired control of the simulation")
            break
        if field.battle_tiles == null or not field.battle_tiles.dirty.is_empty():
            push_error("Incomplete frame")
            break
        if OS.get_cmdline_user_args().has("--synthetic"):
            if field.battle_tiles.codes[0] != [5, 2, 1, 1, 1][seen-1] or \
                    not field.focus_point.is_equal_approx(Vector3(mini(seen, 3) * field.TILE, 0, 0)):
                push_error("Wrong terrain delta or SDL camera center")
                break
            var expected_single: int = [-1, 8, -1, 9, -1][seen - 1]
            var expected_group: Array = [7, 8] if seen == 1 else []
            if field.selected != expected_single or field.group_selection != expected_group or \
                    field.group_rings.size() != expected_group.size() or field.ring.visible != (expected_single >= 0) or \
                    field.auto_select_pending or (seen > 1 and field.actors.has(7)):
                push_error("Selection mirror is stale or independently controlled")
                break
            for id in expected_group:
                if not field.group_rings.has(id) or not field.group_rings[id].visible:
                    push_error("Missing group marker")
                    quit(1)
                    return
            if seen == 4 and field.actors[9].owned:
                push_error("Expected enemy inspection")
                break
        if OS.get_cmdline_user_args().has("--pixels") and seen in [1, 3]:
            # process_frame precedes Node._process. Another mailbox frame may
            # already be ready; hold this exact snapshot until it is rendered.
            observer.set_process(false)
            var pixel: Vector2 = field.camera.unproject_position(Vector3(1, .005, 1))
            await RenderingServer.frame_post_draw
            var image := root.get_texture().get_image()
            observer.set_process(true)
            if observer.frames != seen:
                push_error("Observer advanced during pixel capture")
                break
            if image == null or image.is_empty() or not Rect2i(Vector2i.ZERO, image.get_size()).has_point(Vector2i(pixel)):
                push_error("Missing on-screen battlefield")
                break
            var light := image.get_pixelv(Vector2i(pixel)).get_luminance()
            if seen == 1:
                fog_light = light
            elif light < fog_light + .15:
                push_error("Revealed tile did not brighten: %.4f -> %.4f" % [fog_light, light])
                break
            else:
                print("SDL observer pixel check passed")
        if seen == 5:
            print("SDL observer passed: 5 frames, group/single/clear, no local ticks")
            field.queue_free()
            await process_frame
            quit(0)
            return
    push_error("SDL frame sequence failed")
    quit(1)
