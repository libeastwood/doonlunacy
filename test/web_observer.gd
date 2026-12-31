extends Node
# CI-only autoload. Observe the actual field, never mutate it.
var last_status := ""

func _process(_delta: float) -> void:
    if not OS.has_feature("web"):
        return
    var scene := get_tree().current_scene
    if not scene or not scene.is_node_ready() or scene.scene_file_path != "res://field.tscn":
        return
    var status := "paused" if scene.get("paused") else "running"
    if status != last_status:
        print("DL_WEB_STATE ", status)
        last_status = status
