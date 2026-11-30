extends SceneTree

var failed := false

func check(ok: bool, message: String) -> void:
    if not ok:
        push_error(message)
        failed = true

func _initialize() -> void:
    run.call_deferred()

func run() -> void:
    var field = load("res://field.tscn").instantiate()
    root.add_child(field)
    for asset in field.models:
        check(field.models[asset].find_children("*", "MeshInstance3D", true, false).size()>0,
            "Missing geometry for %s" % asset)
    if field.live:
        var deadline := Time.get_ticks_msec()+18000
        while field.selected<0 and Time.get_ticks_msec()<deadline:
            await process_frame
        check(field.selected>=0,"battle snapshot did not expose a local Trike")
        if field.selected>=0:
            check(field.sheets.size()>0 and field.battle_tiles!=null,"missing original sprite or terrain atlas")
            for sheet in field.sheets.values():
                if sheet[2] != null:
                    check(sheet[2].get_size() == 2*sheet[0].get_size(), "Incorrect MMPX sprite size")
            var id: int = field.selected
            var a: Dictionary = field.actors[id]
            field.view_size = 45
            field.update_camera()
            check(a.has("sprite") and a.sprite.visible,"strategic sprite is missing")
            field.toggle_pilot()
            var initial: Vector3 = a.body.position
            var gas := InputEventKey.new()
            gas.physical_keycode = KEY_W
            gas.pressed = true
            Input.parse_input_event(gas)
            deadline = Time.get_ticks_msec()+5000
            while a.body.position.distance_to(initial)<.1 and Time.get_ticks_msec()<deadline:
                # Steer around any occupied adjacent tile.
                field.heading += .014
                await physics_frame
            gas.pressed = false
            Input.parse_input_event(gas)
            check(a.body.position.distance_to(initial)>.09,"Godot input did not drive the C++ unit")
            field.toggle_pilot()
            check(field.pilot<0 and field.actors[id]==a,"returned to a different unit")
        field.bridge.close()
    else:
        field.view_size = 48
        field.update_camera()
        check(field.actors[field.selected].sprite.visible,"distant representation is missing")
        field.view_size = 26
        field.update_camera()
        var trike: Dictionary = field.actors[field.selected]
        check(trike.visual.visible and not trike.sprite.visible,"close mesh representation is missing")
        field.toggle_pilot()
        check(field.pilot==trike.id and not trike.visual.visible,"Trike cockpit entry failed")
        var p: Vector3 = trike.body.position
        field.move_actor(trike,Vector3(.2,0,0))
        check(trike.body.position.x>p.x,"vehicle failed to move")
        field.toggle_pilot()
        check(field.pilot<0 and trike.visual.visible,"map return failed")
        field.selected = 12
        field.toggle_pilot()
        check(field.pilot==12,"Harvester possession failed")
        field.toggle_pilot()
        for i in range(6500):
            field._physics_process(1.0/60)
            field._process(1.0/60)
            if field.delivered>=3: break
        check(field.delivered>=3,"automatic spice delivery did not complete the quota")
    field.queue_free()
    await process_frame
    print("Godot field checks ", "failed" if failed else "passed")
    quit(1 if failed else 0)
