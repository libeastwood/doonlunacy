extends Control

signal center_requested(fraction: Vector2)
signal order_requested(fraction: Vector2, attack_ground: bool, target: int)

const TERRAIN_COLORS := [Color("#a57c52"), Color("#655a54"), Color("#464148"),
    Color("#ab5e42"), Color("#7e382e"), Color("#232128")]

var terrain := Image.create_empty(1, 1, false, Image.FORMAT_RGBA8)
var terrain_texture: ImageTexture
var world_bounds := Rect2()
var actors: Dictionary
var center := Vector2.ZERO
var selected := -1
var group_selected: Array[int] = []
var view_ground := PackedVector2Array()
var dragging := false

func reset_terrain(dimensions: Vector2i) -> void:
    terrain = Image.create_empty(dimensions.x, dimensions.y, false, Image.FORMAT_RGBA8)
    terrain_texture = null

func set_tile(x: int, y: int, code: int) -> void:
    terrain.set_pixel(x, y, TERRAIN_COLORS[code])

func refresh_terrain() -> void:
    if terrain_texture == null:
        terrain_texture = ImageTexture.create_from_image(terrain)
    else:
        terrain_texture.update(terrain)

func chart() -> Rect2:
    var dimensions := world_bounds.size
    var available := size - Vector2(8, 8)
    if not world_bounds.has_area() or available.x <= 0 or available.y <= 0: return Rect2()
    var fitted := dimensions * minf(available.x / dimensions.x, available.y / dimensions.y)
    return Rect2((size - fitted) * .5, fitted)

func marker_fraction(actor: Dictionary) -> Vector2:
    var position_3d: Vector3 = actor.body.position
    return (Vector2(position_3d.x, position_3d.z) - world_bounds.position) / world_bounds.size

func view_outline(area: Rect2) -> Array[PackedVector2Array]:
    if view_ground.size() < 3: return []
    var outline := PackedVector2Array()
    for point in view_ground:
        outline.append(area.position + (point - world_bounds.position) / world_bounds.size * area.size)
    var border := PackedVector2Array([area.position, Vector2(area.end.x, area.position.y),
        area.end, Vector2(area.position.x, area.end.y)])
    return Geometry2D.intersect_polygons(outline, border)

func _draw() -> void:
    draw_rect(Rect2(Vector2.ZERO, size), Color("#1c1615"))
    var area := chart()
    if not area.has_area(): return
    if terrain_texture != null:
        draw_texture_rect(terrain_texture, area, false)
    else:
        draw_rect(area, TERRAIN_COLORS[0])
    for actor in actors.values():
        if actor.kind == "Projectile": continue
        var point := area.position + marker_fraction(actor) * area.size
        if not area.has_point(point): continue
        var marked: bool = actor.id == selected or actor.id in group_selected
        draw_circle(point, 2.5 if marked else 1.5,
            Color("#ffffff") if marked else Color("#95dfd0") if actor.owned else Color("#f99b82"))
    draw_rect(area, Color("#dec2a0"), false)
    for polygon in view_outline(area):
        polygon.append(polygon[0])
        draw_polyline(polygon, Color("#ffe1a3"), 1.5, true)
    var cursor := area.position + (center - world_bounds.position) / world_bounds.size * area.size
    draw_circle(cursor, 2.0, Color("#ffe1a3"))

func _gui_input(event: InputEvent) -> void:
    var area := chart()
    if event is InputEventMouseMotion:
        if dragging and (event.button_mask & MOUSE_BUTTON_MASK_LEFT) and area.has_area():
            var fraction: Vector2 = (event.position - area.position) / area.size
            center_requested.emit(fraction.clamp(Vector2.ZERO, Vector2.ONE))
        else:
            dragging = false
        return
    if not event is InputEventMouseButton: return
    if event.button_index == MOUSE_BUTTON_LEFT:
        dragging = event.pressed and area.has_point(event.position)
        if dragging:
            center_requested.emit((event.position - area.position) / area.size)
    elif event.button_index == MOUSE_BUTTON_RIGHT and event.pressed and area.has_point(event.position):
        var target := -1 if event.ctrl_pressed else hostile_at(event.position, area)
        order_requested.emit((event.position - area.position) / area.size, event.ctrl_pressed, target)

func _notification(what: int) -> void:
    if what == NOTIFICATION_VISIBILITY_CHANGED or what == NOTIFICATION_APPLICATION_FOCUS_OUT:
        dragging = false

func hostile_at(point: Vector2, area: Rect2) -> int:
    var target := -1
    var nearest := 4.0
    for actor in actors.values():
        if not actor.hostile or actor.kind == "Projectile": continue
        var marker := area.position + marker_fraction(actor) * area.size
        var distance := marker.distance_to(point)
        if area.has_point(marker) and distance < nearest:
            target = actor.id
            nearest = distance
    return target
