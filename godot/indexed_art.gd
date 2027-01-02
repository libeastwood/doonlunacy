extends RefCounted
# Runtime-only indexed artwork. No assets are written or uploaded.
var colors := PackedColorArray()
var chunks := {}
var tiles := {}
var layout := PackedByteArray()
var units := PackedByteArray()
var models := {}
var views := {}
var flats := {}
const STRUCTURES := {
    "Palace":[11,3,3], "Light Fctry":[12,2,2], "Heavy Fctry":[13,3,2],
    "Hi-Tech":[14,3,2], "IX":[15,2,2], "WOR":[16,2,2], "Const Yard":[17,2,2],
    "Barracks":[18,2,2], "Windtrap":[19,2,2], "Starport":[20,3,3],
    "Refinery":[21,3,2], "Repair":[22,3,2], "Spice Silo":[25,2,2], "Outpost":[26,2,2]
}
const HULLS := {"Trike":5, "Raider":5, "Raider Trike":5, "Harvester":10, "Quad":0}

func frames_for(kind: String) -> Array:
    var first: int = HULLS[kind]
    if views.has(first): return views[first]
    var result := []
    for i in range(5):
        var pixels := sprite(first+i)
        if pixels.is_empty(): return []
        result.append(pixels)
    var w := 24 if first==10 else 16
    for i in [3,2,1]:
        var mirror := PackedByteArray()
        for y in range(w):
            for x in range(w): mirror.append(result[i][y*w+w-1-x])
        result.append(mirror)
    views[first] = result
    return result

# Reproject each occupied pixel into all five independent views. A source
# outline is never enlarged or eroded. Only inferred depth uses the votes.
func fused_height(frames: Array, facing: int, x: int, y: int, w: int) -> float:
    if facing > 4:
        x = w-1-x
        facing = 8-facing
    var r := Vector2(x+.5-w*.5,y+.5-w*.5)
    var sum := 0.0
    var weight := 0.0
    for j in range(5):
        var q := r.rotated((j-facing)*PI/4.0)+Vector2.ONE*(w*.5)
        var u := floori(q.x)
        var v := floori(q.y)
        if u<0 or v<0 or u>=w or v>=w: continue
        var index: int = frames[j][v*w+u]
        if index==0: continue
        var sample_weight := 2.0 if j==mini(facing,8-facing) else 1.0
        var level := .19
        if index in [13,122,132,133,134]: level = .095
        elif index>=144 and index<=150: level = .255
        sum += sample_weight*level
        weight += sample_weight
    return sum/maxf(1.0,weight)

func orient(a: Dictionary) -> void:
    if not a.has("indexed_team"): return
    var sector := posmod(roundi(float(a.heading)*4.0/PI)+2,8)
    if a.get("art_sector",-1) != sector:
        a.art_sector = sector
        a.visual.mesh = relief(a.kind,a.indexed_team,sector)
        if a.has("indexed_width"):
            a.sheet[0] = flat_view(a.kind,a.indexed_team,sector)
    # Cancel the parent heading at a source bearing. Interpolate only the residual.
    a.visual.rotation.y = (sector-2)*PI/4.0

func flat_view(kind: String, team: int, sector: int) -> ImageTexture:
    var key := "%s:%d:%d"%[kind,team,sector]
    if flats.has(key): return flats[key]
    var w := 24 if kind=="Harvester" else 16
    var raw: PackedByteArray
    if kind in STRUCTURES:
        var spec: Array = STRUCTURES[kind]
        w = spec[1]*16
        raw = building(spec[0],spec[1],spec[2])
    else: raw = frames_for(kind)[sector]
    var img := Image.create(w,int(raw.size()/float(w)),false,Image.FORMAT_RGBA8)
    for i in range(raw.size()):
        var code := raw[i]
        if code == 0: continue
        if code == 223: code = 169
        if code >= 144 and code <= 150: code += team-144
        img.set_pixel(i%w,int(i/float(w)),colors[code])
    var tex := ImageTexture.create_from_image(img)
    flats[key] = tex
    return tex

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
    if layout.size() < 54 or units.size() < 4: return false
    for id in range(127,208):
        if tile(id).is_empty(): return false
    for id in range(5,15):
        if sprite(id).is_empty(): return false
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
    if (group+1 < layout.decode_u16(0) and first+cols*rows > layout.decode_u16(group*2+2)) or (first+cols*rows)*2 > layout.size(): return result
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
    if width != (16 if id<10 else 24) or width != units[at+2]: return empty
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

# A map frame is a footprint, not a depth map. Heights are fractions of
# the footprint width. Centres and radii use the existing 16 px tile grid.
# Keep the landing pads, driveways and cast shadows at ground level.
static func _dome(x: float, y: float, cx: float, cy: float, radius: float,
        shoulder: float, rise: float) -> float:
    var dx := (x-cx)/radius
    var dy := (y-cy)/radius
    var rr := dx*dx + dy*dy
    if rr >= 1.0: return 0.0
    return shoulder + rise*sqrt(1.0-rr)

static func _vault(x: float, y: float, cx: float, cy: float, rx: float, ry: float,
        shoulder: float, rise: float) -> float:
    var u := (x-cx)/rx
    if absf(u) >= 1.0 or absf(y-cy) >= ry: return 0.0
    return shoulder + rise*sqrt(1.0-u*u)

static func _roof(kind: String, x: float, y: float) -> float:
    match kind:
        "Palace":
            var keep := _dome(x,y,13,15,12.7,.23,.26)
            for center in [Vector2(8,30),Vector2(25,6),Vector2(38,8),Vector2(33,28)]:
                keep = maxf(keep,_dome(x,y,center.x,center.y,6,.28,.12))
            return maxf(keep,.105 if y<35 or x<14 or x>27 else .025)
        "IX":
            return maxf(_dome(x,y,7,10,5.6,.17,.16),
                maxf(_dome(x,y,21,7,7.2,.235,.20),_dome(x,y,17,21,8,.18,.22)))
        "Spice Silo":
            return maxf(_dome(x,y,9,8,7.3,.37,.055),_dome(x,y,22,17,8,.37,.06))
        "Windtrap":
            var vent := _vault(x+y*.5,y,11,8,5.5,7,.16,.20)
            vent = maxf(vent,_vault(x+y*.5,y,27,8,5.5,7,.16,.20))
            return maxf(vent,_vault(x+y*.5,y,27,23,6,7,.16,.20))
        "Barracks":
            var barrack := _vault(x,y,7,6,5.7,5.2,.17,.08)
            return maxf(barrack,maxf(_vault(x,y,7,21,5.7,5.2,.17,.08),
                _vault(x,y,24,11,5.2,5.8,.205,.085)))
        "Refinery":
            if x>=32: return .037
            var tanks := maxf(_dome(x,y,8,19,6.8,.25,.075),_dome(x,y,23,12,7,.25,.075))
            return maxf(tanks,maxf(_dome(x,y,6,5,3.7,.24,.055),_dome(x,y,27,20,3.5,.23,.05)))
        "Starport":
            if x<32 and y>15: return .037
            var terminal := _dome(x,y,24,8,9,.142,.13)
            return maxf(terminal,maxf(_dome(x,y,41,5,4,.31,.05),_dome(x,y,40,21,4,.31,.05)))
        "WOR":
            var hall := _vault(x,y,11,9,5,4,.23,.064)
            return maxf(maxf(hall,_dome(x,y,25,22,6,.18,.13)),.134 if y<19 or x<19 else .04)
        "Outpost":
            if x<5 or x>=27 or y<4 or y>=23: return .032
            return maxf(.19,_dome(x,y,21,10,4.5,.30,.104))
        "Repair":
            if x>23 and x<44 and y<24: return _vault(x,y,34,12,10.1,12,.17,.12)
            if x>=3 and x<=24 and y>=16 and y<24: return .155
            return .082 if y<7 and x<21 else .032
        "Const Yard":
            if x<15 and y<12: return .295 if x<8 and y<7 else .19
            if x>=24 and y<13: return .233
            if x<14 and y>=16 and y<24: return .175
            return .109 if x>15 and y>19 and y<27 else .034
        "Light Fctry":
            if x>=22: return .275 if y>=5 and y<18 else .165
            if y<9: return .22 if x>12 else .145
            return .095 if y<19 else .036
        "Heavy Fctry":
            if x<25: return .255 if y<18 else .13
            if y<8: return .20
            return .093 if x>30 and x<43 and y<20 else .032
        "Hi-Tech":
            var labs := maxf(_dome(x,y,25,18,8.5,.21,.145),_dome(x,y,5,20,5,.16,.085))
            if x>=25 and y<15 and labs==0: return .037
            return maxf(labs,.16 if x<19 and y<16 else .09)
    return 0.0

static func _building_height(kind: String, x: int, y: int, index: int) -> float:
    # A cast shadow is on the ground even if it overlaps a roof profile.
    if index==122: return .022
    var roof := _roof(kind,x+.5,y+.5)
    # Adjacent texels share a roof level instead of growing a wall for
    # every change in palette brightness. Keep the full top surface colour.
    if roof>.04: return snappedf(roof,.0125)
    if index<64: return .022
    return roof if roof>0.0 else .07

static func _hull_height(kind: String, facing: int, x: int, y: int,
        width: int, index: int, sample: float) -> float:
    if index==122: return .008
    # Project into the same right-facing bearing for the eight hull frames.
    if facing>4:
        x = width-1-x
        facing = 8-facing
    var local := (Vector2(x+.5,y+.5)/float(width)-Vector2(.5,.5)).rotated((2-facing)*PI/4.0)
    var along := local.x
    var across := absf(local.y)
    var detail := (sample-.19)*.36
    if kind=="Harvester":
        var hopper := .29 + .085*clampf(1.0-absf(across-.04)*4,0,1)
        if along>.28: return .155+detail
        if across>.30: return .15+detail
        if along>.105: return .335+detail
        return hopper+detail
    var quad_bike := kind=="Quad"
    var wheel_x := absf(along) if quad_bike else -along
    if across>.145 and wheel_x>.13:
        return .185-.065*clampf(absf(wheel_x-.28)*6.0,0,1)+detail
    if along>.17: return .148+detail
    var cab := clampf(1.0-maxf(absf(along+.02)*3.5,across*4.1),0,1)
    return .19+(.145 if quad_bike else .17)*cab+detail

# Long drops would smear a single roof pixel down the entire wall.
# Add a recessed belt and plinth only where there is room below the eave.
func _side(st: SurfaceTool, a: Vector3, b: Vector3, bottom: float, ink: Color,
        structure: bool, panel: int) -> void:
    var upper := a.y
    var low := a
    var end := b
    low.y = bottom
    end.y = bottom
    if upper-bottom < .095 or bottom>.09:
        quad(st,a,b,end,low,ink)
        return
    var cap := a
    var edge := b
    cap.y = upper-.023
    edge.y = cap.y
    quad(st,a,b,edge,cap,ink)
    var plinth := low
    var rim := end
    plinth.y = bottom + (.038 if structure else .068)
    rim.y = plinth.y
    var base := Color(.105,.114,.144)
    var wall := ink.lerp(Color(.32,.31,.32),.23) if structure else ink
    if structure and bottom<.08 and cap.y>.173:
        var top := cap
        var far := edge
        top.y = .156
        far.y = .156
        var sill := top
        var back := far
        sill.y = .124
        back.y = .124
        quad(st,cap,edge,far,top,wall)
        quad(st,top,far,back,sill,wall.darkened(.12) if panel%4==0 else base)
        cap = sill
        edge = back
    quad(st,cap,edge,rim,plinth,wall.darkened(.17))
    quad(st,plinth,rim,end,low,wall.darkened(.48) if structure else base)

func relief(kind: String, faction: int, facing := 2) -> ArrayMesh:
    var key := "%s:%d:%d"%[kind,faction,facing]
    if models.has(key): return models[key]
    var structure := kind in STRUCTURES
    var width := 24 if kind=="Harvester" else 16
    var pixels: PackedByteArray
    var frames := []
    if structure:
        var spec: Array = STRUCTURES[kind]
        width = spec[1]*16
        pixels = building(spec[0],spec[1],spec[2])
        if pixels.is_empty(): return null
    else:
        frames = frames_for(kind)
        if frames.is_empty(): return null
        pixels = frames[facing]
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
            h = _building_height(kind,x,y,index)
        elif index != 0:
            h = _hull_height(kind,facing,x,y,width,index,fused_height(frames,facing,x,y,width))
            if index!=122: h = snappedf(h,.0125)
        heights.append(h)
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
                var side := ink.darkened(.23 if k%2==0 else .40)
                _side(st,corners[k+1],corners[k],below,side,structure,x if k%2==0 else y)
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
    if a.kind not in STRUCTURES and a.kind not in HULLS: return
    var team := 144 if house=="harkonnen" else (176 if house=="ordos" else 160)
    if live:
        team = team_from_sheet(str(a.get("indexed_sheet_key", "")))
        if team < 0: return
    elif not a.owned:
        team = 160 if team==144 else 144
    var movable: bool = a.kind in HULLS
    var sector := posmod(roundi(float(a.heading)*4.0/PI)+2,8) if movable else 2
    var mesh := relief(a.kind,team,sector)
    if mesh == null: return
    var part := MeshInstance3D.new()
    part.mesh = mesh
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
        var tex := flat_view(a.kind,team,sector)
        a.sprite.hframes = 1
        a.sprite.texture = tex
        a.sheet = [tex,1,null]
        a["indexed_width"] = tex.get_width()
    if movable:
        a["indexed_team"] = team
        a["art_sector"] = sector
        orient(a)
