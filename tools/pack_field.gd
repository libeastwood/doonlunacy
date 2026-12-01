extends SceneTree

# Run from the repository root with --path godot --script ../tools/pack_field.gd -- OUTPUT.pck.
func _initialize() -> void:
    var args := OS.get_cmdline_user_args()
    if args.size() != 1:
        push_error("Supply an output .pck path")
        quit(1)
        return
    var pack := PCKPacker.new()
    var error := pack.pck_start(args[0])
    var assets := PackedStringArray(["project.godot", "field.tscn", "field.gd", "battle_link.gd", "radar.gd",
        "battle_tiles.gdshader", "sand.gdshader"])
    for kind in ["trike", "windtrap", "harvester", "refinery"]:
        assets.append("models/%s.glb" % kind)
        assets.append("sprites/%s.png" % kind)
    for asset in assets:
        if error == OK:
            error = pack.add_file("res://" + asset, ProjectSettings.globalize_path("res://" + asset))
    if error == OK:
        error = pack.flush()
    if error != OK:
        push_error("Unable to pack field trial: %s" % error_string(error))
    quit(0 if error == OK else 1)
