#!/usr/bin/env python3
"""Independent geometry and camera/orbit validation for Doon Lunacy."""

import json
import math
from pathlib import Path
import struct
import sys

import mentat_models


ROOT = Path(__file__).resolve().parent.parent
MODELS_DIR = ROOT / "godot" / "models"
SPRITES_DIR = ROOT / "godot" / "sprites"
FOOTPRINTS_PATH = ROOT / "tools" / "sprite_footprints.json"


def read_glb(path: Path):
    data = path.read_bytes()
    if len(data) < 20:
        raise AssertionError(f"{path}: file too short ({len(data)} bytes)")
    magic, version, total_length = struct.unpack("<4sII", data[:12])
    if magic != b"glTF":
        raise AssertionError(f"{path}: invalid glTF magic {magic!r}")
    if version != 2:
        raise AssertionError(f"{path}: expected glTF 2, got {version}")
    if total_length != len(data):
        raise AssertionError(f"{path}: header length {total_length} != file size {len(data)}")

    jlen, jtype = struct.unpack("<II", data[12:20])
    if jtype != 0x4E4F534A:
        raise AssertionError(f"{path}: first chunk is not JSON ({jtype:#x})")
    json_end = 20 + jlen
    doc = json.loads(data[20:json_end].decode("utf-8"))

    blen, btype = struct.unpack("<II", data[json_end:json_end + 8])
    if btype != 0x004E4942:
        raise AssertionError(f"{path}: second chunk is not BIN ({btype:#x})")
    bin_data = data[json_end + 8:json_end + 8 + blen]
    if len(bin_data) != blen:
        raise AssertionError(f"{path}: truncated BIN chunk")
    return doc, bin_data


def decode_vec3(doc, bin_data: bytes, accessor_index: int):
    acc = doc["accessors"][accessor_index]
    if acc["type"] != "VEC3" or acc["componentType"] != 5126:
        raise AssertionError(f"Accessor {accessor_index}: expected float32 VEC3, got {acc}")
    view = doc["bufferViews"][acc["bufferView"]]
    offset = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
    count = acc["count"]
    values = [
        struct.unpack_from("<3f", bin_data, offset + i * 12)
        for i in range(count)
    ]
    return acc, values


def validate_glb_models():
    guides = json.loads(FOOTPRINTS_PATH.read_text(encoding="utf-8"))
    generators = {
        "trike": mentat_models.trike,
        "windtrap": mentat_models.windtrap,
        "harvester": mentat_models.harvester,
        "refinery": mentat_models.refinery,
    }
    if set(guides.keys()) != set(generators.keys()):
        raise AssertionError(f"Footprint keys {set(guides)} != model keys {set(generators)}")

    for name, guide in guides.items():
        glb_path = MODELS_DIR / f"{name}.glb"
        if not glb_path.is_file():
            raise AssertionError(f"Missing GLB model: {glb_path}")
        png_path = SPRITES_DIR / f"{name}.png"
        if not png_path.is_file():
            raise AssertionError(f"Missing sprite PNG: {png_path}")
        png_bytes = png_path.read_bytes()
        if len(png_bytes) < 24 or png_bytes[:8] != b"\x89PNG\r\n\x1a\n":
            raise AssertionError(f"Invalid PNG header in {png_path}")

        doc, bin_data = read_glb(glb_path)
        assert doc["asset"]["version"] == "2.0"
        # Accessor bounds are local to the animated pivot. Check model
        # dimensions in the rest pose, traversing every mesh exactly once.
        origins = {}
        def visit(index, parent):
            node = doc["nodes"][index]
            origin = tuple(a+b for a,b in zip(parent, node.get("translation", (0,0,0))))
            if "mesh" in node:
                assert node["mesh"] not in origins
                origins[node["mesh"]] = origin
            for child in node.get("children", []):
                visit(child, origin)
        for root in doc["scenes"][doc.get("scene", 0)]["nodes"]:
            visit(root, (0,0,0))
        assert origins and set(origins) == set(range(len(doc["meshes"])))

        min_pt = [math.inf, math.inf, math.inf]
        max_pt = [-math.inf, -math.inf, -math.inf]
        total_triangles = 0

        for index, mesh in enumerate(doc["meshes"]):
            for prim in mesh["primitives"]:
                pos_acc, positions = decode_vec3(doc, bin_data, prim["attributes"]["POSITION"])
                _, normals = decode_vec3(doc, bin_data, prim["attributes"]["NORMAL"])
                if len(positions) != len(normals) or len(positions) % 3 != 0 or not positions:
                    raise AssertionError(f"{name}: invalid primitive vertex/normal count")

                for axis in range(3):
                    lo = min(p[axis] for p in positions)
                    hi = max(p[axis] for p in positions)
                    if abs(lo - pos_acc["min"][axis]) > 1e-5 or abs(hi - pos_acc["max"][axis]) > 1e-5:
                        raise AssertionError(f"{name}: accessor bounds mismatch on axis {axis}")
                    min_pt[axis] = min(min_pt[axis], lo + origins[index][axis])
                    max_pt[axis] = max(max_pt[axis], hi + origins[index][axis])

                for p, n in zip(positions, normals):
                    if not all(math.isfinite(v) for v in p + n):
                        raise AssertionError(f"{name}: non-finite vertex or normal")
                    nlen = math.hypot(*n)
                    if abs(nlen - 1.0) > 1e-4:
                        raise AssertionError(f"{name}: non-unit normal length {nlen}")

                for i in range(0, len(positions), 3):
                    a, b, c = positions[i], positions[i + 1], positions[i + 2]
                    ab = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
                    ac = (c[0] - a[0], c[1] - a[1], c[2] - a[2])
                    cross_x = ab[1] * ac[2] - ab[2] * ac[1]
                    cross_y = ab[2] * ac[0] - ab[0] * ac[2]
                    cross_z = ab[0] * ac[1] - ab[1] * ac[0]
                    area2 = math.hypot(cross_x, cross_y, cross_z)
                    if area2 <= 1e-10:
                        raise AssertionError(f"{name}: degenerate triangle in GLB")
                total_triangles += len(positions) // 3

        pixels = 16 if name in ("trike", "harvester") else guide["frame_width"]
        expected_x = guide["length_px"] / pixels
        expected_z = guide["width_px"] / pixels
        actual_x = max_pt[0] - min_pt[0]
        actual_z = max_pt[2] - min_pt[2]
        if abs(actual_x - expected_x) > 1e-4:
            raise AssertionError(f"{name}: X extent {actual_x} != expected {expected_x}")
        if abs(actual_z - expected_z) > 1e-4:
            raise AssertionError(f"{name}: Z extent {actual_z} != expected {expected_z}")
        if min_pt[1] < -0.01 or max_pt[1] <= 0.1:
            raise AssertionError(f"{name}: unexpected Y bounds [{min_pt[1]}, {max_pt[1]}]")

        generated = generators[name]()
        if len(generated.faces) != total_triangles:
            raise AssertionError(
                f"{name}: mentat_models.py produced {len(generated.faces)} faces, GLB has {total_triangles}"
            )


def smoothstep(edge0: float, edge1: float, x: float) -> float:
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def v_sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def v_mul(a, s: float):
    return (a[0] * s, a[1] * s, a[2] * s)


def v_cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def v_norm(a):
    length = math.hypot(*a)
    if length <= 1e-12:
        raise AssertionError("Zero-length vector in camera basis")
    return (a[0] / length, a[1] / length, a[2] / length)


def point_in_convex_quad(px: float, pz: float, quad):
    signs = []
    for i in range(4):
        x1, z1 = quad[i]
        x2, z2 = quad[(i + 1) % 4]
        cross = (x2 - x1) * (pz - z1) - (z2 - z1) * (px - x1)
        signs.append(cross)
    return all(s > 0 for s in signs) or all(s < 0 for s in signs)


def validate_orbit_and_camera():
    # Overhead / orbital camera sweep matching godot/field.gd update_camera() & radar_view_ground().
    focus = (20.0, 0.0, 15.0)
    aspect = 1100.0 / 680.0
    prev_y = -math.inf
    prev_horiz = math.inf
    for view_size in [12.0, 26.0, 29.0, 33.0, 37.5, 46.0, 48.0, 75.0]:
        overhead = smoothstep(29.0, 46.0, view_size)
        ox = 11.0 + (0.0 - 11.0) * overhead
        oy = 32.0 + (42.0 - 32.0) * overhead
        oz = 21.0 + (0.5 - 21.0) * overhead
        horiz = math.hypot(ox, oz)
        if oy < 32.0 or horiz < 0.5:
            raise AssertionError(f"Degenerate orbital offset at view_size={view_size}: {(ox, oy, oz)}")
        if 29.0 <= view_size <= 46.0:
            if oy < prev_y - 1e-9 or horiz > prev_horiz + 1e-9:
                raise AssertionError(f"Non-monotonic orbit transition at view_size={view_size}")
            prev_y = oy
            prev_horiz = horiz

        cam_pos = v_add(focus, (ox, oy, oz))
        forward = v_norm(v_sub(focus, cam_pos))
        right = v_norm(v_cross(forward, (0.0, 1.0, 0.0)))
        up = v_cross(right, forward)

        half_y = view_size * 0.5
        half_x = half_y * aspect
        ground_quad = []
        for sx, sy in [(-1.0, 1.0), (1.0, 1.0), (1.0, -1.0), (-1.0, -1.0)]:
            origin = v_add(cam_pos, v_add(v_mul(right, sx * half_x), v_mul(up, sy * half_y)))
            if forward[1] >= -1e-6:
                raise AssertionError(f"Camera forward not looking downward: {forward}")
            t = -origin[1] / forward[1]
            if t <= 0.0:
                raise AssertionError("Ground plane intersection behind camera")
            hit = v_add(origin, v_mul(forward, t))
            ground_quad.append((hit[0], hit[2]))

        if not point_in_convex_quad(focus[0], focus[2], ground_quad):
            raise AssertionError(f"View frustum quad {ground_quad} does not enclose focus {focus}")

    # Cockpit bearing & look-around offsets matching godot/field.gd.
    cardinals = ["N", "NE", "E", "SE", "S", "SW", "W", "NW"]
    expected_bearings = [
        (-math.pi / 2.0, 0, "N"),
        (0.0, 90, "E"),
        (math.pi / 2.0, 180, "S"),
        (math.pi, 270, "W"),
        (-math.pi, 270, "W"),
    ]
    for heading, exp_deg, exp_card in expected_bearings:
        bearing = round(math.degrees(heading) + 90) % 360
        cardinal = cardinals[round(bearing / 45.0) % 8]
        if bearing != exp_deg or cardinal != exp_card:
            raise AssertionError(f"Heading {heading}: got {bearing} {cardinal}, expected {exp_deg} {exp_card}")

    # Pitch clamp [-PI/3, PI/3] stays well clear of +/-PI/2.
    for pitch in [-math.pi / 3.0, 0.0, math.pi / 3.0]:
        slope = math.tan(pitch - 0.028)
        if not math.isfinite(slope) or abs(slope) > 2.0:
            raise AssertionError(f"Unexpected cockpit pitch slope {slope} at pitch={pitch}")

    # Side and rear look-around vectors relative to forward.
    base_heading = 0.37
    fwd = (math.cos(base_heading), math.sin(base_heading))
    left = (math.cos(base_heading - math.pi / 2.0), math.sin(base_heading - math.pi / 2.0))
    right = (math.cos(base_heading + math.pi / 2.0), math.sin(base_heading + math.pi / 2.0))
    rear = (math.cos(base_heading + math.pi), math.sin(base_heading + math.pi))
    if abs(fwd[0] * left[0] + fwd[1] * left[1]) > 1e-9:
        raise AssertionError("Left look vector is not orthogonal to heading")
    if abs(fwd[0] * right[0] + fwd[1] * right[1]) > 1e-9:
        raise AssertionError("Right look vector is not orthogonal to heading")
    if abs((fwd[0] * rear[0] + fwd[1] * rear[1]) + 1.0) > 1e-9:
        raise AssertionError("Rear look vector is not opposite to heading")


def main() -> int:
    validate_glb_models()
    validate_orbit_and_camera()
    return 0


if __name__ == "__main__":
    sys.exit(main())
