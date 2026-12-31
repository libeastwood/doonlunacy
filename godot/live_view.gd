extends SceneTree
# Read-only model renderer. The SDL client owns the window, input, clock and audio.
# A headless Godot server has no GPU viewport. Rasterize the orthographic poses
# once per direction and let the client cache them across both local views.
const MODELS := ["trike", "harvester", "windtrap", "refinery"]
const Catalog = preload("res://live_catalog.gd")
const SIDE := 64
var folder: String
var models: Array[Node3D] = []

func _initialize() -> void:
    if OS.get_cmdline_user_args().size() != 1:
        quit(2)
        return
    folder = OS.get_cmdline_user_args()[0]
    Engine.max_fps = 30
    for asset in MODELS:
        var doc := GLTFDocument.new()
        var state := GLTFState.new()
        var path := "res://models/%s.glb" % asset
        if doc.append_from_buffer(FileAccess.get_file_as_bytes(path), path.get_base_dir(), state) != OK:
            quit(3)
            return
        var model := doc.generate_scene(state) as Node3D
        if model == null:
            quit(4)
            return
        models.append(model)
        root.add_child(model)

    for kind in Catalog.TYPES:
        var actor := Catalog.build(kind)
        models.append(actor)
        root.add_child(actor)

    for terrain in range(6):
        var tile := Catalog.relief(terrain)
        models.append(tile)
        root.add_child(tile)

func _process(_delta: float) -> bool:
    if not DirAccess.dir_exists_absolute(folder):
        return true
    var path := folder.path_join("request")
    if FileAccess.file_exists(path):
        var rows := FileAccess.get_file_as_string(path).split("\n", false)
        DirAccess.remove_absolute(path)
        var image := Image.create(16*SIDE, ceili(rows.size()/16.0)*SIDE, false, Image.FORMAT_RGBA8)
        for i in rows.size():
            var row := rows[i].split(" ")
            var offset := Vector2i(i % 16, floori(i / 16.0)) * SIDE
            render_pose(models[int(row[1])], int(row[2]), image, offset)
        var temp := folder.path_join("writing.png")
        if image.save_png(temp) != OK or DirAccess.rename_absolute(temp, folder.path_join("ready.png")) != OK:
            quit(5)
    return false

func render_pose(model: Node3D, facing: int, image: Image, offset: Vector2i) -> void:
    var depth := PackedFloat32Array()
    depth.resize(SIDE*SIDE)
    depth.fill(-INF)
    var view := Basis(Vector3.RIGHT, -0.38) * Basis(Vector3.UP, facing * PI/4)
    var scale := 37.0 if model == models[1] else 47.0
    for node in model.find_children("*", "MeshInstance3D", true, false):
        var mesh: Mesh = node.mesh
        for surface in mesh.get_surface_count():
            var arrays := mesh.surface_get_arrays(surface)
            var vertices: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
            var indices = arrays[Mesh.ARRAY_INDEX]
            var material := mesh.surface_get_material(surface) as BaseMaterial3D
            var color := material.albedo_color if material else Color.WHITE
            for j in vertices.size():
                var p: Vector3 = view * (node.global_transform * vertices[j])
                vertices[j] = Vector3(32 + p.x*scale, 34 + p.z*scale, p.y)
            var count: int = indices.size() if indices != null else vertices.size()
            for j in range(0, count, 3):
                var a := vertices[indices[j] if indices != null else j]
                var b := vertices[indices[j+1] if indices != null else j+1]
                var c := vertices[indices[j+2] if indices != null else j+2]
                triangle(a, b, c, color, depth, image, offset)

func triangle(a: Vector3, b: Vector3, c: Vector3, color: Color,
        depth: PackedFloat32Array, image: Image, offset: Vector2i) -> void:
    var ab := Vector2(b.x-a.x,b.y-a.y)
    var ac := Vector2(c.x-a.x,c.y-a.y)
    var area := ab.cross(ac)
    if absf(area) < 0.00001: return
    var normal := Vector3(ab.x,ab.y,47*(b.z-a.z)).cross(Vector3(ac.x,ac.y,47*(c.z-a.z))).normalized()
    var lit := color * (0.48 + 0.65 * absf(normal.dot(Vector3(-0.45,-0.6,0.66))))
    lit.a = 1
    for y in range(maxi(0, floori(minf(a.y,minf(b.y,c.y)))), mini(SIDE, ceili(maxf(a.y,maxf(b.y,c.y))))):
        for x in range(maxi(0, floori(minf(a.x,minf(b.x,c.x)))), mini(SIDE, ceili(maxf(a.x,maxf(b.x,c.x))))):
            var d := Vector2(x+0.5-a.x,y+0.5-a.y)
            var u := d.cross(ac)/area
            var v := ab.cross(d)/area
            if u < 0 or v < 0 or u+v > 1: continue
            var z := a.z + (b.z-a.z)*u + (c.z-a.z)*v
            var index := SIDE*y+x
            if z > depth[index]:
                depth[index] = z
                image.set_pixel(offset.x+x, offset.y+y, lit)
