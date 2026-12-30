extends Node3D
# Presentation only. The native map owns visibility, movement and construction.
# Local XZ is measured from the north-west map corner. No simulation RNG here.
const CHUNK := 16
const MOUNTAIN := 2
const FOG := 5
const BASE := 0.005
const CEILING := 1.1
const CORNERS := [Vector2i.ZERO, Vector2i.RIGHT, Vector2i.ONE, Vector2i.DOWN]

var extent: Vector2i
var step: float
var codes := PackedByteArray()
var frames := PackedInt32Array()
var chunks: Dictionary = {}
var dirty: Dictionary = {}
var surface := ShaderMaterial.new()

func initialize(size: Vector2i, tile_size: float, atlas: Texture2D) -> void:
    extent = size
    step = tile_size
    codes.resize(size.x * size.y)
    codes.fill(FOG)
    frames.resize(codes.size())
    surface.shader = preload("res://battle_tiles.gdshader")
    surface.set_shader_parameter("atlas", atlas)
    surface.set_shader_parameter("frames", float(atlas.get_width()) / 16.0)
    for y in range(0, extent.y, CHUNK):
        for x in range(0, extent.x, CHUNK):
            var chunk := MeshInstance3D.new()
            chunk.material_override = surface
            add_child(chunk)
            var key := Vector2i(x, y) / CHUNK
            chunks[key] = chunk
            dirty[key] = true

func set_cell(cell: Vector2i, code: int, frame: int) -> void:
    var index := cell.y * extent.x + cell.x
    if code == FOG: frame = 0
    if codes[index] == code and frames[index] == frame: return
    # Shared corners depend on four cells. Texture-only updates stay local.
    var radius := 0 if codes[index] == code else 1
    codes[index] = code
    frames[index] = frame
    for y in range(maxi(0, cell.y-radius) / CHUNK, mini(extent.y-1, cell.y+radius) / CHUNK + 1):
        for x in range(maxi(0, cell.x-radius) / CHUNK, mini(extent.x-1, cell.x+radius) / CHUNK + 1):
            dirty[Vector2i(x, y)] = true

func flush() -> void:
    for key in dirty:
        var chunk: MeshInstance3D = chunks[key]
        chunk.mesh = build_chunk(key * CHUNK)
    dirty.clear()

func corner_height(p: Vector2i) -> float:
    if p.x <= 0 or p.y <= 0 or p.x >= extent.x or p.y >= extent.y: return BASE
    var i := p.y * extent.x + p.x
    # Ridges join only in a mountain interior. Shorelines, shroud and
    # traversable edges stay level, even across a chunk boundary.
    if codes[i] != MOUNTAIN or codes[i-1] != MOUNTAIN or \
            codes[i-extent.x] != MOUNTAIN or codes[i-extent.x-1] != MOUNTAIN:
        return BASE
    return .64 + .12 * sin(p.x * 1.7 + p.y * 2.3)

func center_height(cell: Vector2i) -> float:
    var code := codes[cell.y * extent.x + cell.x]
    var wave := sin(cell.x * 1.3 + cell.y * .7)
    match code:
        MOUNTAIN: return .87 + .19 * wave
        0: return .017 + .009 * wave
        3: return .022 + .006 * wave
        4: return .029 + .005 * wave
        _: return BASE

func fan(cell: Vector2i) -> PackedVector3Array:
    var points := PackedVector3Array()
    for offset in CORNERS:
        var p: Vector2i = cell + offset
        points.append(Vector3(p.x * step, corner_height(p), p.y * step))
    points.append(Vector3((cell.x + .5) * step, center_height(cell), (cell.y + .5) * step))
    return points

func build_chunk(start: Vector2i) -> ArrayMesh:
    var vertices := PackedVector3Array()
    var normals := PackedVector3Array()
    var uv := PackedVector2Array()
    var info := PackedVector2Array()
    for y in range(start.y, mini(start.y + CHUNK, extent.y)):
        for x in range(start.x, mini(start.x + CHUNK, extent.x)):
            var cell := Vector2i(x, y)
            var i := y * extent.x + x
            var tile := Vector2(frames[i], float(codes[i] == FOG))
            var points := fan(cell)
            for side in 4:
                var a := points[side]
                var b := points[(side+1)%4]
                var c := points[4]
                # Godot uses clockwise front faces.
                var normal := (c-a).cross(b-a).normalized()
                for v in [a, b, c]:
                    vertices.append(v)
                    normals.append(normal)
                    uv.append(Vector2(v.x, v.z) / step - Vector2(cell))
                    info.append(tile)
    var arrays := []
    arrays.resize(Mesh.ARRAY_MAX)
    arrays[Mesh.ARRAY_VERTEX] = vertices
    arrays[Mesh.ARRAY_NORMAL] = normals
    arrays[Mesh.ARRAY_TEX_UV] = uv
    arrays[Mesh.ARRAY_TEX_UV2] = info
    var mesh := ArrayMesh.new()
    mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
    return mesh

# The tactical camera looks down. Bound the query to the short section
# between the highest possible crest and the base, then test actual faces.
func pick(origin: Vector3, direction: Vector3) -> Variant:
    if direction.y >= -0.0001: return null
    var local := origin - position
    var end_t := (BASE - local.y) / direction.y
    if end_t < 0: return null
    var high := local + direction * maxf(0, (CEILING - local.y) / direction.y)
    var low := local + direction * end_t
    var first := Vector2i(floori(minf(low.x, high.x)/step), floori(minf(low.z, high.z)/step))
    var last := Vector2i(floori(maxf(low.x, high.x)/step), floori(maxf(low.z, high.z)/step))
    var nearest := INF
    var result: Variant = null
    for y in range(maxi(0, first.y), mini(extent.y, last.y + 1)):
        for x in range(maxi(0, first.x), mini(extent.x, last.x + 1)):
            var points := fan(Vector2i(x, y))
            for side in 4:
                var hit = Geometry3D.ray_intersects_triangle(local, direction,
                    points[side], points[(side+1)%4], points[4])
                if hit != null and local.distance_squared_to(hit) < nearest:
                    nearest = local.distance_squared_to(hit)
                    result = hit + position
    return result
