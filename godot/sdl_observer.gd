extends Node
# SDL owns time, selection and orders. Only empty flow-control markers go back.
var folder: String
var field
var frames := 0
var elapsed := 0.0

func request(marker: String) -> void:
    var file := FileAccess.open(folder.path_join(marker), FileAccess.WRITE)
    if file == null:
        push_error("SDL observer directory unavailable")
        set_process(false)
        return
    file.close()
    elapsed = 0

func _ready() -> void:
    field = get_parent()
    request("reset")

func _process(dt: float) -> void:
    elapsed += dt
    var path := folder.path_join("frame")
    if FileAccess.file_exists(folder.path_join("reset")) or not FileAccess.file_exists(path):
        if elapsed > 3:
            DisplayServer.window_set_title("Waiting for SDL battlefield")
            request("reset")
        return
    var raw := FileAccess.get_file_as_string(path)
    if DirAccess.remove_absolute(path) != OK: return
    var data = JSON.parse_string(raw)
    if not data is Dictionary or not data.has("center") or not data.has("objects") or \
            (not data.has("map") and (frames == 0 or not data.has("tiles"))):
        request("reset")
        return
    if data.has("map"):
        for a in field.actors.values():
            a.body.hide()
            a.body.queue_free()
        field.actors.clear()
        field.sheets.clear()
        field.cockpit_meshes.clear()
        field.selected = -1
        field.auto_select_pending = false
    field.apply_snapshot(data)
    field.focus_point = Vector3(data.center[0], 0, data.center[1]) * field.TILE - field.live_origin
    field.update_camera()
    if frames == 0 or data.has("map"):
        DisplayServer.window_set_title("Doon Lunacy • SDL battle • 3D observer")
    frames += 1
    request("next")
