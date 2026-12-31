extends Node
# The existing scene supplies the models and terrain; SDL's C++ fixture owns
# every coordinate, order, selection and simulation tick. No second tick loop.
@onready var field = $Field
var transport
var state: Dictionary = {}
var ready_reported := false

func _ready() -> void:
    field.set_physics_process(false)
    field.set_process(false)
    field.set_process_input(false)
    field.set_process_unhandled_input(false)
    for child in field.get_children():
        if child is CanvasLayer: child.hide()
    field.world_3d = true
    field.view_size = 52.0
    field.focus_point = Vector3.ZERO
    field.update_camera()
    if OS.has_feature("web"):
        transport = JavaScriptBridge.get_interface("DoonWeb")

func _process(dt: float) -> void:
    if transport == null: return
    var decoded = JSON.parse_string(str(transport.snapshot()))
    if not decoded is Dictionary: return
    state = decoded
    for row in state.actors:
        var id := int(row[0])
        if not field.actors.has(id): continue
        var a: Dictionary = field.actors[id]
        a.body.position = Vector3(float(row[1])/256.0, 0, float(row[2])/256.0)
        var delta := Vector2(float(row[3])-float(row[1]),float(row[4])-float(row[2]))
        if a.commandable and delta.length_squared() > 0:
            a.heading = atan2(delta.y,delta.x)
            a.body.rotation.y = -a.heading
    field.selected = int(state.selected)
    field.paused = bool(state.paused)
    field.animate_actors(dt)
    field.update_camera()
    # Acknowledge only once the scene has applied the authoritative state.
    transport.ack(int(state.tick), int(state.digest), int(state.selected))
    if not ready_reported:
        ready_reported = true
        transport.godotReady()

func _unhandled_input(event: InputEvent) -> void:
    if transport == null or state.get("view",0) != 1: return
    if event is InputEventMouseButton and event.pressed:
        if event.button_index == MOUSE_BUTTON_LEFT:
            transport.select(int(field.actor_at(event.position)))
        elif event.button_index == MOUSE_BUTTON_RIGHT:
            var point = field.surface_at(event.position)
            if point != null:
                transport.move(int(state.selected),roundi(point.x*256.0),roundi(point.z*256.0))
    elif event is InputEventKey and event.pressed and not event.echo:
        if event.keycode == KEY_ESCAPE: transport.select(-1)
