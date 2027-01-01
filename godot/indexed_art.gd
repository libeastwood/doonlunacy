extends RefCounted
# Runtime-only indexed artwork. No assets are written or uploaded.
var colors := PackedColorArray()
var chunks := {}
var tiles := {}
var layout := PackedByteArray()
var units := PackedByteArray()
var models := {}

func read_pak(path: String) -> bool:
    var file := FileAccess.open(path, FileAccess.READ)
    if file == null or file.get_length() > 33554432: return false
    return decode_pak(file.get_buffer(file.get_length()))

func decode_pak(data: PackedByteArray) -> bool:
    if data.size() > 33554432: return false
    var assets := {}
    var at := 0
    var limit := mini(65536, data.size())
    while at + 4 <= limit:
        var start := data.decode_u32(at)
        if start == 0: break
        if start >= data.size(): return false
        limit = mini(start, limit)
        at += 4
        var end := at
        while end < limit and end - at < 32 and data[end] != 0: end += 1
        if end + 5 > limit or data[end] != 0: return false
        var name := data.slice(at,end).get_string_from_ascii().to_upper()
        at = end + 1
        var stop := data.decode_u32(at)
        if stop == 0: stop = data.size()
        if stop > data.size() or stop <= start: return false
        if name in ["IBM.PAL","UNITS.SHP","ICON.ICN","ICON.MAP"]:
            assets[name] = data.slice(start,stop)
    if assets.size() != 4: return false
    var pal: PackedByteArray = assets["IBM.PAL"]
    if pal.size() != 768: return false
    for i in range(0,768,3):
        if maxi(pal[i],maxi(pal[i+1],pal[i+2])) > 63: return false
        colors.append(Color(pal[i]/63.0,pal[i+1]/63.0,pal[i+2]/63.0))
    layout = assets["ICON.MAP"]
    units = assets["UNITS.SHP"]
    var icn: PackedByteArray = assets["ICON.ICN"]
    at = 12
    while at + 8 <= icn.size():
        var tag := icn.slice(at,at+4).get_string_from_ascii()
        var size := (icn[at+4]<<24) + (icn[at+5]<<16) + (icn[at+6]<<8) + icn[at+7]
        at += 8
        if size > icn.size()-at: return false
        if tag in ["SSET","RPAL","RTBL"]: chunks[tag] = icn.slice(at,at+size)
        at += size + (size & 1)
    if chunks.size() != 3 or chunks.SSET.size() < 8 or chunks.SSET[0] != 0: return false
    if layout.size() < 46 or units.size() < 4: return false
    for id in range(127,208):
        if tile(id).is_empty(): return false
    return not building(19,2,2).is_empty() and not building(21,3,2).is_empty() and not sprite(7).is_empty() and not sprite(12).is_empty()

func tile(id: int) -> PackedByteArray:
    if tiles.has(id): return tiles[id]
    var pixels := PackedByteArray()
    if id >= chunks.RTBL.size() or 8+128*(id+1) > chunks.SSET.size(): return pixels
    var base: int = 16*chunks.RTBL[id]
    if base+16 > chunks.RPAL.size(): return pixels
    for j in range(8+128*id,8+128*(id+1)):
        var value: int = chunks.SSET[j]
        pixels.append(chunks.RPAL[base+(value>>4)])
        pixels.append(chunks.RPAL[base+(value&15)])
    tiles[id] = pixels
    return pixels

func building(group: int, cols: int, rows: int) -> PackedByteArray:
    var result := PackedByteArray()
    var first := layout.decode_u16(group*2) + 2*cols*rows
    if first+cols*rows > layout.decode_u16(group*2+2) or (first+cols*rows)*2 > layout.size(): return result
    for y in range(rows*16):
        for x in range(cols):
            var frame := tile(layout.decode_u16(2*(first+(y>>4)*cols+x)))
            if frame.is_empty(): return PackedByteArray()
            result.append_array(frame.slice((y%16)*16,(y%16+1)*16))
    return result

func expand(src: PackedByteArray, expected: int) -> PackedByteArray:
    var out := PackedByteArray()
    var i := 0
    while i < src.size() and out.size() < expected:
        var cmd := src[i]
        i += 1
        if cmd == 128: break
        if cmd >= 128 and cmd < 192:
            var count := cmd & 63
            if i+count > src.size(): return PackedByteArray()
            out.append_array(src.slice(i,i+count))
            i += count
            continue
        var n := 0
        var pos := 0
        if cmd < 128:
            if i >= src.size(): return PackedByteArray()
            n = (cmd>>4)+3
            pos = out.size()-((cmd&15)*256+src[i])
            i += 1
        else:
            n = (cmd&63)+3
            if cmd >= 254:
                if i+3 > src.size(): return PackedByteArray()
                n = src.decode_u16(i)
                i += 2
                if cmd == 254:
                    if n > expected-out.size(): return PackedByteArray()
                    for j in range(n): out.append(src[i])
                    i += 1
                    continue
            if i+2 > src.size(): return PackedByteArray()
            pos = src.decode_u16(i)
            i += 2
        if pos < 0 or pos >= out.size() or n > expected-out.size(): return PackedByteArray()
        for j in range(n): out.append(out[pos+j])
    return out if out.size()==expected else PackedByteArray()

func sprite(id: int) -> PackedByteArray:
    var empty := PackedByteArray()
    if 6+id*4 > units.size() or id >= units.decode_u16(0): return empty
    var at := units.decode_u32(2+4*id)+2
    if at+10 > units.size(): return empty
    var flags := units.decode_u16(at)
    var width := units.decode_u16(at+3)
    if width != (16 if id==7 else 24) or width != units[at+2]: return empty
    var end := at+units.decode_u16(at+6)
    var expected := units.decode_u16(at+8)
    var start := at+10+16*(flags&1)
    if end > units.size() or end <= start or end-start > 4096 or expected>2048: return empty
    var src := units.slice(start,end)
    if not flags&2: src = expand(src,expected)
    var pixels := PackedByteArray()
    var i := 0
    while i<src.size():
        var index := src[i]
        i += 1
        if index==0:
            if i>=src.size() or pixels.size()+src[i]>width*width: return empty
            pixels.resize(pixels.size()+src[i])
            i += 1
        elif flags&1:
            if index>15: return empty
            pixels.append(units[at+10+index])
        else: pixels.append(index)
    return pixels if pixels.size()==width*width else empty

func land(x: int, y: int) -> int:
    var p := Vector2(x+.5,y+.5)*2
    var spice := p.distance_to(Vector2(12,-7))
    if spice < 2.9: return 192
    if spice < 5.8: return 176
    if pow((p.x+6)/11.0,2)+pow((p.y+4)/8.8,2) < 1.02+.15*cos(y*2.0+x): return 128
    if sin(x*.49+sin(y*.67)*1.6)+cos(y*.7-x*.48) > .75: return 144
    return 127

func field_surface() -> StandardMaterial3D:
    var terrain := Image.create(512,512,false,Image.FORMAT_RGB8)
    for y in range(-16,16):
        for x in range(-16,16):
            var id := land(x,y)
            var mask := 0
            if id != 127:
                var bit := 1
                for side in [Vector2i.UP,Vector2i.RIGHT,Vector2i.DOWN,Vector2i.LEFT]:
                    var other := land(x+side.x,y+side.y)
                    if other==id or (id==176 and other==192): mask |= bit
                    bit *= 2
            var frame := tile(id+mask)
            for j in range(256):
                terrain.set_pixel((x+16)*16+j%16,(y+16)*16+(j>>4),colors[frame[j]])
    var mat := StandardMaterial3D.new()
    mat.albedo_color = Color(.81,.82,.86)
    mat.albedo_texture = ImageTexture.create_from_image(terrain)
    mat.texture_filter = BaseMaterial3D.TEXTURE_FILTER_NEAREST
    mat.uv1_scale = Vector3(600.0/64.0,600.0/64.0,1)
    mat.uv1_offset = Vector3(.5,.5,0)-mat.uv1_scale*.5
    return mat

func quad(st: SurfaceTool,a: Vector3,b: Vector3,c: Vector3,d: Vector3,ink: Color) -> void:
    st.set_color(ink)
    for v in [a,b,c,a,c,d]: st.add_vertex(v)

func relief(kind: String, faction: int) -> ArrayMesh:
    var key := kind+str(faction)
    if models.has(key): return models[key]
    var structure := kind in ["Windtrap","Refinery"]
    var width := 16
    var pixels: PackedByteArray
    match kind:
        "Windtrap":
            width = 32
            pixels = building(19,2,2)
        "Refinery":
            width = 48
            pixels = building(21,3,2)
        "Harvester":
            width = 24
            pixels = sprite(12)
        _: pixels = sprite(7)
    var depth := int(pixels.size()/float(width))
    var heights := PackedFloat32Array()
    var st := SurfaceTool.new()
    st.begin(Mesh.PRIMITIVE_TRIANGLES)
    var step := (1.0 if structure else 1.14)/width
    for i in range(pixels.size()):
        var index := pixels[i]
        var x := i%width
        var y := int(i/float(width))
        var h := 0.0
        if structure:
            h = .032
            if index >= 64 and index != 122:
                if kind == "Windtrap":
                    h = .11 + .15*clampf(1.0-absf(float(y%16)-7.5)/8.0,0,1)
                else:
                    h = .105 if x>29 else .19
                    if x<25 and y<13: h += .075
        elif index != 0:
            h = .09 if index in [13,122,132,133,134] else .18
            if index >= 144 and index <= 150: h = .265
            if kind=="Harvester" and x>6 and x<17 and y>7 and y<16: h += .07
        heights.append(h*.67)
    for i in range(pixels.size()):
        var h := heights[i]
        if h==0: continue
        var index := pixels[i]
        if index>=144 and index<151: index += faction-144
        if index == 223: index = 169 # Windtrap cycling slot, use its blue phase
        var ink := colors[index]
        var x := i%width
        var y := int(i/float(width))
        var a := Vector3((x-width*.5)*step,h,(y-depth*.5)*step)
        var b := a+Vector3.RIGHT*step
        var c := b+Vector3.BACK*step
        var d := a+Vector3.BACK*step
        quad(st,a,b,c,d,ink)
        var corners := [a,b,c,d,a]
        var k := 0
        for offset in [Vector2i.UP,Vector2i.RIGHT,Vector2i.DOWN,Vector2i.LEFT]:
            var nx: int = x+offset.x
            var ny: int = y+offset.y
            var below := heights[ny*width+nx] if nx>=0 and nx<width and ny>=0 and ny<depth else 0.0
            if below<h:
                var drop := Vector3.DOWN*(h-below)
                quad(st,corners[k+1],corners[k],corners[k]+drop,corners[k+1]+drop,ink.darkened(.23 if k%2==0 else .40))
            k+=1
    var mat := StandardMaterial3D.new()
    mat.vertex_color_use_as_albedo = true
    mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
    mat.cull_mode = BaseMaterial3D.CULL_DISABLED
    st.set_material(mat)
    st.index()
    var mesh := st.commit()
    models[key] = mesh
    return mesh

func install(field: Node) -> void:
    if not field.live:
        field.terrain.material_override = field_surface()
    for a in field.actors.values(): apply_actor(a,field.house,field.live)

# Snapshot sheet keys end in the actual native HOUSETYPE, not the
# observer's selected house or the actor's local ownership flag.
# Order and palette indices match include/houses.h and include/Colours.h.
static func team_from_sheet(key: String) -> int:
    var separator := key.rfind("#")
    if separator < 0: return -1
    var suffix := key.substr(separator + 1)
    if not suffix.is_valid_int(): return -1
    var house_id := suffix.to_int()
    if house_id < 0 or house_id >= 6: return -1
    return [160,176,144,208,192,128][house_id]

func apply_actor(a: Dictionary,house: String,live := false) -> void:
    if a.kind not in ["Refinery","Windtrap","Harvester","Trike","Raider","Raider Trike"]: return
    var team := 144 if house=="harkonnen" else (176 if house=="ordos" else 160)
    if live:
        team = team_from_sheet(str(a.get("indexed_sheet_key", "")))
        if team < 0: return
    elif not a.owned:
        team = 160 if team==144 else 144
    var part := MeshInstance3D.new()
    part.mesh = relief(a.kind,team)
    part.scale = Vector3.ONE*a.size
    a.body.add_child(part)
    if not a.has("indexed_art"):
        a["original_visual"] = a.visual
        a.original_visual.hide()
    else:
        a.visual.hide()
        a.visual.queue_free()
    a["indexed_art"] = true
    a.visual = part
    a.mesh_parts = [part]
    a.detail_parts = []

    if not live and a.has("sprite"):
        var w := 16
        var raw: PackedByteArray
        match a.kind:
            "Windtrap":
                w = 32
                raw = building(19,2,2)
            "Refinery":
                w = 48
                raw = building(21,3,2)
            "Harvester":
                w = 24
                raw = sprite(12)
            _: raw = sprite(7)
        var img := Image.create(w,int(raw.size()/float(w)),false,Image.FORMAT_RGBA8)
        for i in range(raw.size()):
            var code := raw[i]
            if code == 0: continue
            if code == 223: code = 169
            if code >= 144 and code <= 150: code += team-144
            img.set_pixel(i%w,int(i/float(w)),colors[code])
        var tex := ImageTexture.create_from_image(img)
        a.sprite.hframes = 1
        a.sprite.texture = tex
        a.sheet = [tex,1,null]
        a["indexed_width"] = w
