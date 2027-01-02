# Run from the repository root: godot --headless --path godot --script res://relief_test.gd
# Optional: set DOON_TEST_PAK to a local DUNE.PAK to test real mesh data too.
extends SceneTree

const Art = preload("res://indexed_art.gd")
var failures := 0

func check(ok: bool, description: String) -> void:
    if not ok:
        push_error(description)
        failures += 1

func _initialize() -> void:
    for kind in Art.STRUCTURES:
        var spec: Array = Art.STRUCTURES[kind]
        var peak := 0.0
        for y in range(spec[2]*16):
            for x in range(spec[1]*16):
                var h := Art._building_height(kind,x,y,32)
                check(Art._building_height(kind,x,y,122)<.025,kind+" raised shadow")
                peak = maxf(peak,h)
                check(is_finite(h) and h>=0 and h<=.52,kind+" invalid height")
        check(peak>.21,kind+" lost its skyline")
    for pad in [["Starport",15,31],["Refinery",38,22],["Repair",29,29],["Hi-Tech",38,8]]:
        check(Art._building_height(pad[0],pad[1],pad[2],144)<.05,pad[0]+" blocked apron")
    for kind in Art.HULLS:
        var w := 24 if kind=="Harvester" else 16
        for f in range(8):
            var h := Art._hull_height(kind,f,w/2,w/2,w,144,.20)
            check(h>.27 and h<=.42,kind+" low cab")
            check(Art._hull_height(kind,f,w/2,w/2,w,122,.20)<.01,kind+" raised shadow")
            if f>4:
                var mirrored := Art._hull_height(kind,8-f,w-1-w/2,w/2,w,144,.20)
                check(is_equal_approx(h,mirrored),kind+" mirrored bearing differs")
    var source := OS.get_environment("DOON_TEST_PAK")
    if not source.is_empty():
        var art := Art.new()
        if not art.read_pak(source):
            push_error("Could not read test graphics")
            quit(1)
            return
        var count := 0
        for kind in Art.STRUCTURES.keys()+Art.HULLS.keys():
            for facing in (range(8) if kind in Art.HULLS else [2]):
                var bounds: AABB
                for team in [128,144,160,176,192,208]:
                    var mesh := art.relief(kind,team,facing)
                    if mesh==null:
                        check(false,kind+" absent")
                        continue
                    var aabb := mesh.get_aabb()
                    if team==128: bounds = aabb
                    check(bounds.is_equal_approx(aabb),kind+" faction geometry mismatch")
                    check(absf(aabb.position.y)<.0001 and aabb.size.y>.21 and aabb.size.y<=.52,kind+" vertical bounds")
                    check(mesh==art.relief(kind,team,facing),kind+" cache miss")
                    count += 1
        print(count," indexed meshes checked")
    print("Indexed relief: ",Art.STRUCTURES.size()," structures, ",Art.HULLS.size()," hull IDs, ",failures," failures")
    quit(1 if failures else 0)
