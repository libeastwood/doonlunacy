"""Build editable low-poly interpretations of the Trike and Windtrap Mentat plates.

Coordinates are right-handed, Y up, vehicle nose along +X. The same triangles
feed the SDL cockpit renderer and the portable glTF 2.0 models.
"""
import argparse
import json
import math
from pathlib import Path
import struct

# sRGB swatches, named so that parts remain editable in a DCC application.
COLORS = {"sand": (190, 143, 101), "armor": (151, 107, 77), "rubber": (42, 40, 34),
          "tread": (61, 55, 45), "steel": (94, 83, 73), "glass": (53, 63, 65),
          "concrete": (152, 151, 168), "intake": (65, 64, 81), "rim": (184, 182, 195),
          "vents": (43, 43, 56), "lamp": (236, 205, 147)}


def subtract(a, b):
    return tuple(x-y for x, y in zip(a, b))


def cross(a, b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


class Mesh:
    def __init__(self):
        self.faces = []

    def solid(self, name, color, rings):
        # Convex cross-sections in matching order, closed at both ends.
        vertices = [p for ring in rings for p in ring]
        center = [sum(axis)/len(vertices) for axis in zip(*vertices)]
        polygons = [rings[0], rings[-1]]
        for a, b in zip(rings, rings[1:]):
            for i in range(len(a)):
                polygons.append([a[i-1], a[i], b[i], b[i-1]])
        for poly in polygons:
            for i in range(1, len(poly)-1):
                a, b, c = poly[0], poly[i], poly[i+1]
                normal = cross(subtract(b, a), subtract(c, a))
                if sum(n*v for n, v in zip(normal, subtract(a, center))) < 0:
                    b, c = c, b
                if math.hypot(*normal) > 1e-8:
                    self.faces.append((name, color, (a, b, c)))

    def hull(self, name, color, sections):
        # Each station specifies longitudinal position, half width, floor, roof.
        self.solid(name, color, [[(x,y,z) for y,z in
                   [(lo,-w),(hi,-w),(hi,w),(lo,w)]] for x,w,lo,hi in sections])

    def armor_shell(self, name, sections):
        rings = []
        for x, w, lo, hi in sections:
            bevel = min(.038, (hi-lo)*.26)
            rings.append([(x,y,z) for y,z in [
                (lo,-w*.84),(lo+bevel,-w),(hi-bevel,-w),(hi,-w*.80),
                (hi,w*.80),(hi-bevel,w),(lo+bevel,w),(lo,w*.84)]])
        self.solid(name, "sand", rings)

    def rod(self, name, color, start, end, radius, sides=8):
        delta = subtract(end,start)
        axis = tuple(v/math.hypot(*delta) for v in delta)
        tangent = cross(axis, (0,1,0) if abs(axis[1]) < .9 else (1,0,0))
        tangent = tuple(v/math.hypot(*tangent) for v in tangent)
        bitangent = cross(axis,tangent)
        rings = []
        for center in (start,end):
            ring = []
            for i in range(sides):
                angle = i*math.tau/sides
                ring.append(tuple(c + radius*(a*math.cos(angle)+b*math.sin(angle))
                                  for c,a,b in zip(center,tangent,bitangent)))
            rings.append(ring)
        self.solid(name,color,rings)

    def box(self, name, color, cx, cy, cz, sx, sy, sz):
        self.solid(name, color, [[(x, cy+y*sy/2, cz+z*sz/2)
                   for y,z in [(-1,-1),(1,-1),(1,1),(-1,1)]]
                   for x in [cx-sx/2, cx+sx/2]])

    def wheel(self, name, x, z, radius, width):
        for part, color, rings in [
            ("tire", "rubber", [(-.5,.83),(-.36,1),(.36,1),(.5,.83)]),
            ("hub", "steel", [(-.55,.26),(-.52,.46),(.52,.46),(.55,.26)])]:
            self.solid(name+" "+part, color, [[
                (x+r*radius*math.cos(i*math.tau/16), radius+r*radius*math.sin(i*math.tau/16),
                 z+w*width) for i in range(16)] for w,r in rings])
        for side in [-1,1]:
            outer = z+side*width*.55
            self.rod(name+" cap", "armor", (x,radius,outer),
                     (x,radius,outer+side*.008),radius*.18)
            for i in range(5):
                a = math.tau*i/5
                bx, by = x+radius*.32*math.cos(a), radius+radius*.32*math.sin(a)
                self.rod(name+" lug nuts","steel",(bx,by,outer-side*.004),
                         (bx,by,outer+side*.004),radius*.045,6)
        for i in range(16):
            a = math.tau*(i+.5)/16
            self.solid(name+" tread", "tread", [[
                (x+radius*r*math.cos(a+t), radius+radius*r*math.sin(a+t), z+w*width)
                for t,r in [(-.067,.97),(-.067,1.025),(.067,1.025),(.067,.97)]]
                for w in [-.34,.34]])


def trike():
    m = Mesh()
    for side in [-1,1]:
        m.wheel("port rear" if side < 0 else "starboard rear", -.27, side*.245, .162, .136)
    m.wheel("steering wheel", .32, 0, .132, .105)
    m.hull("chassis", "steel", [(-.43,.19,.14,.19),(.13,.17,.12,.19),(.39,.05,.15,.19)])
    m.armor_shell("armored body", [(-.45,.17,.19,.28),(-.29,.22,.18,.36),
           (-.14,.22,.18,.39),(.02,.17,.18,.36),(.16,.14,.18,.27),(.23,.08,.20,.24)])
    for s in [-1,1]:
        m.box("side grille", "steel", -.09,.285,s*.209,.17,.075,.025)
        for i in range(3):
            m.box("grille slat", "sand", -.09,.263+i*.023,s*.224,.15,.009,.01)
        m.rod("fork stanchion", "steel", (.24,.281,s*.072), (.32,.131,s*.072),.012)
        m.rod("fork slider", "armor", (.273,.218,s*.072), (.324,.125,s*.072),.019)
        m.rod("fork brace", "steel", (.176,.173,s*.11), (.309,.131,s*.077),.009)
    m.hull("gun cupola", "armor", [(.02,.07,.31,.35),(.08,.086,.30,.407),(.16,.06,.27,.373)])
    m.rod("steering head", "steel", (.24,.27,-.087), (.24,.27,.087),.017)
    m.box("engine cover", "armor", -.28,.358,0,.18,.042,.31)
    for i in range(5):
        m.box("engine cooling fins", "sand", -.346+i*.031,.382,0,.014,.012,.275)
    for s in [-1,1]:
        m.box("step rail", "steel", .06,.139,s*.185,.24,.012,.013)
        for x in [-.046,.157]:
            m.box("step bracket", "armor", x,.158,s*.178,.014,.044,.02)
    m.box("cupola hatch", "sand", .09,.403,0,.066,.015,.085)
    m.box("gun sight", "glass", .134,.364,0,.065,.022,.09)
    m.rod("barrel", "steel", (.11,.350,0), (.423,.350,0), .007)
    m.rod("barrel sleeve", "armor", (.13,.350,0), (.239,.350,0), .015)
    m.box("headlamp", "lamp", .234,.224,0,.014,.034,.075)
    return m


def windtrap():
    m = Mesh()
    m.box("foundation", "concrete", 0,.027,0,.98,.054,.95)
    for side in [-1,1]:
        z = side*.225
        # Tapering arched intake housings with a recessed, louvered mouth.
        arch = [(-.19,0),(-.183,.12),(-.135,.27),(-.06,.378),(0,.418),
                (.06,.378),(.135,.27),(.183,.12),(.19,0)]
        m.solid("arched housing", "concrete", [[(x,.054+y*k,z+w*k) for w,y in arch]
                for x,k in [(-.42,.52),(-.27,.85),(.20,1),(.32,.98)]])
        m.solid("intake throat", "vents", [[(x,.059+y*.9,z+w*.9) for w,y in arch]
                for x in [.3205,.325]])
        for i in range(10):
            h = .023+i*.032
            half = next(w0+(w1-w0)*(h-y0)/(y1-y0) for (w0,y0),(w1,y1)
                        in zip(arch,arch[1:]) if y0 <= h < y1)
            m.box("intake louver", "intake", .33,h+.056,z,.012,.012,abs(half)*1.73)
        m.box("ridge cap", "rim", .12,.473,z,.20,.017,.042)
        # Low side fan, visible behind the large intake in the reference.
        # Its axis runs across the foundation; blades sit inside the ring.
        fx, fy = -.29, .115
        outer = z+side*.215
        side_name = "port" if side < 0 else "starboard"
        m.rod(side_name+" fan casing","rim",(fx,fy,z+side*.08),(fx,fy,outer),.109,20)
        m.rod(side_name+" fan opening","vents",(fx,fy,outer),(fx,fy,outer+side*.004),.089,20)
        for blade in range(8):
            a = blade*math.tau/8
            profile = [(a,.022),(a+.09,.079),(a+.39,.079),(a+.47,.032)]
            m.solid(side_name+" fan blades","intake", [[(fx+r*math.cos(t),fy+r*math.sin(t),outer+side*d)
                    for t,r in profile] for d in [.005,.012]])
        m.rod(side_name+" fan hub","concrete",(fx,fy,outer),(fx,fy,outer+side*.020),.026,12)
        for x in [-.24,-.15,-.06]:
            m.box("service vent", "intake", x,.12,z+side*.158,.037,.06,.025)
    return m


def harvester():
    m = Mesh()
    # The Mentat plate looks almost directly into the broad collector mouth.
    m.armor_shell("hopper", [(-.54,.30,.16,.36),(-.45,.39,.14,.49),
                             (.24,.40,.14,.50),(.43,.37,.13,.41),(.50,.32,.14,.32)])
    for side in [-1,1]:
        z = side*.312
        outline = [(-.46,.09),(-.37,.027),(.31,.027),(.43,.095),(.40,.19),(-.38,.20)]
        m.solid("crawler track","rubber",[[(x,y,z+side*w) for x,y in outline] for w in [-.068,.068]])
        for idx, x in enumerate([-.32,-.17,-.02,.13,.28]):
            m.rod(f"road wheels {idx}","steel",(x,.108,z),(x,.108,z+side*.070),.068,12)
        for x in [-.30,-.15,0,.15]:
            m.box("hopper side ribs","armor",x,.32,side*.397,.022,.25,.012)
        m.box("forward guards","armor",.46,.245,side*.27,.076,.17,.13)
        m.box("marker light","glass",.481,.36,side*.263,.019,.020,.046)
    m.rod("collector drum","steel",(.49,.175,-.205),(.49,.175,.205),.065,14)
    for i in range(10):
        z = -.18+i*.04
        m.rod("collector teeth","armor",(.52,.18,z),(.553,.13,z+.012),.013,6)
    m.box("upper cab","armor",.20,.502,-.20,.20,.047,.21)
    m.box("cab slit","glass",.298,.502,-.20,.012,.019,.17)
    for i in range(5):
        m.box("roof vents","steel",-.27+i*.052,.497,.035,.018,.012,.27)
    return m


def refinery():
    m = Mesh()
    m.box("industrial foundation","concrete",0,.028,0,1,.056,.85)
    for x,z,r,h in [(-.32,-.24,.11,.37),(-.34,.04,.14,.44),(-.16,.23,.11,.26),(.34,-.22,.085,.32)]:
        m.rod("separator vessels","concrete",(x,.055,z),(x,h,z),r,16)
        for y in [.09,h-.028]:
            m.rod("tank bands","intake",(x,y,z),(x,y+.014,z),r*1.04,16)
        m.rod("separator caps","rim",(x,h,z),(x,h+.018,z),r*.92,16)
    for x in [-.015,.16]:
        for z in [-.13,.12]:
            m.box("gantry columns","steel",x,.282,z,.022,.45,.022)
        m.rod("gantry brace","intake",(x,.11,-.13),(x,.37,.12),.010,6)
    for y in [.22,.355,.49]:
        m.box("service platforms","intake",.075,y,0,.22,.017,.30)
    for z in [.02,.13,.24]:
        m.rod("exhaust stacks","concrete",(.35,.05,z),(.35,.53,z),.027,12)
        m.rod("stack rim","steel",(.35,.525,z),(.35,.55,z),.033,12)
    for z in [-.12,.10]:
        m.rod("overhead pipes","steel",(-.36,.32,z),(.34,.32,z),.015)
    m.rod("loading boom","intake",(.08,.34,.08),(-.19,.53,.28),.019)
    m.rod("loading hose","steel",(-.19,.53,.28),(-.19,.25,.31),.009)
    m.box("unloading apron","rim",.20,.061,.295,.34,.012,.17)
    return m


def quat_axis_angle(axis, angle):
    half = angle * 0.5
    s = math.sin(half)
    ax, ay, az = axis
    n = math.hypot(ax, ay, az) or 1.0
    return (ax / n * s, ay / n * s, az / n * s, math.cos(half))


def rig_spec(name):
    if name == "trike":
        return {
            "root": "trike_root",
            "default_node": "chassis_body",
            "nodes": [
                {"name": "chassis_body", "parent": "trike_root", "pivot": (0.0, 0.0, 0.0), "parts": []},
                {"name": "front_fork", "parent": "trike_root", "pivot": (0.24, 0.27, 0.0),
                 "parts": ["fork stanchion", "fork slider", "fork brace"]},
                {"name": "steering_wheel_axle", "parent": "front_fork", "pivot": (0.32, 0.132, 0.0),
                 "parts": ["steering wheel tire", "steering wheel hub", "steering wheel cap",
                           "steering wheel lug nuts", "steering wheel tread"]},
                {"name": "port_rear_wheel_axle", "parent": "trike_root", "pivot": (-0.27, 0.162, -0.245),
                 "parts": ["port rear tire", "port rear hub", "port rear cap",
                           "port rear lug nuts", "port rear tread"]},
                {"name": "starboard_rear_wheel_axle", "parent": "trike_root", "pivot": (-0.27, 0.162, 0.245),
                 "parts": ["starboard rear tire", "starboard rear hub", "starboard rear cap",
                           "starboard rear lug nuts", "starboard rear tread"]},
                {"name": "gun_turret", "parent": "trike_root", "pivot": (0.09, 0.35, 0.0),
                 "parts": ["gun cupola", "cupola hatch", "gun sight"]},
                {"name": "gun_barrel", "parent": "gun_turret", "pivot": (0.11, 0.35, 0.0),
                 "parts": ["barrel", "barrel sleeve"]},
            ],
            "animations": {
                "idle": [
                    ("gun_turret", "rotation", [(0.0, (0, 0, 0, 1)), (1.2, quat_axis_angle((0, 1, 0), 0.12)),
                                                (2.4, quat_axis_angle((0, 1, 0), -0.12)), (3.6, (0, 0, 0, 1))]),
                ],
                "drive": [
                    ("port_rear_wheel_axle", "rotation", [(t * 0.25, quat_axis_angle((0, 0, -1), t * math.tau * 0.25)) for t in range(5)]),
                    ("starboard_rear_wheel_axle", "rotation", [(t * 0.25, quat_axis_angle((0, 0, -1), t * math.tau * 0.25)) for t in range(5)]),
                    ("steering_wheel_axle", "rotation", [(t * 0.25, quat_axis_angle((0, 0, -1), t * math.tau * 0.25)) for t in range(5)]),
                ],
                "fire": [
                    ("gun_barrel", "translation", [(0.0, (0.02, 0.0, 0.0)), (0.06, (-0.06, 0.0, 0.0)), (0.28, (0.02, 0.0, 0.0))]),
                ],
            },
        }
    if name == "windtrap":
        return {
            "root": "windtrap_root",
            "default_node": "structure_body",
            "nodes": [
                {"name": "structure_body", "parent": "windtrap_root", "pivot": (0.0, 0.0, 0.0), "parts": []},
                {"name": "port_fan_rotor", "parent": "windtrap_root", "pivot": (-0.29, 0.115, -0.44),
                 "parts": ["port fan blades", "port fan hub"]},
                {"name": "starboard_fan_rotor", "parent": "windtrap_root", "pivot": (-0.29, 0.115, 0.44),
                 "parts": ["starboard fan blades", "starboard fan hub"]},
            ],
            "animations": {
                "idle": [
                    ("port_fan_rotor", "rotation", [(t * 0.35, quat_axis_angle((0, 0, 1), t * math.tau * 0.25)) for t in range(5)]),
                    ("starboard_fan_rotor", "rotation", [(t * 0.35, quat_axis_angle((0, 0, -1), t * math.tau * 0.25)) for t in range(5)]),
                ],
            },
        }
    if name == "harvester":
        wheel_xs = [-0.32, -0.17, -0.02, 0.13, 0.28]
        nodes = [
            {"name": "hull_body", "parent": "harvester_root", "pivot": (0.0, 0.0, 0.0), "parts": []},
            {"name": "collector_drum_axle", "parent": "harvester_root", "pivot": (0.49, 0.175, 0.0),
             "parts": ["collector drum", "collector teeth"]},
        ] + [
            {"name": f"road_wheel_axle_{idx}", "parent": "harvester_root", "pivot": (x, 0.108, 0.0),
             "parts": [f"road wheels {idx}"]}
            for idx, x in enumerate(wheel_xs)
        ]
        drive_tracks = [
            ("collector_drum_axle", "rotation", [(t * 0.25, quat_axis_angle((0, 0, -1), t * math.tau * 0.25)) for t in range(5)])
        ] + [
            (f"road_wheel_axle_{idx}", "rotation", [(t * 0.25, quat_axis_angle((0, 0, -1), t * math.tau * 0.25)) for t in range(5)])
            for idx in range(len(wheel_xs))
        ]
        return {
            "root": "harvester_root",
            "default_node": "hull_body",
            "nodes": nodes,
            "animations": {
                "idle": [
                    ("collector_drum_axle", "rotation", [(t * 0.75, quat_axis_angle((0, 0, -1), t * math.tau * 0.25)) for t in range(5)]),
                ],
                "drive": drive_tracks,
            },
        }
    if name == "refinery":
        return {
            "root": "refinery_root",
            "default_node": "structure_body",
            "nodes": [
                {"name": "structure_body", "parent": "refinery_root", "pivot": (0.0, 0.0, 0.0), "parts": []},
                {"name": "loading_crane", "parent": "refinery_root", "pivot": (0.08, 0.34, 0.08),
                 "parts": ["loading boom"]},
                {"name": "loading_hose_pivot", "parent": "loading_crane", "pivot": (-0.19, 0.53, 0.28),
                 "parts": ["loading hose"]},
            ],
            "animations": {
                "idle": [
                    ("loading_crane", "rotation", [(0.0, (0, 0, 0, 1)), (1.5, quat_axis_angle((0, 1, 0), 0.08)),
                                                   (3.0, quat_axis_angle((0, 1, 0), -0.08)), (4.5, (0, 0, 0, 1))]),
                    ("loading_hose_pivot", "rotation", [(0.0, (0, 0, 0, 1)), (1.5, quat_axis_angle((1, 0, 0), 0.06)),
                                                        (3.0, quat_axis_angle((1, 0, 0), -0.06)), (4.5, (0, 0, 0, 1))]),
                ],
            },
        }
    return None


def write_glb(name, mesh, sx, sz, path):
    data = bytearray()
    views, accessors, meshes, nodes = [], [], [], []
    materials = [{"name": k, "pbrMetallicRoughness": {
        "baseColorFactor": [((x/255+.055)/1.055)**2.4 for x in rgb]+[1],
        "metallicFactor": 0, "roughnessFactor": .85}} for k, rgb in COLORS.items()]

    def pad4():
        while len(data) % 4:
            data.append(0)

    def add_accessor(values, fmt, acc_type, bounds=False):
        pad4()
        offset = len(data)
        for v in values:
            if isinstance(v, (int, float)):
                data.extend(struct.pack(fmt, v))
            else:
                data.extend(struct.pack(fmt, *v))
        target = 34962 if acc_type == "VEC3" and bounds else None
        view = {"buffer": 0, "byteOffset": offset, "byteLength": len(data) - offset}
        if target is not None:
            view["target"] = target
        views.append(view)
        a = {"bufferView": len(views) - 1, "componentType": 5126, "count": len(values), "type": acc_type}
        if bounds:
            if acc_type == "SCALAR":
                a.update(min=[min(values)], max=[max(values)])
            else:
                a.update(min=list(map(min, zip(*values))), max=list(map(max, zip(*values))))
        accessors.append(a)
        return len(accessors) - 1

    spec = rig_spec(name)
    scale_vec = (sx, sx, sz)
    pivots = {spec["root"]: (0.0, 0.0, 0.0)}
    part_to_node = {}
    for entry in spec["nodes"]:
        px, py, pz = entry["pivot"]
        pivots[entry["name"]] = (px * scale_vec[0], py * scale_vec[1], pz * scale_vec[2])
        for part in entry["parts"]:
            part_to_node[part] = entry["name"]

    node_faces = {spec["root"]: []}
    for entry in spec["nodes"]:
        node_faces[entry["name"]] = []
    for part, material, face in mesh.faces:
        owner = part_to_node.get(part, spec["default_node"])
        node_faces[owner].append((part, material, face))

    node_indices = {}
    root_idx = 0
    nodes.append({"name": spec["root"], "children": []})
    node_indices[spec["root"]] = root_idx

    for entry in spec["nodes"]:
        nname = entry["name"]
        parent_idx = node_indices[entry["parent"]]
        px, py, pz = pivots[nname]
        ppx, ppy, ppz = pivots[entry["parent"]]
        node_def = {
            "name": nname,
            "translation": [px - ppx, py - ppy, pz - ppz],
        }
        # Keep independently culled parts beneath their animated rig pivot.
        groups = {}
        for face in node_faces[nname]:
            groups.setdefault(face[0], []).append(face)
        for part, faces in groups.items():
            primitives = []
            for color in COLORS:
                pos, norm = [], []
                for _, material, (a, b, c) in faces:
                    if material != color:
                        continue
                    n = cross(subtract(b, a), subtract(c, a))
                    ln = math.hypot(*n)
                    if ln <= 1e-8:
                        continue
                    norm.extend([tuple(k / ln for k in n)] * 3)
                    pos.extend([(v[0] - px, v[1] - py, v[2] - pz) for v in (a, b, c)])
                if pos:
                    primitives.append({
                        "attributes": {
                            "POSITION": add_accessor(pos, "<3f", "VEC3", True),
                            "NORMAL": add_accessor(norm, "<3f", "VEC3", False),
                        },
                        "material": list(COLORS).index(color),
                    })
            if primitives:
                node_def.setdefault("children", []).append(len(nodes))
                nodes.append({"name": part, "mesh": len(meshes)})
                meshes.append({"name": part, "primitives": primitives})
        idx = len(nodes)
        nodes.append(node_def)
        node_indices[nname] = idx
        nodes[parent_idx].setdefault("children", []).append(idx)

    animations = []
    for anim_name, tracks in spec.get("animations", {}).items():
        channels, samplers = [], []
        for target_node, path_type, keyframes in tracks:
            times = [kf[0] for kf in keyframes]
            values = [kf[1] for kf in keyframes]
            in_acc = add_accessor(times, "<f", "SCALAR", True)
            if path_type == "rotation":
                out_acc = add_accessor(values, "<4f", "VEC4", False)
            else:
                # Scale translation offsets by sx so local motion matches model scale.
                scaled_vals = [(v[0] * sx, v[1] * sx, v[2] * sz) for v in values]
                out_acc = add_accessor(scaled_vals, "<3f", "VEC3", False)
            sampler_idx = len(samplers)
            samplers.append({"input": in_acc, "interpolation": "LINEAR", "output": out_acc})
            channels.append({"sampler": sampler_idx, "target": {"node": node_indices[target_node], "path": path_type}})
        animations.append({"name": anim_name, "channels": channels, "samplers": samplers})

    doc = dict(
        asset={"version": "2.0", "generator": "doonlunacy-mentat-models"},
        scene=0,
        scenes=[{"nodes": [root_idx]}],
        nodes=nodes,
        meshes=meshes,
        materials=materials,
        accessors=accessors,
        bufferViews=views,
        buffers=[{"byteLength": len(data)}],
    )
    if animations:
        doc["animations"] = animations
    meta = json.dumps(doc, separators=(",", ":")).encode()
    meta += b" " * (-len(meta) % 4)
    pad4()
    path.write_bytes(struct.pack("<4sIII4s", b"glTF", 2, 28 + len(meta) + len(data), len(meta), b"JSON") +
                     meta + struct.pack("<I4s", len(data), b"BIN\0") + data)


def write_header(models, path):
    with path.open("w") as f:
        for name, mesh in models.items():
            print("static constexpr Triangle", name + "[] = {", file=f)
            for _, color, vertices in mesh.faces:
                coords = ", ".join("{" + ", ".join(f"{v:.6f}f" for v in p) + "}" for p in vertices)
                print("    {{" + coords + "}, {" + ", ".join(map(str, COLORS[color])) + "}},", file=f)
            print("};", file=f)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--header", type=Path)
    parser.add_argument("--glb-dir", type=Path)
    args = parser.parse_args()
    models = {"trike": trike(), "windtrap": windtrap(), "harvester": harvester(), "refinery": refinery()}
    # Horizontal extent comes from two native SHP headings; ICN bases use the
    # intact building frame. Height stays proportional to the Mentat profile.
    guides = json.loads(Path(__file__).with_name("sprite_footprints.json").read_text())
    scales = {}
    for name, mesh in models.items():
        guide = guides[name]
        points = [v for _, _, face in mesh.faces for v in face]
        length = max(v[0] for v in points) - min(v[0] for v in points)
        width = max(v[2] for v in points) - min(v[2] for v in points)
        pixels = 16 if name in ("trike", "harvester") else guide["frame_width"]
        sx = guide["length_px"] / (pixels * length)
        sz = guide["width_px"] / (pixels * width)
        scales[name] = (sx, sz)
        mesh.faces = [(part, material, [(x * sx, y * sx, z * sz) for x, y, z in face])
                      for part, material, face in mesh.faces]
    if args.header:
        write_header(models, args.header)
    if args.glb_dir:
        args.glb_dir.mkdir(parents=True, exist_ok=True)
        for name, mesh in models.items():
            sx, sz = scales[name]
            write_glb(name, mesh, sx, sz, args.glb_dir / (name + ".glb"))


if __name__ == "__main__":
    main()
