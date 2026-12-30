"""Render a 512 suit inventory picture from the kept rigged GLB."""
import os

import bpy
from mathutils import Vector

ROOT = r"L:\GitHub Projects\Astrosol Unreal Main"
GLB = os.path.join(ROOT, "assets", "art", "equipment", "suit", "suit_with_helmet_rig.glb")
OUT = os.path.join(ROOT, "assets", "art", "equipment", "suit", "suit_item.png")
WORK = os.path.join(ROOT, "temp", "_asset-dump", "suit", "raw", "suit_item_large.png")


def look_at(obj, target):
    direction = Vector(target) - obj.location
    obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=GLB)
    meshes = [obj for obj in bpy.data.objects if obj.type == "MESH" and not obj.name.startswith("Leak") and obj.name not in {"CrackLight", "CrackHeavy"}]
    low = Vector((1e9, 1e9, 1e9))
    high = Vector((-1e9, -1e9, -1e9))
    for obj in meshes:
        obj.hide_render = False
        for corner in obj.bound_box:
            world = obj.matrix_world @ Vector(corner)
            low = Vector((min(low.x, world.x), min(low.y, world.y), min(low.z, world.z)))
            high = Vector((max(high.x, world.x), max(high.y, world.y), max(high.z, world.z)))
    for obj in bpy.data.objects:
        if obj.type == "MESH" and obj not in meshes:
            obj.hide_render = True
    center = (low + high) * 0.5
    span = max((high - low).x, (high - low).y, (high - low).z)
    cam_data = bpy.data.cameras.new("IconCam")
    cam = bpy.data.objects.new("IconCam", cam_data)
    bpy.context.scene.collection.objects.link(cam)
    cam.data.type = "ORTHO"
    cam.data.ortho_scale = span * 1.18
    cam.location = center + Vector((span * 0.72, -span * 1.35, span * 0.28))
    look_at(cam, center)
    sun = bpy.data.lights.new("IconSun", "SUN")
    sun.energy = 3.2
    sun_obj = bpy.data.objects.new("IconSun", sun)
    bpy.context.scene.collection.objects.link(sun_obj)
    sun_obj.rotation_euler = (0.7, 0.2, 0.5)
    fill = bpy.data.lights.new("IconFill", "SUN")
    fill.energy = 0.8
    fill_obj = bpy.data.objects.new("IconFill", fill)
    bpy.context.scene.collection.objects.link(fill_obj)
    fill_obj.rotation_euler = (0.4, -0.6, -0.8)
    scene = bpy.context.scene
    scene.camera = cam
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 512
    scene.render.resolution_y = 512
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    os.makedirs(os.path.dirname(WORK), exist_ok=True)
    scene.render.filepath = WORK
    bpy.ops.render.render(write_still=True)
    image = bpy.data.images.load(WORK)
    image.filepath_raw = OUT
    image.file_format = "PNG"
    image.save()
    print("SUIT_ICON", OUT, os.path.getsize(OUT))


if __name__ == "__main__":
    main()
