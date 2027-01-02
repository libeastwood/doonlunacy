extends Node
# A same-origin presentation endpoint. No second simulation or clock is started.
var field
var transport
var token = 0
var frames := 0
var connected_to_battle := false
var waiting := false
var pending: Dictionary = {}
var last_view := ""

func _ready() -> void:
    field = get_parent()
    var window = JavaScriptBridge.get_interface("window")
    transport = window.parent.DoonNativeObserver if window != null else null
    if transport == null:
        push_error("Native SDL observer transport unavailable")
        set_process(false)
        return
    token = transport.attach()

func order(command: String) -> void:
    if not connected_to_battle: return
    var id := int(transport.submit(token, command))
    if id > 0:
        pending[id] = command
    else:
        if command.begins_with("build "):
            field.apply_snapshot({"order_feedback": "build declined"})
        field.status.text = "Order not queued; return to SDL or try again."

func has_pending_order(prefix: String) -> bool:
    for command in pending.values():
        if command == prefix or command.begins_with(prefix + " "): return true
    return false

func step(_dt: float, heading: float, thrust: int, trigger: bool, _preview: Array) -> void:
    # Native SDL advances GameMan independently of the Godot frame rate.
    if connected_to_battle and field.pilot >= 0 and not field.paused:
        transport.submitPilot(token, clampi(roundi(wrapf(heading, -PI, PI) * 1000.0), -3142, 3142), clampi(thrust, -1, 1), int(trigger))

func return_to_sdl() -> void:
    if connected_to_battle:
        transport.requestSDL()

func save_checkpoint() -> void:
    if connected_to_battle and field.paused and field.supports_checkpoint and not has_pending_order("save_checkpoint"):
        order("save_checkpoint")

func _process(_dt: float) -> void:
    if transport == null: return
    var owned: bool = field.native_web_control and bool(transport.owns(token))
    if owned != connected_to_battle:
        connected_to_battle = owned
        last_view = ""
        pending.clear()
        field.set_native_web_input(owned)
        field.update_hud()
    for i in range(64):
        var raw_result: String = transport.takeResult(token)
        if raw_result.is_empty(): break
        var result = JSON.parse_string(raw_result)
        if result is Dictionary:
            var id := int(result.get("id", 0))
            if pending.has(id):
                var command: String = pending[id]
                pending.erase(id)
                var verb := command.get_slice(" ", 0)
                var feedback := verb.replace("_", " ") + (" accepted" if result.get("accepted", false) else " declined")
                if verb == "save_checkpoint":
                    feedback = "Mission start saved in browser storage" if result.get("accepted", false) else "Mission start could not be saved to browser storage"
                field.apply_snapshot({"order_feedback": feedback})
                field.update_hud()
    var raw: String = transport.take(token)
    if not raw.is_empty():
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
        field.apply_snapshot(data, not connected_to_battle or data.has("map"))
        frames += 1
        transport.ack(token, str(data.get("native_digest", "")), int(data.get("native_generation", -1)), bool(data.get("native_paused", false)))
    if connected_to_battle and frames > 0:
        var view: String = field.native_view_payload()
        if view != last_view and transport.submitView(token, view):
            last_view = view

func _exit_tree() -> void:
    if transport != null and token != 0:
        transport.detach(token)
