extends SceneTree

var failed := false

func check(ok: bool, message: String) -> void:
    if not ok:
        push_error(message)
        failed = true

func _initialize() -> void:
    run.call_deferred()

func click_map(button: MouseButton, point: Vector2, ctrl := false, twice := false, shift := false) -> void:
    var event := InputEventMouseButton.new()
    event.ctrl_pressed = ctrl
    event.shift_pressed = shift
    event.double_click = twice
    event.button_index = button
    event.position = point
    event.pressed = true
    root.push_input(event, true)
    event.pressed = false
    root.push_input(event, true)

func press_key(code: Key, ctrl := false, shift := false) -> void:
    var key := InputEventKey.new()
    key.ctrl_pressed = ctrl
    key.shift_pressed = shift
    key.keycode = code
    key.pressed = true
    root.push_input(key, true)
    key.pressed = false
    root.push_input(key, true)

func hold_key(code: Key, down: bool) -> void:
    var key := InputEventKey.new()
    key.physical_keycode = code
    key.pressed = down
    Input.parse_input_event(key)
    Input.flush_buffered_events()

func hold_mouse(button: MouseButton, down: bool) -> void:
    var event := InputEventMouseButton.new()
    event.button_index = button
    event.position = root.get_visible_rect().get_center()
    event.pressed = down
    Input.parse_input_event(event)
    Input.flush_buffered_events()

func check_pause(field) -> void:
    var id: int = field.pilot
    press_key(KEY_F6)
    check(field.paused and field.pause_button.text.contains("Resume") and not field.radar.visible,
        "F6 did not pause the cockpit or the radar obscured it")
    # Drain any native tick sent before the pause, then count subsequent snapshots.
    var deadline := Time.get_ticks_msec() + 3000
    while field.live and field.bridge.waiting and Time.get_ticks_msec() < deadline:
        await process_frame
    check(not field.live or not field.bridge.waiting, "in-flight snapshot did not finish during pause")
    var snapshots := [0]
    var count_reply := func(_data): snapshots[0] += 1
    if field.live: field.bridge.snapshot.connect(count_reply)
    var clock_before: float = field.sim_time
    var position_before: Vector3 = field.actors[id].body.position
    press_key(KEY_SPACE)
    check(field.paused and not field.fire_pressed, "paused cockpit queued a shot")
    var drive := InputEventKey.new()
    drive.physical_keycode = KEY_W
    drive.pressed = true
    Input.parse_input_event(drive)
    for frame in 10: await physics_frame
    drive.pressed = false
    Input.parse_input_event(drive)
    check(field.pilot == id and field.actors[id].body.position == position_before and
        field.sim_time == clock_before and snapshots[0] == 0, "paused cockpit advanced")
    if field.live: field.bridge.snapshot.disconnect(count_reply)
    click_map(MOUSE_BUTTON_LEFT, field.pause_button.get_global_rect().get_center())
    for frame in 5: await physics_frame
    check(not field.paused and field.pilot == id and field.sim_time > clock_before, "Resume lost the driver")

func check_focus_pause(field) -> void:
    var driver: int = field.pilot
    hold_key(KEY_W, true)
    hold_key(KEY_C, true)
    field.notification(Node.NOTIFICATION_APPLICATION_FOCUS_OUT)
    check(field.paused and field.pilot == driver and field.instruments.visible and not field.fire_pressed,
        "losing focus did not pause with the same driver")
    var deadline := Time.get_ticks_msec() + 3000
    while field.live and field.bridge.waiting and Time.get_ticks_msec() < deadline:
        await process_frame
    var clock: float = field.sim_time
    var position: Vector3 = field.actors[driver].body.position
    field.notification(Node.NOTIFICATION_APPLICATION_FOCUS_IN)
    for frame in 8: await physics_frame
    check(field.paused and field.sim_time == clock and field.actors[driver].body.position == position,
        "regaining focus resumed play before the player chose to")
    press_key(KEY_F6)
    for frame in 8: await physics_frame
    hold_key(KEY_W, false)
    hold_key(KEY_C, false)
    check(not field.paused and field.pilot == driver and field.sim_time > clock and
        field.actors[driver].body.position.is_equal_approx(position) and field.crosshair.visible,
        "resuming after focus loss reapplied held throttle or rear view")
    hold_key(KEY_C, true)
    await physics_frame
    await process_frame
    check(not field.crosshair.visible, "fresh rear-view input was ignored")
    hold_key(KEY_C, false)

func check_options(field) -> void:
    var selected: int = field.selected
    var previous_turn: float = field.mouse_turn
    var previous_setting: float = field.sensitivity_slider.value
    await process_frame
    click_map(MOUSE_BUTTON_LEFT, field.options_button.get_global_rect().get_center())
    await process_frame
    check(field.paused and field.options_panel.is_visible_in_tree(), "Options did not pause and open")
    var slider: Rect2 = field.sensitivity_slider.get_global_rect()
    var value_point := slider.position + slider.size * Vector2(.92 if previous_setting < 1.5 else .1, .5)
    click_map(MOUSE_BUTTON_LEFT, value_point)
    check(field.mouse_turn != previous_turn, "Options slider did not adjust mouse sensitivity")
    var saved := ConfigFile.new()
    check(saved.load(field.settings_path) == OK and
        saved.get_value("cockpit", "sensitivity") == field.sensitivity_slider.value,
        "cockpit sensitivity did not save")
    field.sensitivity_slider.value = previous_setting
    DirAccess.remove_absolute(field.settings_path)
    press_key(KEY_ESCAPE)
    check(not field.options_panel.visible and field.paused and field.selected == selected,
        "closing Options lost the pause or selection")
    press_key(KEY_F6)
    check(not field.paused, "Resume failed after changing options")


func check_trigger_tap(field) -> void:
    # Wait with the trigger up, then send one press and release in the same frame.
    var deadline := Time.get_ticks_msec() + 6000
    while not field.instruments.text.contains("Gun ready") and Time.get_ticks_msec() < deadline:
        await process_frame
    check(field.instruments.text.contains("Gun ready"), "gun failed to load with the trigger released")
    if field.live:
        var previous: Array = field.actors.keys()
        press_key(KEY_SPACE)
        check(field.fire_pressed, "released trigger was lost before the battle tick")
        deadline = Time.get_ticks_msec() + 2000
        var shot := false
        while not shot and Time.get_ticks_msec() < deadline:
            await process_frame
            for actor in field.actors.values():
                if actor.id not in previous and actor.owned and actor.kind == "Projectile":
                    shot = true
                    check(actor.get("cockpit_mesh", false) and actor.visual.visible and
                        actor.visual.mesh is ArrayMesh and not actor.sprite.visible,
                        "possess mode did not use the projectile's 3D silhouette")
                    var shot_base: float = actor.visual.mesh.get_aabb().position.y
                    check(is_zero_approx(shot_base) and actor.visual.position.y > 0.0,
                        "projectile mesh extended below the height sent by the engine")
                    break
        check(shot, "single tap with a loaded gun produced no native projectile")
    else:
        click_map(MOUSE_BUTTON_LEFT, root.get_visible_rect().size / 2)
        await physics_frame
        await process_frame
        var scout: int = field.pilot
        check(field.instruments.text.contains("Reloading"), "brief mouse click did not fire the field Trike")
        press_key(KEY_ESCAPE)
        press_key(KEY_TAB)
        press_key(KEY_P)
        check(field.pilot != scout and field.instruments.text.contains("Gun ready"),
            "the escort inherited the scout's reload")
        press_key(KEY_ESCAPE)
        press_key(KEY_TAB, false, true)
        press_key(KEY_P)
        check(field.pilot == scout, "failed to return to the scout")
    if field.actors[field.pilot].kind == "Trike":
        check(field.instruments.text.contains("Reloading"), "cockpit did not show the spent gun reloading")
        deadline = Time.get_ticks_msec() + 6000
        while not field.instruments.text.contains("Gun ready") and Time.get_ticks_msec() < deadline:
            await process_frame
        check(field.instruments.text.contains("Gun ready"), "spent gun did not reload without another shot")

func check_resume_controls(field) -> void:
    var deadline := Time.get_ticks_msec() + 6000
    while not field.instruments.text.contains("Gun ready") and Time.get_ticks_msec() < deadline:
        await process_frame
    check(field.instruments.text.contains("Gun ready"), "gun was not ready for the resume test")
    press_key(KEY_F6)
    deadline = Time.get_ticks_msec() + 3000
    while field.live and field.bridge.waiting and Time.get_ticks_msec() < deadline:
        await process_frame
    var position_before: Vector3 = field.actors[field.pilot].body.position
    var heading_before: float = field.heading
    hold_key(KEY_W, true)
    hold_key(KEY_D, true)
    hold_key(KEY_SPACE, true)
    hold_mouse(MOUSE_BUTTON_LEFT, true)
    press_key(KEY_F6)
    for frame in 12: await physics_frame
    check(not field.paused and field.actors[field.pilot].body.position.is_equal_approx(position_before) and
        is_equal_approx(field.heading, heading_before) and field.instruments.text.contains("Gun ready"),
        "resuming reapplied held driving or firing input")
    hold_key(KEY_W, false)
    hold_key(KEY_D, false)
    hold_key(KEY_SPACE, false)
    hold_mouse(MOUSE_BUTTON_LEFT, false)
    hold_key(KEY_D, true)
    for frame in 4: await physics_frame
    hold_key(KEY_D, false)
    check(not is_equal_approx(field.heading, heading_before), "fresh steering was ignored after resuming")

func check_pilot_handoff(field) -> void:
    var driver: int = field.pilot
    press_key(KEY_ESCAPE)
    press_key(KEY_X)
    if field.live:
        await await_feedback(field, "Stop Accepted")
    var position: Vector3 = field.actors[driver].body.position
    hold_key(KEY_W, true)
    hold_key(KEY_D, true)
    hold_key(KEY_SPACE, true)
    hold_mouse(MOUSE_BUTTON_LEFT, true)
    hold_mouse(MOUSE_BUTTON_RIGHT, true)
    press_key(KEY_P)
    var heading: float = field.heading
    var motion := InputEventMouseMotion.new()
    motion.button_mask = MOUSE_BUTTON_MASK_RIGHT
    motion.relative = Vector2(90, 25)
    root.push_input(motion.duplicate(), true)
    check(field.look_offset.is_zero_approx(), "held free look took effect on cockpit entry")
    hold_mouse(MOUSE_BUTTON_RIGHT, false)
    hold_mouse(MOUSE_BUTTON_RIGHT, true)
    root.push_input(motion, true)
    check(not field.look_offset.is_zero_approx(), "fresh free look input was ignored")
    hold_mouse(MOUSE_BUTTON_RIGHT, false)
    for frame in 12: await physics_frame
    check(field.pilot == driver and field.actors[driver].body.position.is_equal_approx(position) and
        is_equal_approx(field.heading, heading) and field.instruments.text.contains("Gun ready"),
        "cockpit entry reapplied held throttle, steering or fire")
    press_key(KEY_ESCAPE)
    var center: Vector3 = field.focus_point
    for frame in 8: await physics_frame
    check(field.pilot < 0 and field.focus_point.is_equal_approx(center),
        "leaving the cockpit converted held steering to map panning")
    hold_key(KEY_W, false)
    hold_key(KEY_D, false)
    hold_key(KEY_SPACE, false)
    hold_mouse(MOUSE_BUTTON_LEFT, false)
    hold_key(KEY_D, true)
    for frame in 4: await physics_frame
    hold_key(KEY_D, false)
    check(not field.focus_point.is_equal_approx(center), "fresh map panning was ignored after leaving the cockpit")
    press_key(KEY_P)
    check(field.pilot == driver, "returning to the same driver failed after the handoff")

func check_instruments(field) -> void:
    var driver: int = field.pilot
    press_key(KEY_O)
    check(field.paused and field.options_panel.visible and field.pilot == driver,
        "Options shortcut did not pause and keep the driver")
    await process_frame
    var previous_fov: float = field.camera.fov
    var fov_slider: Rect2 = field.cockpit_fov_slider.get_global_rect()
    click_map(MOUSE_BUTTON_LEFT, fov_slider.position + fov_slider.size * Vector2(.9, .5))
    var wider_fov: float = field.camera.fov
    var fov_config := ConfigFile.new()
    check(wider_fov > previous_fov and fov_config.load(field.settings_path) == OK and
        is_equal_approx(float(fov_config.get_value("cockpit", "fov", 0)), wider_fov),
        "cockpit view angle did not preview or save")
    click_map(MOUSE_BUTTON_LEFT, field.invert_look_button.get_global_rect().get_center())
    var saved := ConfigFile.new()
    check(field.invert_look_button.button_pressed and saved.load(field.settings_path) == OK and
        saved.get_value("cockpit", "invert_vertical", false) == true, "invert free look did not save")
    press_key(KEY_ESCAPE)
    press_key(KEY_F6)
    check(not field.paused and field.pilot == driver and is_equal_approx(field.camera.fov, wider_fov),
        "Options interrupted cockpit control or lost the view angle")
    var initial_heading: float = field.heading
    var inverted_look := InputEventMouseMotion.new()
    inverted_look.button_mask = MOUSE_BUTTON_MASK_RIGHT
    inverted_look.relative = Vector2(30, -120)
    root.push_input(inverted_look, true)
    await physics_frame
    await process_frame
    check((-field.camera.global_basis.z).y < -.2 and field.look_offset.x > 0.0 and
        is_equal_approx(field.heading, initial_heading), "inverting pitch changed yaw or steered the Trike")
    press_key(KEY_O)
    await process_frame
    click_map(MOUSE_BUTTON_LEFT, field.invert_look_button.get_global_rect().get_center())
    check(not field.invert_look_button.button_pressed, "invert free look could not be switched back")
    field.cockpit_fov_slider.value = previous_fov
    DirAccess.remove_absolute(field.settings_path)
    press_key(KEY_ESCAPE)
    press_key(KEY_F6)
    await check_pause(field)
    await check_focus_pause(field)
    press_key(KEY_F6)
    await process_frame
    var return_button: Button = field.mode_button
    check(field.paused and return_button.is_visible_in_tree() and not return_button.disabled,
        "paused cockpit did not offer Return to map")
    click_map(MOUSE_BUTTON_LEFT, return_button.get_global_rect().get_center())
    check(field.paused and field.pilot < 0 and field.selected == driver and not field.instruments.visible,
        "returning to the map resumed the battle or lost the driver selection")
    press_key(KEY_F6)
    press_key(KEY_P)
    check(not field.paused and field.pilot == driver, "could not re-enter the same vehicle")
    for key in [KEY_P, KEY_ESCAPE]:
        press_key(KEY_F6)
        if key == KEY_ESCAPE:
            press_key(KEY_O)
            press_key(KEY_P)
            press_key(KEY_ESCAPE)
            check(field.paused and field.pilot == driver and not field.options_panel.visible,
                "Options did not keep the driver and take the first Escape")
            if field.live:
                press_key(KEY_N)
                check(field.house_menu.visible, "New campaign did not open from the paused cockpit")
                press_key(KEY_P)
                press_key(KEY_ESCAPE)
                check(field.paused and field.pilot == driver and not field.house_menu.visible,
                    "house chooser did not keep the driver and take the first Escape")
        var queued_leaves: int = field.bridge.orders.count("leave") if field.live else 0
        press_key(key)
        check(field.paused and field.pilot < 0 and field.selected == driver,
            "cockpit shortcut did not return to the map while paused")
        check(not field.live or field.bridge.orders.count("leave") == queued_leaves + 1,
            "cockpit shortcut did not queue one native leave order")
        press_key(KEY_P)
        check(field.paused and field.pilot < 0, "paused map accepted possession")
        press_key(KEY_F6)
        press_key(KEY_P)
        check(not field.paused and field.pilot == driver, "resume did not permit possession")
    await check_resume_controls(field)
    await check_pilot_handoff(field)
    await check_trigger_tap(field)
    var actor: Dictionary = field.actors[field.pilot]
    check(actor.max_health > 0 and actor.health > 0 and actor.health <= actor.max_health, "missing vehicle health")
    var initial: float = field.heading
    var turn := InputEventMouseMotion.new()
    var forward: Vector3 = -field.camera.global_basis.z
    var right := InputEventMouseButton.new()
    right.button_index = MOUSE_BUTTON_RIGHT
    right.position = root.get_visible_rect().size / 2
    right.pressed = true
    root.push_input(right, true)
    turn.button_mask = MOUSE_BUTTON_MASK_RIGHT
    turn.relative = Vector2(PI / 2 / field.mouse_turn, -120)
    root.push_input(turn, true)
    for frame in 2: await physics_frame
    var looking: Vector3 = -field.camera.global_basis.z
    check(absf(forward.dot(looking)) < .05 and looking.y > .2 and is_equal_approx(field.heading, initial),
        "looking right and up steered the vehicle or missed the view direction")
    check(not field.crosshair.visible, "off-axis view showed a forward gun sight")
    var side_axis: Vector3 = forward.cross(Vector3.UP).normalized()
    var bearing: String = field.instruments.text.get_slice("     ", 0)
    for sample in [[KEY_Q, -side_axis], [KEY_E, side_axis], [KEY_C, -forward]]:
        hold_key(sample[0], true)
        for frame in 2: await physics_frame
        check((-field.camera.global_basis.z).dot(sample[1]) > .995 and not field.crosshair.visible
            and is_equal_approx(field.heading, initial) and field.instruments.text.begins_with(bearing),
            "keyboard glance turned the vehicle or showed the wrong view")
        hold_key(sample[0], false)
        for frame in 2: await physics_frame
        check(looking.dot(-field.camera.global_basis.z) > .999,
            "releasing the glance did not restore mouse free look")
    right.pressed = false
    root.push_input(right, true)
    for frame in 2: await physics_frame
    check(field.crosshair.visible and forward.dot(-field.camera.global_basis.z) > .999,
        "releasing right mouse did not restore forward sight")
    turn.button_mask = 0
    for sample in [[-PI / 2, "000° N"], [PI / 4, "135° SE"], [-PI, "270° W"]]:
        turn.relative = Vector2(wrapf(float(sample[0]) - field.heading, -PI, PI) / field.mouse_turn, 0)
        root.push_input(turn, true)
        await physics_frame
        await process_frame
        check(field.instruments.visible and field.instruments.text.contains(sample[1]),
            "mouse steering produced the wrong compass reading: %s" % field.instruments.text)
    if actor.max_health > 0:
        var percent := roundi(100.0 * actor.health / actor.max_health)
        check(field.instruments.text.ends_with("Hull %d%%" % percent), "cockpit hull disagrees with the vehicle")
    turn.relative = Vector2(wrapf(initial - field.heading, -PI, PI) / field.mouse_turn, 0)
    root.push_input(turn, true)

func drive_field_harvester(field, target: Vector3) -> void:
    var actor: Dictionary = field.actors[field.pilot]
    var offset: Vector3 = target - actor.body.position
    var turn := InputEventMouseMotion.new()
    turn.relative.x = wrapf(atan2(offset.z, offset.x) - field.heading, -PI, PI) / field.mouse_turn
    root.push_input(turn, true)
    hold_key(KEY_W, true)
    for tick in 600:
        if actor.body.position.distance_to(target) < 1.0: break
        field._physics_process(1.0/60)
        field._process(1.0/60)
    hold_key(KEY_W, false)
    check(actor.body.position.distance_to(target) < 1.0, "could not drive the field Harvester to its destination")

func check_mouse_navigation(field) -> void:
    var point := root.get_visible_rect().size * Vector2(.62, .54)
    var anchor: Vector3 = field.ground_at(point)
    var drag := InputEventMouseMotion.new()
    drag.relative = Vector2(48, -32)
    drag.position = point + drag.relative
    drag.button_mask = MOUSE_BUTTON_MASK_MIDDLE
    var middle := InputEventMouseButton.new()
    middle.button_index = MOUSE_BUTTON_MIDDLE
    middle.pressed = true
    middle.position = point
    root.push_input(middle, true)
    root.push_input(drag, true)
    middle.pressed = false
    middle.position = drag.position
    root.push_input(middle, true)
    check(anchor.distance_to(field.ground_at(drag.position)) < .01, "middle drag lost the grabbed ground")
    anchor = field.ground_at(point)
    var size_before: float = field.view_size
    click_map(MOUSE_BUTTON_WHEEL_UP, point)
    check(field.view_size < size_before, "scroll did not zoom in")
    check(anchor.distance_to(field.ground_at(point)) < .01, "zoom lost the ground under the cursor")
    click_map(MOUSE_BUTTON_WHEEL_DOWN, point)
    check(is_equal_approx(field.view_size, size_before), "scroll did not zoom back out")

func check_navigation(field) -> void:
    var unit: int = field.selected
    var center: Vector3 = field.focus_point
    var zoom: float = field.view_size
    press_key(KEY_SPACE)
    check(field.paused, "Space did not pause the map")
    var wide_view: PackedVector2Array = field.radar.view_ground
    press_key(KEY_PAGEUP)
    check(field.view_size < zoom and field.focus_point.is_equal_approx(center),
        "Page Up did not zoom toward the map center")
    var view: PackedVector2Array = field.radar.view_ground
    check(view.size() == 4 and wide_view.size() == 4 and
        view[0].distance_to(view[2]) < wide_view[0].distance_to(wide_view[2]),
        "radar outline did not shrink when the camera zoomed in")
    var viewport_rect := root.get_visible_rect()
    var top_left: Vector2 = field.camera.unproject_position(Vector3(view[0].x, 0, view[0].y))
    var bottom_right: Vector2 = field.camera.unproject_position(Vector3(view[2].x, 0, view[2].y))
    check(top_left.distance_to(viewport_rect.position) < .1 and bottom_right.distance_to(viewport_rect.end) < .1,
        "radar outline did not match the camera projection (%s to %s, expected %s)" %
            [top_left, bottom_right, viewport_rect])
    press_key(KEY_PAGEDOWN)
    check(is_equal_approx(field.view_size, zoom) and field.selected == unit and field.paused,
        "Page Down did not restore the zoom while paused")
    var clock_before: float = field.sim_time
    check(field.radar.visible, "map did not show the radar")
    if field.live:
        var terrain: Image = field.radar.terrain
        var fog := Color("#232128")
        check((Vector2(terrain.get_size()) * field.TILE).is_equal_approx(field.map_bounds.size),
            "radar terrain dimensions did not match the native map")
        var hidden := false
        var explored := false
        for y in terrain.get_height():
            for x in terrain.get_width():
                if terrain.get_pixel(x, y).is_equal_approx(fog): hidden = true
                else: explored = true
        check(hidden and explored, "native radar did not distinguish explored terrain from fog")
    var area: Rect2 = field.radar.chart()
    var fraction := Vector2(.72, .63)
    var radar_point: Vector2 = field.radar.global_position + area.position + fraction * area.size
    var ground: Vector2 = field.map_bounds.position + fraction * field.map_bounds.size
    press_key(KEY_F1, true)
    press_key(KEY_F)
    click_map(MOUSE_BUTTON_LEFT, radar_point)
    var before_order: Variant = field.bridge.orders.duplicate() if field.live else field.actors[unit].order
    click_map(MOUSE_BUTTON_RIGHT, radar_point)
    check(field.focus_point.is_equal_approx(Vector3(ground.x, 0, ground.y)) and field.following < 0 and
        field.selected == unit and field.paused and field.sim_time == clock_before,
        "radar click did not move only the paused camera and release follow")
    check(before_order == (field.bridge.orders if field.live else field.actors[unit].order),
        "radar issued an order during pause")
    var clipped: Array = field.radar.view_outline(area)
    check(not clipped.is_empty(), "radar missed the current view at the map edge")
    for polygon in clipped:
        for point in polygon:
            check(area.grow(.01).has_point(point), "radar outline extended past the chart")
    var press := InputEventMouseButton.new()
    press.button_index = MOUSE_BUTTON_LEFT
    press.position = field.radar.global_position + area.get_center()
    press.pressed = true
    root.push_input(press, true)
    var drag := InputEventMouseMotion.new()
    drag.button_mask = MOUSE_BUTTON_MASK_LEFT
    drag.position = radar_point
    root.push_input(drag, true)
    check(field.focus_point.is_equal_approx(Vector3(ground.x, 0, ground.y)), "radar did not follow the drag")
    drag = drag.duplicate()
    drag.position = field.radar.global_position + Vector2(area.end.x + 30, area.get_center().y)
    root.push_input(drag, true)
    check(is_equal_approx(field.focus_point.x, field.map_bounds.end.x), "radar drag escaped the map edge")
    press = press.duplicate()
    press.position = drag.position
    press.pressed = false
    root.push_input(press, true)
    drag = drag.duplicate()
    drag.position = radar_point
    drag.button_mask = 0
    root.push_input(drag, true)
    check(is_equal_approx(field.focus_point.x, field.map_bounds.end.x) and field.selected == unit and
        field.paused and field.sim_time == clock_before, "radar drag release moved the map or advanced the battle")
    press_key(KEY_F1)
    var pan := InputEventKey.new()
    pan.physical_keycode = KEY_D
    pan.pressed = true
    Input.parse_input_event(pan)
    Input.flush_buffered_events()
    for frame in 4: await physics_frame
    pan = pan.duplicate()
    pan.pressed = false
    Input.parse_input_event(pan)
    Input.flush_buffered_events()
    check(field.focus_point.distance_to(center) > .01 and field.sim_time == clock_before,
        "paused keyboard pan did not move just the camera")
    center = field.focus_point
    press_key(KEY_F1, true)
    click_map(MOUSE_BUTTON_WHEEL_UP, root.get_visible_rect().size * Vector2(.62, .54))
    var closer: float = field.view_size
    press_key(KEY_F4, true)
    press_key(KEY_F1)
    check(field.focus_point.is_equal_approx(center) and is_equal_approx(field.view_size, zoom),
        "F1 did not restore the saved map position and zoom")
    press_key(KEY_F4)
    check(is_equal_approx(field.view_size, closer) and field.selected == unit,
        "F4 did not recall its own view with the same unit selected")
    press_key(KEY_F1)
    check_mouse_navigation(field)
    var orders_before: Array = field.bridge.orders.duplicate() if field.live else []
    click_map(MOUSE_BUTTON_RIGHT, root.get_visible_rect().size * .5)
    check(field.selected == unit and field.sim_time == clock_before and
        (field.bridge.orders == orders_before if field.live else field.actors[unit].order == null),
        "paused map changed the simulation or accepted an order")
    press_key(KEY_1, true)
    press_key(KEY_F)
    press_key(KEY_ESCAPE)
    check(field.selected < 0 and field.following < 0 and not field.ring.visible and
        not field.selection_label.visible, "Escape did not clear the paused map selection")
    await process_frame
    var before_shortcut: Vector3 = field.focus_point
    check(field.yard_shortcut.is_visible_in_tree() and not field.factory_shortcut.is_visible_in_tree(),
        "empty selection did not offer the available building shortcut")
    click_map(MOUSE_BUTTON_LEFT, field.yard_shortcut.get_global_rect().get_center())
    check(field.selected >= 0 and field.actors[field.selected].kind == ("Const Yard" if field.live else "Refinery") and
        field.focus_point.is_equal_approx(before_shortcut) and field.paused and field.build_menu.visible == field.live and
        not field.builder_shortcuts.visible, "building shortcut did not inspect the base in place while paused")
    if field.live and field.build_menu.get_child_count() > 0:
        await process_frame
        var plan: Button = field.build_menu.get_child(0)
        check(plan.disabled, "paused construction showed an enabled plan")
        click_map(MOUSE_BUTTON_LEFT, plan.get_global_rect().get_center())
        check(field.placing < 0 and field.bridge.orders == orders_before, "paused panel accepted construction")
    press_key(KEY_1)
    check(field.selected == unit, "clearing the selection lost the assigned shortcut")
    press_key(KEY_G)
    check(field.selected != unit and field.paused and field.build_menu.visible == field.live,
        "paused base shortcut did not inspect the base")
    press_key(KEY_1)
    press_key(KEY_HOME)
    check(field.selected == unit and field.focus_point.is_equal_approx(field.actors[unit].body.position),
        "paused unit shortcut and Home did not return to the scout")
    var target: Dictionary = {}
    for actor in field.actors.values():
        if actor.id != unit and field.selectable(actor.id):
            var point: Vector2 = field.camera.unproject_position(actor.body.position)
            if root.get_visible_rect().has_point(point) and field.actor_at(point) == actor.id:
                click_map(MOUSE_BUTTON_LEFT, point)
                if field.selected == actor.id:
                    target = actor
                    break
    check(not target.is_empty() and field.selection_label.visible and field.paused and
        field.sim_time == clock_before, "could not inspect another actor while the map was paused")
    press_key(KEY_1)
    press_key(KEY_SPACE)
    check(not field.paused, "Space did not resume the map")
    var empty_point := root.get_visible_rect().size * Vector2(.8, .76)
    check(field.actor_at(empty_point) < 0, "expected empty terrain for deselection")
    click_map(MOUSE_BUTTON_LEFT, empty_point)
    press_key(KEY_P)
    click_map(MOUSE_BUTTON_RIGHT, empty_point)
    check(field.pilot < 0 and field.selected < 0 and field.mode_button.disabled and
        (field.bridge.orders == orders_before if field.live else field.actors[unit].order == null),
        "empty selection allowed a cockpit or movement order")
    for frame in 10: await physics_frame
    check(field.selected < 0, "simulation update restored a cleared selection")
    press_key(KEY_1)
    field.focus_point = Vector3(10000, 0, -10000)
    field.update_camera()
    check(is_equal_approx(field.focus_point.x, field.map_bounds.end.x) and
        is_equal_approx(field.focus_point.z, field.map_bounds.position.y), "camera escaped the battlefield")
    press_key(KEY_HOME)
    check(field.focus_point.distance_to(field.actors[field.selected].body.position) < .01,
        "Home did not center the selected actor")

func check_shortcuts(field) -> void:
    var scout: int = field.selected
    press_key(KEY_1, true)
    press_key(KEY_F)
    press_key(KEY_B)
    check(field.selected == scout and field.following == scout, "empty producer list interrupted camera tracking")
    press_key(KEY_G)
    var base: Dictionary = field.actors[field.selected]
    check(base.kind == ("Const Yard" if field.live else "Refinery") and base.owned and
        field.following < 0 and field.focus_point.is_equal_approx(base.body.position),
        "G did not leave the followed scout and center its base")
    press_key(KEY_V)
    var first: int = field.selected
    check(field.pilotable(field.actors[first]) and field.focus_point.is_equal_approx(field.actors[first].body.position),
        "V did not center a driveable vehicle from the base")
    if field.live: check(field.actors[first].get("pilotable", false), "native snapshot omitted cockpit eligibility")
    press_key(KEY_V)
    check(field.live or field.selected != first, "V did not advance to another field vehicle")
    press_key(KEY_V, false, true)
    check(field.selected == first, "Shift+V did not return to the first vehicle")
    press_key(KEY_P)
    check(field.pilot == first, "could not drive the vehicle found from the map")
    press_key(KEY_ESCAPE)
    press_key(KEY_1)
    var actor: Dictionary = field.actors[scout]
    var health := roundi(100.0 * actor.health / actor.max_health)
    check(field.selection_label.visible and field.selection_label.text.begins_with(actor.kind) and
        field.selection_label.text.contains("Health %d%%" % health) and field.selection_label.text.ends_with("Shortcut 1"),
        "map selection did not report the unit, health and assigned key")
    press_key(KEY_TAB)
    var other: int = field.selected
    check(other != scout, "Tab did not select the next actor")
    press_key(KEY_0, true)
    press_key(KEY_TAB, false, true)
    check(field.selected == scout, "Shift+Tab did not return to the scout")
    press_key(KEY_0)
    check(field.selected == other, "zero did not recall its own actor")
    press_key(KEY_HOME)
    var before: Vector3 = field.focus_point
    press_key(KEY_1)
    check(field.selected == scout and field.focus_point == before, "recall changed the camera")
    press_key(KEY_1)
    check(field.focus_point.is_equal_approx(field.actors[scout].body.position), "second recall did not center")
    press_key(KEY_P)
    press_key(KEY_G)
    press_key(KEY_0)
    check(not field.selection_label.visible, "map details obscured the cockpit instruments")
    check(field.pilot == scout and field.selected == scout, "map shortcut changed the driver")
    press_key(KEY_ESCAPE)

func start_follow(field, actor: Dictionary) -> void:
    click_map(MOUSE_BUTTON_LEFT, field.camera.unproject_position(actor.body.position), false, true)
    check(field.following == actor.id and field.selected == actor.id, "double-click did not follow the unit")
    var center: Vector3 = field.focus_point
    press_key(KEY_F)
    check(field.following < 0 and field.focus_point.is_equal_approx(center) and field.selected == actor.id,
        "releasing follow moved the camera or lost the selection")
    press_key(KEY_F)
    check(field.following == actor.id and field.focus_point.is_equal_approx(actor.body.position),
        "F did not follow the selected unit")
    var point := root.get_visible_rect().size * Vector2(.62, .54)
    var size_before: float = field.view_size
    click_map(MOUSE_BUTTON_WHEEL_UP, point)
    check(field.view_size < size_before and field.focus_point.is_equal_approx(actor.body.position),
        "zoom lost the followed unit")
    click_map(MOUSE_BUTTON_WHEEL_DOWN, point)

func check_follow_and_pan(field, actor: Dictionary) -> void:
    check(field.focus_point.is_equal_approx(actor.body.position), "moving unit left the camera center")
    var pan := InputEventKey.new()
    pan.physical_keycode = KEY_D
    pan.pressed = true
    Input.parse_input_event(pan)
    Input.flush_buffered_events()
    for frame in 3: await physics_frame
    var fixed_point: Vector3 = field.focus_point
    var before: Vector2 = field.camera.unproject_position(fixed_point)
    for frame in 4: await physics_frame
    pan.pressed = false
    Input.parse_input_event(pan)
    Input.flush_buffered_events()
    await physics_frame
    check(field.following < 0 and field.focus_point.distance_to(actor.body.position) > .1,
        "keyboard pan did not release the camera")
    var delta: Vector2 = field.camera.unproject_position(fixed_point) - before
    check(delta.x < -1 and absf(delta.y) < .1, "right pan drifted vertically in the angled view")
    press_key(KEY_HOME)

func await_feedback(field, expected: String) -> void:
    var deadline := Time.get_ticks_msec() + 3000
    while field.status.text != expected and Time.get_ticks_msec() < deadline:
        await process_frame
    check(field.status.text == expected, "Expected '%s', got '%s'" % [expected, field.status.text])

func radar_point_at(field, ground: Vector3) -> Vector2:
    var area: Rect2 = field.radar.chart()
    var fraction: Vector2 = (Vector2(ground.x, ground.z) - field.map_bounds.position) / field.map_bounds.size
    return field.radar.global_position + area.position + fraction * area.size

func drag_selection_box(field, area: Rect2, shift := false) -> void:
    var down := InputEventMouseButton.new()
    down.button_index = MOUSE_BUTTON_LEFT
    down.position = area.end
    down.pressed = true
    down.shift_pressed = shift
    root.push_input(down, true)
    var motion := InputEventMouseMotion.new()
    motion.button_mask = MOUSE_BUTTON_MASK_LEFT
    motion.position = area.position
    motion.relative = area.position - area.end
    root.push_input(motion, true)
    check(field.selection_box.visible, "drag did not display a selection box")
    var up := InputEventMouseButton.new()
    up.button_index = MOUSE_BUTTON_LEFT
    up.position = area.position
    up.shift_pressed = shift
    root.push_input(up, true)

func check_type_selection(field) -> void:
    var troops: Array = field.actors.values().filter(func(a): return a.owned and a.commandable)
    var matches := troops.filter(func(a): return a.kind == "Trike")
    var others := troops.filter(func(a): return a.kind != "Trike")
    check(matches.size() >= 2 and not others.is_empty(), "type selection needs two Trikes and a different unit")
    if matches.size() < 2 or others.is_empty(): return
    var first: Dictionary = matches.front()
    var other: Dictionary = others.front()
    field.release_follow()
    var old_view: float = field.view_size
    field.view_size = 46.0
    field.focus_point = (first.body.position + other.body.position) * .5
    field.update_camera()
    var trike_point: Vector2 = field.camera.unproject_position(first.body.position + Vector3.UP * first.size * .22)
    var other_point: Vector2 = field.camera.unproject_position(other.body.position + Vector3.UP * other.size * .22)
    click_map(MOUSE_BUTTON_LEFT, trike_point, true)
    check(field.group_selection.size() == matches.size() and field.following < 0 and
        matches.all(func(a): return a.id in field.group_selection),
        "Ctrl-click did not select the visible Trikes exclusively")
    click_map(MOUSE_BUTTON_LEFT, other_point)
    check(field.selected == other.id and field.group_selection.is_empty(),
        "plain click did not return to a single selection")
    click_map(MOUSE_BUTTON_LEFT, trike_point, true, false, true)
    check(field.group_selection.size() == matches.size() + 1 and other.id in field.group_selection and
        matches.all(func(a): return a.id in field.group_selection),
        "Ctrl+Shift-click did not add the visible Trikes")
    if not field.live:
        var second: Dictionary = matches[1]
        var direction: Vector3 = (second.body.position - first.body.position).normalized()
        field.view_size = 12.0
        field.focus_point = first.body.position - direction * 8.0
        field.update_camera()
        trike_point = field.camera.unproject_position(first.body.position + Vector3.UP * first.size * .22)
        check(not root.get_visible_rect().has_point(field.camera.unproject_position(second.body.position)),
            "tight camera view did not put the second Trike off screen")
        click_map(MOUSE_BUTTON_LEFT, trike_point, true)
        check(field.selected == first.id and field.group_selection.is_empty(),
            "Ctrl-click included a Trike outside the map view")
    press_key(KEY_ESCAPE)
    field.view_size = old_view
    field.update_camera()

func check_group_orders(field) -> void:
    var troops: Array = field.actors.values().filter(func(a): return a.owned and a.commandable)
    check(troops.size() >= 2, "scenario needs two owned units to test box selection")
    if troops.size() < 2: return
    var first: Dictionary = troops[0]
    var second: Dictionary = troops[1]
    field.release_follow()
    field.focus_point = (first.body.position + second.body.position) * .5
    field.update_camera()
    var area := Rect2(field.camera.unproject_position(first.body.position), Vector2.ZERO)
    area = area.expand(field.camera.unproject_position(second.body.position)).grow(7)
    drag_selection_box(field, area)
    var group: Array = field.group_selection.duplicate()
    check(first.id in group and second.id in group and not field.selection_box.visible,
        "drag from bottom right did not select both units")
    check(group.size() == field.group_rings.size() and field.radar.group_selected == group and
        field.selection_label.text.contains("units selected"), "selected units were not marked")
    if group.size() < 2: return
    for id in group:
        check(field.actors[id].commandable and field.actors[id].owned, "box included a building or enemy")
    var second_point: Vector2 = field.camera.unproject_position(second.body.position + Vector3.UP * second.size * .22)
    click_map(MOUSE_BUTTON_LEFT, second_point, false, false, true)
    check(second.id not in field.order_selection() and first.id in field.order_selection(),
        "Shift-click did not remove the chosen unit")
    click_map(MOUSE_BUTTON_LEFT, second_point, false, false, true)
    check(second.id in field.group_selection and first.id in field.group_selection,
        "Shift-click did not put the unit back")
    click_map(MOUSE_BUTTON_LEFT, second_point, false, false, true)
    var second_ground: Vector2 = field.camera.unproject_position(second.body.position)
    drag_selection_box(field, Rect2(second_ground, Vector2.ZERO).grow(6), true)
    check(second.id in field.group_selection and first.id in field.group_selection,
        "Shift-drag did not add to the existing selection")
    group = field.group_selection.duplicate()
    press_key(KEY_4, true)
    check(field.selection_label.text.ends_with("Shortcut 4"), "group did not display its shortcut")
    click_map(MOUSE_BUTTON_LEFT, second_point, false, false, true)
    check(second.id not in field.order_selection() and not field.selection_label.text.ends_with("Shortcut 4"),
        "changing the selection did not clear the group shortcut label")
    press_key(KEY_F6)
    press_key(KEY_ESCAPE)
    click_map(MOUSE_BUTTON_LEFT, radar_point_at(field, field.focus_point + Vector3(2, 0, 2)))
    var inspected: Vector3 = field.focus_point
    press_key(KEY_4)
    check(field.paused and field.group_selection == group and field.focus_point.is_equal_approx(inspected) and
        field.selection_label.text.ends_with("Shortcut 4"), "shortcut did not recall the group in place while paused")
    var center := Vector3.ZERO
    for id in group:
        center += field.actors[id].body.position
    press_key(KEY_4)
    check(field.focus_point.is_equal_approx(center / group.size()), "second press did not center the group")
    click_map(MOUSE_BUTTON_LEFT, radar_point_at(field, inspected))
    press_key(KEY_HOME)
    check(field.focus_point.is_equal_approx(center / group.size()), "Home did not center the group")
    press_key(KEY_F6)
    press_key(KEY_P)
    check(field.pilot < 0 and field.group_selection == group, "group possess chose a driver")
    var start_first: Vector3 = first.body.position
    var start_second: Vector3 = second.body.position
    var destination: Vector3 = field.focus_point + Vector3(6, 0, 5)
    if field.live:
        destination.x = clampf(destination.x, field.map_bounds.position.x + 1, field.map_bounds.end.x - 1)
        destination.z = clampf(destination.z, field.map_bounds.position.y + 1, field.map_bounds.end.y - 1)
    click_map(MOUSE_BUTTON_RIGHT, field.camera.unproject_position(destination))
    if field.live:
        await await_feedback(field, "Group Move Accepted")
        var deadline := Time.get_ticks_msec() + 6500
        while (first.body.position.distance_to(start_first) < .1 or second.body.position.distance_to(start_second) < .1) and Time.get_ticks_msec() < deadline:
            await physics_frame
        check(first.body.position.distance_to(start_first) >= .1 and second.body.position.distance_to(start_second) >= .1,
            "two selected native units did not move")
    else:
        check(first.order != null and second.order != null and first.order != second.order,
            "group move did not give both field units distinct destinations")
    if field.live:
        click_map(MOUSE_BUTTON_RIGHT, radar_point_at(field, destination))
        check(field.bridge.has_pending_order("move_group"), "radar did not send the group move")
    press_key(KEY_X)
    if field.live:
        for id in group: check(field.bridge.has_pending_order("stop %d" % id), "group stop missed unit %d" % id)
        await await_feedback(field, "Stop Accepted")
    else:
        for id in group: check(field.actors[id].stopped, "group stop missed field unit %d" % id)
    press_key(KEY_ESCAPE)
    check(field.group_selection.is_empty() and field.group_rings.is_empty(), "Escape did not clear the group")

func check_map_orders(field) -> void:
    var soldier: Dictionary = {}
    var enemy: Dictionary = {}
    for actor in field.actors.values():
        if actor.kind == "Soldier" and actor.owned: soldier = actor
        if actor.hostile: enemy = actor
        if actor.kind == "Const Yard": check(not actor.commandable, "a building received unit orders")
    check(not soldier.is_empty() and not enemy.is_empty(), "mission lacks troops for map orders")
    if soldier.is_empty() or enemy.is_empty(): return
    field.focus_point = soldier.body.position
    field.update_camera()
    click_map(MOUSE_BUTTON_LEFT, field.camera.unproject_position(soldier.body.position))
    check(field.selected == soldier.id and not field.mode_button.disabled, "selected infantry cannot enter its cockpit")
    if field.selected != soldier.id: return
    press_key(KEY_P)
    check(field.pilot == soldier.id, "P did not take control of selected infantry")
    if field.pilot == soldier.id:
        var yard: Dictionary = field.actors.values().filter(func(a): return a.kind == "Const Yard")[0]
        check(yard.get("cockpit_mesh", false) and yard.visual.visible and not yard.sprite.visible,
            "cockpit did not display the construction yard's solid Mentat silhouette")
        var skin: Texture2D = yard.visual.material_override.albedo_texture
        check(skin != null and skin.get_width() > 40 and skin.get_image().has_mipmaps(),
            "construction yard did not load its full-resolution Mentat skin")
        var surface: Array = yard.visual.mesh.surface_get_arrays(0)
        var uv: PackedVector2Array = surface[Mesh.ARRAY_TEX_UV]
        check(uv.size() == surface[Mesh.ARRAY_VERTEX].size() and not uv.is_empty() and uv.count(uv[0]) < uv.size(),
            "Mentat skin is missing projected texture coordinates")
        await check_trigger_tap(field)
        press_key(KEY_ESCAPE)
    start_follow(field, soldier)
    var start: Vector3 = soldier.body.position
    click_map(MOUSE_BUTTON_RIGHT, radar_point_at(field, start + Vector3(4, 0, 0)))
    await await_feedback(field, "Move Accepted")
    var deadline := Time.get_ticks_msec() + 5000
    while soldier.body.position.distance_to(start) < .1 and Time.get_ticks_msec() < deadline:
        await physics_frame
    check(soldier.body.position.distance_to(start) >= .1, "native infantry did not move after a radar order")
    await check_follow_and_pan(field, soldier)
    click_map(MOUSE_BUTTON_RIGHT, field.camera.unproject_position(start + Vector3(3,0,0)), true)
    await await_feedback(field, "Attack Ground Accepted")
    field.focus_point = enemy.body.position
    field.update_camera()
    click_map(MOUSE_BUTTON_RIGHT, field.camera.unproject_position(enemy.body.position))
    await await_feedback(field, "Attack Accepted")
    click_map(MOUSE_BUTTON_RIGHT, radar_point_at(field, enemy.body.position), true)
    await await_feedback(field, "Attack Ground Accepted")
    click_map(MOUSE_BUTTON_RIGHT, radar_point_at(field, enemy.body.position))
    check(field.bridge.orders.has("attack %d %d" % [soldier.id, enemy.id]),
        "radar ignored the visible enemy marker")
    await await_feedback(field, "Attack Accepted")
    var stop := InputEventKey.new()
    stop.keycode = KEY_X
    stop.pressed = true
    root.push_input(stop, true)
    stop.pressed = false
    root.push_input(stop, true)
    await await_feedback(field, "Stop Accepted")

func check_refinery_selection(field) -> void:
    for actor in field.actors.values():
        if actor.owned and actor.kind == "Refinery":
            var point: Vector2 = field.camera.unproject_position(actor.body.position)
            click_map(MOUSE_BUTTON_LEFT, point)
            check(field.selected == actor.id and field.selection_label.text.begins_with("Refinery") and
                field.selection_label.text.contains("Health ") and field.mode_button.disabled and
                not field.build_menu.visible, "click did not inspect the refinery")
            press_key(KEY_8, true)
            press_key(KEY_TAB)
            check(field.selected != actor.id, "Tab stayed on the refinery")
            press_key(KEY_8)
            check(field.selected == actor.id, "shortcut did not return to the refinery")
            press_key(KEY_P)
            check(field.pilot < 0, "refinery accepted cockpit controls")
            return
    check(false, "missing refinery for map selection")

func expect_build_preview(field, point: Vector2, color: Color) -> void:
    var motion := InputEventMouseMotion.new()
    motion.position = point
    root.push_input(motion, true)
    var deadline := Time.get_ticks_msec() + 2500
    while not field.footprint.material_override.albedo_color.is_equal_approx(color) and Time.get_ticks_msec() < deadline:
        await process_frame
    check(field.footprint.material_override.albedo_color.is_equal_approx(color),
        "engine did not color the footprint for the hovered site")

func check_refinery_mission(field, build_tile := Vector2i(26, 23)) -> void:
    var yard: Dictionary = {}
    for actor in field.actors.values():
        if not actor.plans.is_empty(): yard = actor
    check(not yard.is_empty(), "mission lacks a construction yard")
    if yard.is_empty(): return
    press_key(KEY_G)
    check(field.selected == yard.id and field.build_menu.visible, "G did not open the yard build menu")
    var previous_zoom: float = field.view_size
    field.view_size = 12
    field.update_camera()
    for side in [-1, 1]:
        var corner: Vector3 = yard.body.position + Vector3(side * .45 * yard.building_size.x, 0, .45 * yard.building_size.y)
        var point: Vector2 = field.camera.unproject_position(corner)
        var center: Vector2 = field.camera.unproject_position(yard.body.position + Vector3.UP * yard.size * .22)
        check(point.distance_to(center) > 36, "corner test stayed inside the center hit radius")
        check(field.actor_at(point) == yard.id, "zoomed yard corner missed the native footprint")
        click_map(MOUSE_BUTTON_LEFT, point)
    field.view_size = previous_zoom
    field.update_camera()
    await process_frame
    check(field.selected == yard.id and field.build_menu.visible, "selecting the yard did not show its plans")
    if not field.build_menu.visible: return
    check(field.selection_label.visible and field.selection_label.text.begins_with(yard.kind) and
        field.selection_label.text.contains("Health "), "yard displayed the wrong selection details")
    var panel_bounds: Rect2 = field.build_panel.get_global_rect()
    check(field.build_panel.visible and panel_bounds.position.x > root.get_visible_rect().size.x * .5
        and panel_bounds.end.x <= root.get_visible_rect().size.x, "construction panel is not docked on screen")
    click_map(MOUSE_BUTTON_LEFT, field.build_title.get_global_rect().get_center())
    check(field.selected == yard.id, "clicking the construction panel changed the map selection")
    var build: Button = field.build_menu.get_child(0)
    check(build.text.contains("Refinery") and not build.disabled, "refinery plan unavailable")
    var funds: int = field.credits
    var button_point := build.get_global_rect().get_center()
    click_map(MOUSE_BUTTON_LEFT, button_point)
    check(field.placing == 0, "build button did not enter placement")
    await process_frame
    for control in [field.build_panel, field.radar]:
        var hover := InputEventMouseMotion.new()
        hover.position = control.get_global_rect().get_center()
        root.push_input(hover, true)
        for tick in 4: await physics_frame
        check(field.placing == 0 and not field.footprint.visible,
            "placement footprint showed through a map control")
    var occupied: Vector2 = field.camera.unproject_position(yard.body.position)
    var pending_before_pause: Array = field.bridge.orders.duplicate()
    press_key(KEY_F6)
    await process_frame
    check(field.cancel_build_button.is_visible_in_tree() and field.cancel_build_button.disabled,
        "paused placement did not show its disabled cancel button")
    click_map(MOUSE_BUTTON_LEFT, field.cancel_build_button.get_global_rect().get_center())
    press_key(KEY_F2, true)
    check_mouse_navigation(field)
    press_key(KEY_F2)
    click_map(MOUSE_BUTTON_LEFT, occupied)
    check(field.paused and field.placing == 0 and field.bridge.orders == pending_before_pause, "pause submitted the building")
    press_key(KEY_F6)
    check(field.placing == 0 and field.footprint.visible, "resume lost the building footprint")
    await process_frame
    check(field.cancel_build_button.is_visible_in_tree(), "placement did not offer a cancel button")
    click_map(MOUSE_BUTTON_LEFT, field.cancel_build_button.get_global_rect().get_center())
    check(field.placing < 0 and field.credits == funds and field.bridge.orders == pending_before_pause,
        "cancel button submitted a building order")
    await process_frame
    click_map(MOUSE_BUTTON_LEFT, button_point)
    await expect_build_preview(field, occupied, field.PREVIEW_BLOCKED)
    var orders_before_build: int = field.bridge.orders.size()
    click_map(MOUSE_BUTTON_LEFT, occupied)
    click_map(MOUSE_BUTTON_LEFT, occupied)
    check(field.placement_pending and field.bridge.orders.size() == orders_before_build + 1,
        "two clicks submitted more than one build")
    await await_feedback(field, "Cannot build there. Check rock, space and credits.")
    check(field.credits == funds and field.placing == 0 and field.footprint.visible,
        "rejected site charged the player or cleared the selected plan")
    var site: Vector3 = Vector3(build_tile.x + .5, 0, build_tile.y + .5) * field.TILE - field.live_origin
    var unit: int = field.selected
    var center: Vector3 = field.focus_point
    var zoom: float = field.view_size
    press_key(KEY_F1, true)
    click_map(MOUSE_BUTTON_WHEEL_UP, root.get_visible_rect().size * Vector2(.62, .54))
    var closer: float = field.view_size
    press_key(KEY_F4, true)
    press_key(KEY_F1)
    check(field.focus_point.is_equal_approx(center) and is_equal_approx(field.view_size, zoom),
        "F1 did not restore the saved map position and zoom")
    press_key(KEY_F4)
    check(is_equal_approx(field.view_size, closer) and field.selected == unit,
        "F4 did not recall its own view with the same unit selected")
    press_key(KEY_F1)
    check_mouse_navigation(field)
    check(field.placing == 0 and field.credits == funds and field.footprint.visible, "navigation lost the refinery plan")
    var site_point: Vector2 = field.camera.unproject_position(site)
    await expect_build_preview(field, site_point, field.PREVIEW_VALID)
    check(field.credits == funds and field.bridge.orders.is_empty(), "hover preview placed a building")
    click_map(MOUSE_BUTTON_LEFT, site_point)
    await await_feedback(field, "Build Accepted")
    check(field.placing < 0 and not field.placement_pending and not field.footprint.visible,
        "accepted build left the footprint active")
    check(field.credits == funds - int(yard.plans[0].cost), "incorrect construction charge")
    check_refinery_selection(field)
    var harvester_actors: Array = []
    var spawn_deadline := Time.get_ticks_msec() + 4500
    while harvester_actors.is_empty() and Time.get_ticks_msec() < spawn_deadline:
        await process_frame
        harvester_actors = field.actors.values().filter(func(a): return a.owned and a.kind == "Harvester")
    if not harvester_actors.is_empty():
        var hauler: Dictionary = harvester_actors[0]
        field.focus_point = hauler.body.position
        field.update_camera()
        click_map(MOUSE_BUTTON_LEFT, field.camera.unproject_position(hauler.body.position))
        check(field.selected == hauler.id and
            field.selection_label.text.contains("Cargo %d / %d" % [hauler.cargo, hauler.cargo_capacity]) and
            field.hint.text.contains("your refinery to unload"),
            "selected native Harvester did not show its cargo and order controls")
    var harvester := not harvester_actors.is_empty()
    # Advance the native simulation in ordinary ticks without waiting for real-time pacing.
    field.set_physics_process(false)
    var advanced := 0
    var deadline := Time.get_ticks_msec() + 90000
    while field.mission_result == "Ongoing" and Time.get_ticks_msec() < deadline:
        var slice := Time.get_ticks_msec() + 15
        while field.mission_result == "Ongoing" and Time.get_ticks_msec() < slice:
            if not field.bridge.connected_to_battle: break
            if field.bridge.waiting:
                OS.delay_usec(250)
                field.bridge._process(0)
            else:
                field.bridge.step(.1, 0, 0, false)
                advanced += 1
        if not harvester:
            harvester = field.actors.values().any(func(a): return a.owned and a.kind == "Harvester")
        await process_frame
    check(harvester, "refinery failed to deploy its harvester")
    check(field.mission_result == "Victory" and field.status.text == "Victory",
        "spice delivery did not finish the native mission after %d ticks: %s" % [advanced,field.economy.text])
    check(not field.build_menu.visible and field.mode_button.text == "Replay mission", "missing replay action")

func check_production(field) -> void:
    var yard: Dictionary = {}
    for actor in field.actors.values():
        if actor.owned and actor.kind == "Const Yard": yard = actor
    check(not yard.is_empty(), "mission 2 has no yard")
    if yard.is_empty(): return
    field.focus_point = yard.body.position
    field.update_camera()
    click_map(MOUSE_BUTTON_LEFT, field.camera.unproject_position(yard.body.position))
    await process_frame
    check(field.selected == yard.id and field.build_menu.get_child_count() >= 2, "missing barracks plan")
    if field.build_menu.get_child_count() < 2: return
    var plan: Button = field.build_menu.get_child(1)
    check(plan.text.contains("Barracks"), "wrong mission 2 construction plan")
    click_map(MOUSE_BUTTON_LEFT, plan.get_global_rect().get_center())
    var site: Vector3 = Vector3(44.5, 0, 21.5) * field.TILE - field.live_origin
    click_map(MOUSE_BUTTON_LEFT, field.camera.unproject_position(site))
    await await_feedback(field, "Build Accepted")
    var barracks: Dictionary = {}
    for actor in field.actors.values():
        if actor.owned and actor.kind == "Barracks": barracks = actor
    check(not barracks.is_empty(), "new barracks missing")
    if barracks.is_empty(): return
    await process_frame
    click_map(MOUSE_BUTTON_LEFT, field.build_menu.get_child(1).get_global_rect().get_center())
    var second_site := Vector2.INF
    for offset in [Vector2i(0, 2), Vector2i(2, 0), Vector2i(-2, 0), Vector2i(0, -2),
            Vector2i(2, 2), Vector2i(-2, 2), Vector2i(2, -2), Vector2i(-2, -2)]:
        var point: Vector2 = field.camera.unproject_position(site + Vector3(offset.x, 0, offset.y) * field.TILE)
        var motion := InputEventMouseMotion.new()
        motion.position = point
        root.push_input(motion, true)
        var tile: Vector2i = field.tile_at(point)
        var deadline := Time.get_ticks_msec() + 1000
        while Time.get_ticks_msec() < deadline:
            var preview: Array = field.build_preview
            if preview.size() == 5 and preview[2] == tile.x and preview[3] == tile.y:
                if bool(preview[4]): second_site = point
                break
            await process_frame
        if second_site != Vector2.INF: break
    check(second_site != Vector2.INF, "no valid site for a second barracks")
    if second_site == Vector2.INF: return
    click_map(MOUSE_BUTTON_LEFT, second_site)
    var build_deadline := Time.get_ticks_msec() + 3000
    while field.placement_pending and Time.get_ticks_msec() < build_deadline:
        await process_frame
    await await_feedback(field, "Build Accepted")
    check(field.actors.values().filter(func(a): return a.owned and a.kind == "Barracks").size() == 2,
        "second barracks did not deploy")
    press_key(KEY_ESCAPE)
    await process_frame
    var before_factory: Vector3 = field.focus_point
    check(field.factory_shortcut.is_visible_in_tree(), "empty selection did not offer the new factory")
    click_map(MOUSE_BUTTON_LEFT, field.factory_shortcut.get_global_rect().get_center())
    check(field.selected == barracks.id and field.build_menu.visible and field.focus_point.is_equal_approx(before_factory),
        "factory shortcut did not open the production panel in place")
    await process_frame
    var stale_click := InputEventMouseButton.new()
    var old_button: Button = field.build_menu.get_child(0)
    var pressed := [false]
    old_button.button_down.connect(func(): pressed[0] = true, CONNECT_ONE_SHOT)
    stale_click.button_index = MOUSE_BUTTON_LEFT
    stale_click.position = old_button.get_global_rect().get_center()
    stale_click.pressed = true
    var prior_orders: Array = field.bridge.orders.duplicate()
    root.push_input(stale_click, true)
    check(pressed[0], "mouse press did not reach the original factory button")
    press_key(KEY_B)
    var other_id: int = field.selected
    check(other_id != barracks.id and field.focus_point.is_equal_approx(field.actors[other_id].body.position),
        "B did not center the second barracks")
    stale_click = stale_click.duplicate()
    stale_click.pressed = false
    root.push_input(stale_click, true)
    check(field.bridge.orders == prior_orders, "release ordered infantry from a different barracks")
    press_key(KEY_B)
    await process_frame
    check(field.selected == barracks.id and field.build_menu.visible, "barracks did not offer production")
    if field.selected != barracks.id or not field.build_menu.visible: return
    var button: Button = field.build_menu.get_child(0)
    check(button.text == "Produce Infantry (100 cr)" and not button.disabled, "wrong infantry recipe")
    var funds: int = field.credits
    var previous: Array = field.actors.keys()
    var original_button: WeakRef = weakref(button)
    var produce_point := button.get_global_rect().get_center()
    click_map(MOUSE_BUTTON_LEFT, produce_point)
    click_map(MOUSE_BUTTON_LEFT, produce_point)
    var command := "produce %d 0" % barracks.id
    check(field.bridge.orders.count(command) == 1 and button.disabled,
        "double-click submitted duplicate production or left the button enabled")
    check(field.production_status.is_visible_in_tree() and field.production_status.text == "Waiting to start training…",
        "production panel did not show the queued request")
    var send_deadline := Time.get_ticks_msec() + 2000
    while field.bridge.orders.has(command) and not failed and Time.get_ticks_msec() < send_deadline:
        await physics_frame
    if field.bridge.waiting and barracks.queued.is_empty():
        check(field.bridge.has_pending_order("produce %d" % barracks.id) and button.disabled,
            "sent production reopened its button before the snapshot")
    await await_feedback(field, "Produce Accepted")
    check(original_button.get_ref() == field.build_menu.get_child(0),
        "production availability rebuilt the panel")
    check(field.credits == funds - 100 and field.build_menu.get_child(0).disabled and
        field.production_status.visible and field.production_status.text.begins_with("Producing Infantry"),
        "queued infantry did not reserve its cost and barracks")
    var deadline := Time.get_ticks_msec() + 2000
    while barracks.production_percent < 20 and Time.get_ticks_msec() < deadline:
        await process_frame
    check(barracks.production_percent >= 20 and
        field.production_status.text.ends_with("%d%%" % barracks.production_percent),
        "sidebar did not show the native production progress")
    press_key(KEY_F6)
    deadline = Time.get_ticks_msec() + 2000
    while field.bridge.waiting and Time.get_ticks_msec() < deadline:
        await process_frame
    var paused_percent: int = barracks.production_percent
    var paused_orders: Array = field.bridge.orders.duplicate()
    check(field.production_status.is_visible_in_tree() and field.cancel_training_button.is_visible_in_tree() and
        field.cancel_training_button.disabled, "paused production status or disabled cancel button is missing")
    click_map(MOUSE_BUTTON_LEFT, field.cancel_training_button.get_global_rect().get_center())
    for frame in 8: await physics_frame
    check(field.paused and barracks.production_percent == paused_percent and field.bridge.orders == paused_orders,
        "production advanced or accepted cancellation during pause")
    press_key(KEY_F6)
    await process_frame
    check(field.cancel_training_button.is_visible_in_tree(), "queued infantry did not offer cancellation")
    var cancel_point: Vector2 = field.cancel_training_button.get_global_rect().get_center()
    click_map(MOUSE_BUTTON_LEFT, cancel_point)
    click_map(MOUSE_BUTTON_LEFT, cancel_point)
    check(field.bridge.orders.count("cancel_training %d" % barracks.id) == 1,
        "double-click submitted more than one cancellation")
    check(field.production_status.is_visible_in_tree() and field.production_status.text == "Waiting to cancel training…",
        "production panel did not show the queued cancellation")
    await await_feedback(field, "Training Cancelled")
    check(field.credits == funds and barracks.queued.is_empty() and
        not field.production_status.visible and not field.cancel_training_button.visible and not button.disabled,
        "cancel did not refund credits or reopen the original production button")
    click_map(MOUSE_BUTTON_LEFT, button.get_global_rect().get_center())
    await await_feedback(field, "Produce Accepted")
    check(field.credits == funds - 100, "reordered infantry did not reserve the same price")
    deadline = Time.get_ticks_msec() + 10000
    while Time.get_ticks_msec() < deadline:
        for actor in field.actors.values():
            if actor.id in previous or not actor.owned or actor.kind != "Infantry": continue
            check(original_button.get_ref() == field.build_menu.get_child(0) and
                not field.build_menu.get_child(0).disabled and not field.production_status.visible,
                "original production button failed to reopen or kept stale progress")
            click_map(MOUSE_BUTTON_LEFT, field.camera.unproject_position(actor.body.position))
            check(field.selected == actor.id, "new infantry could not be selected")
            press_key(KEY_X)
            await await_feedback(field, "Stop Accepted")
            return
        await process_frame
    check(false, "native barracks did not deploy the ordered infantry")

func await_new_field(previous_field: WeakRef):
    var deadline := Time.get_ticks_msec() + 18000
    while Time.get_ticks_msec() < deadline:
        if current_scene != null and previous_field.get_ref() == null and current_scene.selected >= 0:
            return current_scene
        await process_frame
    check(false, "new battlefield did not load")
    return null

func check_house_campaign(field) -> void:
    var ordos: bool = field.house == "ordos"
    var vehicle := "Raider Trike" if ordos else "Quad"
    var region := 15 if ordos else 1
    var scouts: Array = field.actors.values().filter(func(a): return a.owned and a.kind == vehicle)
    check(not scouts.is_empty(), "missing starting vehicle for " + field.house)
    if scouts.is_empty(): return
    var house_name: String = field.house.capitalize()
    field.focus_point = scouts[0].body.position
    field.update_camera()
    click_map(MOUSE_BUTTON_LEFT, field.camera.unproject_position(scouts[0].body.position))
    check(field.selected == scouts[0].id, "could not select the house vehicle")
    press_key(KEY_P)
    check(field.pilot == scouts[0].id, "could not pilot the " + vehicle)
    if field.pilot >= 0:
        await check_trigger_tap(field)
        press_key(KEY_ESCAPE)
    press_key(KEY_X)
    await await_feedback(field, "Stop Accepted")
    await check_refinery_mission(field, Vector2i(30, 38) if ordos else Vector2i(28, 27))
    check(field.region_menu.get_child_count() > 0, "no regions offered to " + house_name)
    if field.region_menu.get_child_count() == 0: return
    var button: Button = field.region_menu.get_child(0)
    check(button.text == "1   Advance to region %d" % region, "wrong region for " + house_name)
    var previous: WeakRef = weakref(field)
    click_map(MOUSE_BUTTON_LEFT, button.get_global_rect().get_center())
    field = await await_new_field(previous)
    if field != null:
        check(field.title.text == "%s  •  Mission 2" % house_name and field.credits == 1200,
            "region choice lost the campaign house or mission")
        press_key(KEY_X)
        await await_feedback(field, "Stop Accepted")

func change_house_from_pause(field, house: String):
    var original: int = field.selected
    press_key(KEY_F6)
    await process_frame
    click_map(MOUSE_BUTTON_LEFT, field.campaign_button.get_global_rect().get_center())
    check(field.house_menu.visible and field.paused, "new campaign did not open the paused house chooser")
    press_key(KEY_ESCAPE)
    check(not field.house_menu.visible and field.paused and field.selected == original,
        "Escape did not close the chooser while preserving the mission and selection")
    press_key(KEY_N)
    check(field.house_menu.visible, "N did not open the paused house chooser")
    press_key(KEY_F6)
    check(not field.house_menu.visible and not field.paused and field.selected == original,
        "resuming from house selection disturbed the mission")
    press_key(KEY_N)
    check(not field.house_menu.visible, "N opened a house chooser during active play")
    press_key(KEY_F6)
    press_key(KEY_N)
    var previous: WeakRef = weakref(field)
    var index: int = field.CAMPAIGN_HOUSES.find(house)
    press_key(KEY_1 + index, true)
    check(current_scene == field and field.house_menu.visible, "modified digit started a campaign")
    press_key(KEY_1 + index)
    var next = await await_new_field(previous)
    if next != null:
        check(next.house == house and next.scenario == 1 and next.mission == 1 and not next.paused,
            "keyboard did not start the selected campaign at mission one")
    return next

func check_saved_campaign(field):
    var saved_scenario: int = field.scenario
    press_key(KEY_F6)
    await process_frame
    check(field.paused and field.save_button.is_visible_in_tree(), "pause did not offer mission checkpoint")
    click_map(MOUSE_BUTTON_LEFT, field.save_button.get_global_rect().get_center())
    await await_feedback(field, "Mission start saved")
    check(field.paused and field.load_button.text == "Load Atreides mission 2", "wrong saved mission")
    press_key(KEY_F6)
    field = await change_house_from_pause(field, "ordos")
    if field == null: return null
    press_key(KEY_F6)
    await process_frame
    check(field.load_button.is_visible_in_tree() and field.load_button.text == "Load Atreides mission 2",
        "fresh native process did not find the shared checkpoint")
    var previous: WeakRef = weakref(field)
    click_map(MOUSE_BUTTON_LEFT, field.load_button.get_global_rect().get_center())
    field = await await_new_field(previous)
    if field != null:
        check(field.house == "atreides" and field.scenario == saved_scenario and field.credits == 1200 and
            not field.actors.values().any(func(a): return a.owned and a.kind == "Barracks"),
            "load did not restore the original house, region and forces")
        press_key(KEY_X)
        await await_feedback(field, "Stop Accepted")
    return field

func check_volumetric_rigs(field) -> void:
    var expected_joints := {
        "trike": ["front_fork", "steering_wheel_axle", "port_rear_wheel_axle", "starboard_rear_wheel_axle", "gun_turret", "gun_barrel"],
        "windtrap": ["port_fan_rotor", "starboard_fan_rotor"],
        "harvester": ["collector_drum_axle", "road_wheel_axle_0"],
        "refinery": ["loading_crane", "loading_hose_pivot"],
    }
    for asset in field.models:
        var model: Node3D = field.models[asset]
        var players := model.find_children("*", "AnimationPlayer", true, false)
        check(players.size() > 0, "Missing AnimationPlayer for rigged model %s" % asset)
        if not players.is_empty():
            var anim: AnimationPlayer = players[0] as AnimationPlayer
            check(anim.has_animation("idle"), "Missing idle animation on %s" % asset)
        for joint in expected_joints.get(asset, []):
            check(model.find_child(joint, true, false) != null, "Missing rig joint %s on %s" % [joint, asset])
    if not field.live:
        check(field.radar.visible and field.mode_button.visible and field.pause_button.visible and field.title.visible,
            "2D HUD controls were not preserved on the tactical map")
        var windtrap: Dictionary = field.actors[2]
        var rotor: Node3D = windtrap.rig.get("port_fan_rotor")
        var rotor_before: Quaternion = rotor.quaternion if rotor != null else Quaternion.IDENTITY
        for frame in 8:
            await process_frame
        check(rotor != null and not rotor.quaternion.is_equal_approx(rotor_before),
            "Windtrap fan rotor did not animate")

func run() -> void:
    var indexed = preload("res://indexed_art.gd")
    # Synthetic asymmetric masks keep the private asset path out of CI.
    var art = indexed.new()
    var masks := []
    for direction in range(5):
        var pixels := PackedByteArray()
        pixels.resize(256)
        pixels[16 * 3 + direction] = 144 + direction
        masks.append(pixels)
    for direction in [3, 2, 1]:
        var reflected := PackedByteArray()
        reflected.resize(256)
        reflected[16 * 3 + 15 - direction] = 144 + direction
        masks.append(reflected)
    for sector in range(8):
        var u := sector if sector <= 4 else 15 - (8 - sector)
        check(art.fused_height(masks, sector, u, 3, 16) > 0.0,
            "A source silhouette pixel vanished in sector %d" % sector)
    var expected_teams := [160,176,144,208,192,128]
    for house_id in expected_teams.size():
        check(indexed.team_from_sheet("Trike#%d" % house_id) == expected_teams[house_id],
            "Indexed relief did not preserve native house palette %d" % house_id)
    for invalid in ["Trike", "Trike#", "Trike#x", "Trike#-1", "Trike#6", "Trike#1x"]:
        check(indexed.team_from_sheet(invalid) == -1,
            "Invalid native sheet key must not silently assign a house")
    var field = load("res://field.tscn").instantiate()
    var original_identity := [field.house, field.scenario, field.mission]
    field.apply_native_metadata({"native_house": 2, "scenario": 7, "mission": 3})
    check(field.house == "harkonnen" and field.scenario == 7 and field.mission == 3, "Native campaign identity lost")
    field.house = original_identity[0]
    field.scenario = original_identity[1]
    field.mission = original_identity[2]
    field.settings_path = "user://test-controls-%d.cfg" % OS.get_process_id()
    root.add_child(field)
    current_scene = field
    for asset in field.models:
        check(field.models[asset].find_children("*", "MeshInstance3D", true, false).size()>0,
            "Missing geometry for %s" % asset)
    await check_volumetric_rigs(field)
    if field.live:
        var deadline := Time.get_ticks_msec()+18000
        while field.selected<0 and Time.get_ticks_msec()<deadline:
            await process_frame
        check(field.selected >= 0, "battle snapshot did not expose a local unit")
        if field.selected >= 0 and field.house != "atreides":
            var other := "harkonnen" if field.house == "ordos" else "ordos"
            await check_house_campaign(field)
            if current_scene != null and not failed:
                field = await change_house_from_pause(current_scene, other)
                if field != null:
                    await check_house_campaign(field)
            if current_scene != null and not failed:
                field = await change_house_from_pause(current_scene, "atreides")
                if field != null:
                    press_key(KEY_P)
                    check(field.pilot >= 0 and field.actors[field.pilot].kind == "Trike",
                        "Atreides campaign did not start with its pilotable scout")
            if current_scene != null: current_scene.queue_free()
            await process_frame
            print("Godot house campaign checks ", "failed" if failed else "passed")
            quit(1 if failed else 0)
            return
        if field.selected>=0:
            check(field.sheets.size()>0 and field.battle_tiles!=null,"missing original sprite or terrain atlas")
            for sheet in field.sheets.values():
                if sheet[2] != null:
                    check(sheet[2].get_size() == 2*sheet[0].get_size(), "Incorrect MMPX sprite size")
            check_type_selection(field)
            press_key(KEY_V)
            await check_options(field)
            await check_navigation(field)
            check_shortcuts(field)
            var id: int = field.selected
            var a: Dictionary = field.actors[id]
            for step in 14:
                if field.view_size < 36: break
                press_key(KEY_PAGEUP)
            check(a.visual.visible and not a.sprite.visible, "close map view lost the Trike mesh")
            for other in field.actors.values():
                if other.get("cockpit_mesh", false) and other.kind != "Projectile":
                    check(other.visual.visible and not other.sprite.visible,
                        "close map view did not show volumetric geometry for %s" % other.kind)
                    break
            for step in 8:
                if field.view_size >= 36: break
                press_key(KEY_PAGEDOWN)
            check(a.has("sprite") and a.sprite.visible, "zooming out did not show the strategic sprite")
            for other in field.actors.values():
                if other.get("cockpit_mesh", false) and other.kind != "Projectile" and other.has("sprite"):
                    check(other.sprite.visible and not other.visual.visible,
                        "zooming out did not restore the strategic sprite for %s" % other.kind)
                    break
            if a.sheet[2] != null:
                var use_mmpx: bool = root.get_visible_rect().size.y * field.TILE / (field.view_size * 16.0) >= 1.5
                check(a.sprite.texture == a.sheet[2 if use_mmpx else 0], "strategic sprite used the wrong scaler")
            press_key(KEY_P)
            check(not a.sprite.visible and not a.visual.visible, "the driver's own model obstructs the cockpit")
            var generated := 0
            for other in field.actors.values():
                if other.id == a.id: continue
                check(other.visual.visible and not other.sprite.visible,
                    "%s was drawn as a flat sprite in the cockpit" % other.kind)
                if other.get("cockpit_mesh", false):
                    generated += 1
                    var bounds: AABB = other.visual.mesh.get_aabb()
                    check(bounds.size.x > 0.0 and bounds.size.y > 0.0 and bounds.size.z > 0.0,
                        "%s silhouette has no 3D volume" % other.kind)
                    check(is_zero_approx(bounds.position.y) and
                        is_equal_approx(other.visual.position.y, other.flight_height),
                        "%s silhouette base did not match the engine height" % other.kind)
            check(generated > 0, "the campaign did not load any generated cockpit meshes")
            await check_instruments(field)
            var initial: Vector3 = a.body.position
            hold_key(KEY_C, true)
            hold_key(KEY_W, true)
            deadline = Time.get_ticks_msec()+5000
            while a.body.position.distance_to(initial)<.1 and Time.get_ticks_msec()<deadline:
                # Steer around any occupied adjacent tile.
                field.heading += .014
                await physics_frame
            check(not field.crosshair.visible, "driving lost the rear view")
            hold_key(KEY_C, false)
            hold_key(KEY_W, false)
            await physics_frame
            check(a.body.position.distance_to(initial)>.09,"Godot input did not drive the C++ unit")
            press_key(KEY_P)
            check(field.pilot<0 and not field.instruments.visible and field.actors[id]==a,"returned to a different unit")
            var starting_credits: int = field.credits
            await check_map_orders(field)
            await check_refinery_mission(field)
            if field.mission_result == "Victory":
                var old_bridge = weakref(field.bridge)
                var previous_field = weakref(field)
                press_key(KEY_R, true)
                check(current_scene == field, "modified R restarted the mission")
                press_key(KEY_R)
                field = await await_new_field(previous_field)
                if field == null:
                    push_error("Replay did not load the field scene")
                    quit(1)
                    return
                check(old_bridge.get_ref() == null and field.bridge.connected_to_battle and field.mission_result == "Ongoing",
                    "replay did not start a fresh native mission")
                check(field.credits == starting_credits, "replay did not restore the starting funds")
                check(not field.actors.values().any(func(a): return a.owned and a.kind == "Refinery"),
                    "replayed mission retained the completed base")
                press_key(KEY_P)
                check(field.pilot >= 0, "fresh mission did not accept cockpit input")
                press_key(KEY_ESCAPE)
                await check_refinery_mission(field)
                check(field.region_menu.get_child_count() == 3, "missing first victory region choices")
                if field.region_menu.get_child_count() == 3:
                    var region: Button = field.region_menu.get_child(1)
                    check(region.text == "2   Advance to region 15", "wrong retail region label")
                    press_key(KEY_N)
                    check(field.house_menu.visible and not field.region_menu.visible,
                        "house chooser left the region shortcuts active")
                    press_key(KEY_ESCAPE)
                    check(field.region_menu.visible and not field.house_menu.visible,
                        "closing the house chooser did not restore region choices")
                    press_key(KEY_2, true)
                    press_key(KEY_9)
                    check(current_scene == field, "modified or unlisted shortcut advanced the campaign")
                    previous_field = weakref(field)
                    press_key(KEY_2)
                    field = await await_new_field(previous_field)
                    if field == null:
                        quit(1)
                        return
                    check(field.title.text.ends_with("Mission 2") and field.credits == 1200 and
                        field.economy.text.ends_with("/ 2700"), "region 15 loaded the wrong battlefield")
                    press_key(KEY_X)
                    await await_feedback(field, "Stop Accepted")
                    await check_production(field)
                    # Opt in only with a disposable native configuration directory.
                    if "--test-checkpoint" in OS.get_cmdline_user_args():
                        field = await check_saved_campaign(field)
                        if field == null:
                            quit(1)
                            return
        if field.mission_result == "Ongoing":
            await check_group_orders(field)
        field.bridge.close()
    else:
        check_type_selection(field)
        press_key(KEY_V)
        press_key(KEY_F6)
        check(not field.checkpoint_controls.visible and not field.campaign_button.visible and not field.house_menu.visible, "standalone pause offered a native campaign")
        press_key(KEY_F6)
        await check_options(field)
        await check_navigation(field)
        check_shortcuts(field)
        check_refinery_selection(field)
        press_key(KEY_1)
        var scout: Dictionary = field.actors[field.selected]
        start_follow(field, scout)
        var start: Vector3 = scout.body.position
        for frame in 8: await physics_frame
        check(scout.body.position.distance_to(start) > .1, "field patrol did not move")
        await check_follow_and_pan(field, scout)
        var stopped_at: Vector3 = scout.body.position
        var escort = field.actors[11]
        var escort_start: Vector3 = escort.body.position
        var destination := stopped_at + Vector3(4, 0, 0)
        click_map(MOUSE_BUTTON_RIGHT, field.camera.unproject_position(destination))
        press_key(KEY_X)
        for frame in 10: await physics_frame
        check(scout.body.position == stopped_at and scout.order == null, "Stop did not cancel the field move")
        check(escort.body.position.distance_to(escort_start) > .1, "Stop interrupted the other patrol")
        click_map(MOUSE_BUTTON_RIGHT, radar_point_at(field, destination))
        for frame in 10: await physics_frame
        check(scout.body.position.distance_to(destination) < stopped_at.distance_to(destination) - .1,
            "stopped vehicle ignored a radar move order")
        field.view_size = 48
        field.update_camera()
        check(field.actors[field.selected].sprite.visible and field.actors[field.selected].lod_tier == 2,
            "distant representation is missing")
        field.view_size = 26
        field.update_camera()
        var trike: Dictionary = field.actors[field.selected]
        check(trike.visual.visible and not trike.sprite.visible and trike.lod_tier == 1,
            "close mesh representation is missing")
        check(trike.detail_parts.size() > 0 and trike.detail_parts.all(func(part): return not part.visible),
            "medium LOD did not hide Trike fine-detail sub-parts")
        field.view_size = 18
        field.update_camera()
        check(trike.lod_tier == 0 and trike.detail_parts.all(func(part): return part.visible),
            "close-up LOD did not show Trike fine-detail sub-parts")
        press_key(KEY_P)
        check(field.pilot==trike.id and not trike.visual.visible,"Trike cockpit entry failed")
        await check_instruments(field)
        var p: Vector3 = trike.body.position
        hold_key(KEY_C, true)
        hold_key(KEY_W, true)
        for frame in 5: await physics_frame
        var facing := Vector3(cos(field.heading), 0, sin(field.heading))
        check(facing.dot(trike.body.position - p) > .1 and facing.dot(field.camera.global_basis.z) > .99,
            "rear view changed the field Trike's direction of travel")
        hold_key(KEY_W, false)
        hold_key(KEY_C, false)
        press_key(KEY_P)
        check(field.pilot<0 and trike.visual.visible and not field.instruments.visible,"map return failed")
        field.focus_point = field.actors[12].body.position
        field.update_camera()
        click_map(MOUSE_BUTTON_LEFT, field.camera.unproject_position(field.actors[12].body.position))
        check(field.selection_label.text.contains("Cargo %d%%" % roundi(field.cargo)),
            "map did not show the selected field Harvester's cargo")
        press_key(KEY_P)
        check(field.pilot==12,"Harvester possession failed")
        if field.pilot == 12:
            var before: int = field.delivered
            drive_field_harvester(field, field.SPICE)
            for tick in 60:
                field._process(1.0/60)
            check(field.cargo >= 99.9, "field Harvester did not load at the spice field")
            drive_field_harvester(field, field.DOCK)
            check(field.delivered == before + 1 and field.cargo == 0, "field Harvester did not unload at the refinery")
        press_key(KEY_P)
        for i in range(6500):
            field._physics_process(1.0/60)
            field._process(1.0/60)
            if field.delivered>=3: break
        check(field.delivered>=3,"automatic spice delivery did not complete the quota")
        await check_group_orders(field)
    field.queue_free()
    await process_frame
    print("Godot field checks ", "failed" if failed else "passed")
    quit(1 if failed else 0)
