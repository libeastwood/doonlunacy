"""Run in Blender with -b -P to rebuild the redistributable far-view sprites."""
import math
from pathlib import Path

import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1] / "godot"
SIDE = 64
ORTHO = 1.6


def bake(name, count):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(ROOT/"models"/(name+".glb")))
    parts = list(bpy.context.selected_objects)
    scene = bpy.context.scene
    root = bpy.data.objects.new("Vehicle heading", None)
    scene.collection.objects.link(root)
    for part in parts:
        if not part.parent:
            part.parent = root
    bpy.ops.object.camera_add(location=(0,-2.7,6))
    cam = bpy.context.object
    cam.rotation_euler = (Vector((0,0,.17))-cam.location).to_track_quat("-Z","Y").to_euler()
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = ORTHO
    scene.camera = cam
    bpy.ops.object.light_add(type="AREA",location=(-.8,-2,3))
    lamp = bpy.context.object
    lamp.rotation_euler = (-lamp.location).to_track_quat("-Z","Y").to_euler()
    lamp.data.energy = 180
    lamp.data.shape = "DISK"
    lamp.data.size = 2
    scene.world = bpy.data.worlds.new("Ambient")
    scene.world.color = (.45,.45,.45)
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 6
    scene.cycles.use_denoising = False
    scene.render.film_transparent = True
    scene.render.resolution_x = scene.render.resolution_y = SIDE
    scene.render.resolution_percentage = 100
    atlas = bpy.data.images.new(name,SIDE*count,SIDE,alpha=True)
    pixels = [0.0]*(SIDE*SIDE*count*4)
    # Save individual frames before reading them. Background rendering does
    # not expose Render Result pixels consistently across Blender versions.
    import tempfile
    with tempfile.TemporaryDirectory() as scratch:
        for i in range(count):
            root.rotation_euler.z = i*math.tau/8
            scene.render.filepath = str(Path(scratch)/f"{i}.png")
            bpy.ops.render.render(write_still=True)
            frame = bpy.data.images.load(scene.render.filepath)
            data = frame.pixels[:]
            for y in range(SIDE):
                offset = 4*SIDE*(y*count+i)
                pixels[offset:offset+4*SIDE] = data[4*SIDE*y:4*SIDE*(y+1)]
            bpy.data.images.remove(frame)
    atlas.pixels.foreach_set(pixels)
    out = ROOT/"sprites"
    out.mkdir(exist_ok=True)
    atlas.filepath_raw = str(out/(name+".png"))
    atlas.file_format = "PNG"
    atlas.save()


for model, headings in [("trike",8),("harvester",8),("windtrap",1),("refinery",1)]:
    bake(model,headings)
