extends RefCounted
# Original low-poly field silhouettes. The IDs follow the four GLB rigs.
const TYPES := ["Carryall", "Frigate", "Ornithopter", "Deviator", "Devastator", "MCV", "Launcher", "Quad", "Raider", "Sandworm", "SiegeTank", "SonicTank", "Tank", "Fremen", "Infantry", "Saboteur", "Sardaukar", "Trooper", "CityAirplane", "Barracks", "ConstructionYard", "LightFactory", "HeavyFactory", "HighTechFactory", "Starport", "WOR", "Palace", "IX", "Radar", "RepairYard", "RocketTurret", "GunTurret", "Silo", "Wall", "Residential Zone", "Commercial Zone", "Industrial Zone", "Park", "Police Station", "Nuclear Plant", "Stadium", "Airport"]
const METAL := Color("58677b")
const ARMOR := Color("d2a264")
const DARK := Color("302f39")
const LIGHT := Color("f6dca5")
const GLASS := Color("47cbd1")
const SIGNAL := Color("dd5939")

static func piece(parent: Node3D, center: Vector3, size: Vector3, tint: Color, yaw := 0.0, drum := false) -> void:
    var part := MeshInstance3D.new()
    var surface := StandardMaterial3D.new()
    surface.albedo_color = tint
    if drum:
        var cylinder := CylinderMesh.new()
        cylinder.radial_segments = 8
        cylinder.rings = 0
        cylinder.height = 1
        part.mesh = cylinder
    else:
        part.mesh = BoxMesh.new()
    part.mesh.material = surface
    part.scale = size
    part.position = center
    part.rotation.y = yaw
    parent.add_child(part)

static func build(kind: String) -> Node3D:
    var body := Node3D.new()
    body.name = kind.replace(" ", "_")
    if kind in ["Carryall", "Frigate", "Ornithopter", "CityAirplane"]:
        piece(body, Vector3.ZERO, Vector3(.94,.16,.22), METAL)
        piece(body, Vector3(.25,.1,0), Vector3(.25,.12,.17), GLASS)
        for side in [-1, 1]:
            piece(body, Vector3(-.05,.05,.27*side), Vector3(.21,.05,.61), ARMOR, -.4*side)
            piece(body, Vector3(-.37,.11,.09*side), Vector3(.15,.17,.04), SIGNAL)
            if kind == "Ornithopter":
                piece(body, Vector3(.17,.1,.29*side), Vector3(.1,.04,.5), LIGHT, .32*side)
            elif kind != "CityAirplane":
                piece(body, Vector3(-.13,.1,.31*side), Vector3(.52,.18,.13), METAL)
        if kind == "Frigate":
            piece(body, Vector3(0,.1,0), Vector3(.63,.22,.42), DARK)
    elif kind in ["Infantry","Fremen","Saboteur","Sardaukar","Trooper"]:
        var uniform: Color = {"Infantry":ARMOR,"Fremen":METAL,"Saboteur":DARK,"Sardaukar":LIGHT,"Trooper":SIGNAL}[kind]
        for side in [-1,1]:
            piece(body, Vector3(.07*side,0,.1*side), Vector3(.27,.21,.13), DARK)
        piece(body, Vector3(0,.22,0), Vector3(.25,.32,.4), uniform)
        piece(body, Vector3(.03,.46,0), Vector3(.26,.2,.26), METAL, 0, true)
        piece(body, Vector3(.15,.47,0), Vector3(.06,.08,.21), GLASS)
        piece(body, Vector3(.23,.27,.19), Vector3(.56,.09,.1), DARK)
    elif kind == "Sandworm":
        for i in range(7):
            piece(body, Vector3(i*.13-.39,.1*sin(i*.8),.09*cos(i*.8)), Vector3(.25,.24,.32), ARMOR if i%2 else METAL, 0, true)
        piece(body, Vector3(.39,.14,0), Vector3(.18,.08,.22), DARK, 0, true)
    elif kind in ["Deviator","Devastator","MCV","Launcher","Quad","Raider","SiegeTank","SonicTank","Tank"]:
        var light := kind in ["Quad","Raider"]
        var width := .35 if light else .53
        piece(body, Vector3(-.07,.1,0), Vector3(.72,.19,width), ARMOR)
        for side in [-1,1]:
            if light:
                for x in [-.31,.22]:
                    piece(body, Vector3(x,0,width*.5*side), Vector3(.19,.23,.13), DARK)
            else:
                piece(body, Vector3(-.07,0,width*.5*side), Vector3(.82,.18,.15), DARK)
                piece(body, Vector3(-.07,.1,width*.5*side), Vector3(.74,.04,.16), METAL)
        if kind == "MCV":
            piece(body, Vector3(-.18,.25,0), Vector3(.48,.32,.46), LIGHT)
            piece(body, Vector3(.17,.2,0), Vector3(.17,.21,.38), GLASS)
        elif kind in ["Launcher","Deviator"]:
            for side in [-1,1]:
                piece(body, Vector3(-.08,.32,.12*side), Vector3(.54,.18,.17), SIGNAL if kind == "Launcher" else GLASS)
        else:
            piece(body, Vector3(-.08,.23,0), Vector3(.36,.19,width*.8), METAL, 0, not light)
            var twin := kind in ["Devastator","SiegeTank","Quad"]
            for z in ([-.085,.085] if twin else [0.0]):
                piece(body, Vector3(.29,.28,z), Vector3(.53,.08,.07), LIGHT if kind == "Devastator" else DARK)
            if kind == "SonicTank":
                piece(body, Vector3(.41,.29,0), Vector3(.11,.24,.36), GLASS)
    else:
        building(body, kind)
    return body

static func building(body: Node3D, kind: String) -> void:
    piece(body, Vector3.ZERO, Vector3(.86,.09,.86), METAL)
    match kind:
        "Wall":
            piece(body, Vector3(0,.15,0), Vector3(.85,.3,.25), ARMOR)
            for side in [-1,1]:
                piece(body, Vector3(.32*side,.2,0), Vector3(.17,.4,.37), LIGHT)
        "GunTurret","RocketTurret":
            piece(body, Vector3(0,.18,0), Vector3(.61,.31,.61), ARMOR, 0, true)
            for z in [-.1,.1]:
                piece(body, Vector3(.16,.38,z), Vector3(.62,.13,.13), SIGNAL if kind=="RocketTurret" else DARK)
        "Silo","Nuclear Plant":
            for x in [-.2,.2]:
                piece(body, Vector3(x,.26,0), Vector3(.36,.48,.36), LIGHT, 0, true)
                piece(body, Vector3(x,.51,0), Vector3(.3,.06,.3), SIGNAL if kind=="Nuclear Plant" else ARMOR, 0, true)
        "Park":
            piece(body, Vector3(0,.05,0), Vector3(.72,.05,.72), GLASS, 0, true)
            for x in [-.22,.22]:
                piece(body, Vector3(x,.17,.15), Vector3(.24,.28,.24), Color("568654"), 0, true)
        "Airport","Starport","Stadium","RepairYard":
            piece(body, Vector3(0,.065,0), Vector3(.54,.03,.72), DARK)
            for x in [-.32,.32]:
                piece(body, Vector3(x,.13,0), Vector3(.15,.21,.73), ARMOR)
            if kind == "Airport":
                piece(body, Vector3(.33,.29,-.22), Vector3(.14,.5,.14), GLASS)
            elif kind == "Stadium":
                piece(body, Vector3(0,.09,0), Vector3(.47,.03,.62), Color("639947"))
            elif kind == "RepairYard":
                piece(body, Vector3(0,.26,0), Vector3(.78,.08,.11), SIGNAL)
            else:
                piece(body, Vector3(0,.11,0), Vector3(.46,.06,.46), LIGHT, 0, true)
        "Radar","IX","HighTechFactory":
            piece(body, Vector3(0,.17,0), Vector3(.6,.29,.6), DARK, 0, true)
            piece(body, Vector3(0,.39,0), Vector3(.18,.22,.18), LIGHT)
            piece(body, Vector3(0,.52,0), Vector3(.53,.09,.42), GLASS if kind=="Radar" else SIGNAL, 0, kind!="IX")
        "Palace","ConstructionYard","Police Station":
            piece(body, Vector3(0,.16,0), Vector3(.67,.29,.63), ARMOR)
            for x in [-.28,.28]:
                for z in [-.28,.28]:
                    piece(body, Vector3(x,.24,z), Vector3(.18,.48,.18), LIGHT, 0, kind=="Palace")
            piece(body, Vector3(0,.34,0), Vector3(.33,.12,.33), GLASS if kind=="Police Station" else SIGNAL, 0, true)
        _:
            var floors := 3 if kind in ["Commercial Zone","HeavyFactory","Industrial Zone"] else 2
            for i in range(3):
                var h := .13*(floors-i%2)
                var x := (i-1)*.24
                piece(body, Vector3(x,h/2,0), Vector3(.21,h,.61), ARMOR)
                piece(body, Vector3(x,h+.02,0), Vector3(.16,.05,.43), GLASS if kind in ["Commercial Zone","Residential Zone"] else METAL)
            if kind == "Industrial Zone":
                piece(body, Vector3(-.24,.28,.13), Vector3(.13,.53,.13), SIGNAL, 0, true)
            if kind in ["HeavyFactory","Industrial Zone","LightFactory"]:
                piece(body, Vector3(.24,.33,-.22), Vector3(.11,.62,.11), DARK, 0, true)
            elif kind in ["Barracks","WOR"]:
                piece(body, Vector3(0,.19,.3), Vector3(.34,.21,.12), SIGNAL if kind=="WOR" else DARK)

# Low relief within one tile. Leave its border transparent so neighbouring
# native tiles, ownership and fog boundaries remain continuous.
static func relief(terrain: int) -> Node3D:
    var body := Node3D.new()
    var height: float = [.025, .095, .115, .31, .045, .075][terrain]
    var tint: Color = [Color("e9b67a"), Color("e1a867"), Color("93654f"),
        Color("855854"), Color("cb6234"), Color("a7482b")][terrain]
    var mesh := ArrayMesh.new()
    var vertices := PackedVector3Array()
    var indices := PackedInt32Array()
    for z in range(9):
        for x in range(9):
            var u := (x - 4) / 4.0
            var v := (z - 4) / 4.0
            var ridge := exp(-pow(v + .17*sin(u*4), 2)*7)
            var peak := maxf(0, 1 - absf(u + .15) - absf(v - .1))
            var h := ridge*(1-u*u) if terrain < 2 else peak + .09*sin(13*u + 5*v)
            vertices.append(Vector3(u*.42, h*height, v*(.16 if terrain == 0 else .36)))
            if x > 0 and z > 0:
                var i := z*9+x
                indices.append_array(PackedInt32Array([i-10,i-1,i,i-10,i,i-9]))
    var arrays := []
    arrays.resize(Mesh.ARRAY_MAX)
    arrays[Mesh.ARRAY_VERTEX] = vertices
    arrays[Mesh.ARRAY_INDEX] = indices
    mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
    var material := StandardMaterial3D.new()
    material.albedo_color = tint
    mesh.surface_set_material(0, material)
    var patch := MeshInstance3D.new()
    patch.mesh = mesh
    body.add_child(patch)
    return body
