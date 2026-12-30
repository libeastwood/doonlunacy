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
            if field.battle_tiles.codes[0] != [5, 2, 1][seen-1] or \
                    not field.focus_point.is_equal_approx(Vector3(seen * field.TILE, 0, 0)):
                push_error("Wrong terrain delta or SDL camera center")
                break
        if OS.get_cmdline_user_args().has("--pixels") and seen in [1, 3]:
            # Same cell, same atlas, first hidden and then fully exposed.
            var pixel: Vector2 = field.camera.unproject_position(Vector3(1, .005, 1))
            await RenderingServer.frame_post_draw
            var image := root.get_texture().get_image()
            if image == null or image.is_empty() or not Rect2i(Vector2i.ZERO, image.get_size()).has_point(Vector2i(pixel)):
                push_error("Missing on-screen battlefield")
                break
            var light := image.get_pixelv(Vector2i(pixel)).get_luminance()
            if seen == 1:
                fog_light = light
            elif light < fog_light + .15:
                push_error("Revealed tile did not brighten")
                break
            else:
                print("SDL observer pixel check passed")
        if seen == 3:
            print("SDL observer passed: 3 frames, no local ticks")
            field.queue_free()
            await process_frame
            quit(0)
            return
    push_error("SDL frame sequence failed")
    quit(1)
