extends Node
# Read-only transport for the real native client in a same-origin parent.
# It deliberately does not create a Godot simulation or send game orders.
var field
var transport
var token = 0
var frames := 0

func _ready() -> void:
    field = get_parent()
    var window = JavaScriptBridge.get_interface("window")
    transport = window.parent.DoonNativeObserver if window != null else null
    if transport == null:
        push_error("Native SDL observer transport unavailable")
        set_process(false)
        return
    token = transport.attach()

func _process(_dt: float) -> void:
    if transport == null: return
    var raw: String = transport.take(token)
    if raw.is_empty(): return
    var data = JSON.parse_string(raw)
    if not data is Dictionary or not data.has("center") or not data.has("objects") or \
            (not data.has("map") and (frames == 0 or not data.has("tiles"))):
        transport.reset(token)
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
    field.apply_snapshot(data, true)
    frames += 1
    transport.ack(token)

func _exit_tree() -> void:
    if transport != null and token != 0:
        transport.detach(token)
