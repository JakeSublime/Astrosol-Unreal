"""Rebuild the matter converter for Unreal: textured PBR, housing color, 512 picture."""
import os
import shutil

import bpy
import numpy as np
from mathutils import Vector

ROOT = r"L:\GitHub Projects\Astrosol Unreal Main"
DUMP = os.path.join(ROOT, "temp", "_asset-dump", "matter converter")
RAW = os.path.join(DUMP, "raw")
FIN = os.path.join(DUMP, "finished")
KEEP = os.path.join(ROOT, "assets", "art", "equipment", "matter converter")
BLEND = os.path.join(RAW, "matter_converter_test.blend")
TEX = os.path.join(RAW, "textures")
SIZE = 1024

HOUSING = (0.22, 0.24, 0.27)
METAL = (0.70, 0.74, 0.76)
GRIP = (0.08, 0.09, 0.10)
DARK = (0.10, 0.11, 0.12)
TOOL_NAMES = {
    "Barrel", "Body", "Bolt0", "Bolt1", "Bolt2", "Bolt3", "Bolt4", "Bore",
    "ChargeWindow", "Fin0", "Fin1", "Fin2", "Fin3", "Fin4", "GuardBar",
    "GuardStem", "Nozzle", "NozzleRing", "Pommel", "SidePlate", "Sleeve",
    "TopSpine", "Grip", "FingerGroove0", "FingerGroove1", "FingerGroove2",
}


def say(msg):
    print(msg, flush=True)


def save_rgba(path, rgba, srgb=True):
    rgba = np.clip(rgba, 0.0, 1.0).astype(np.float32)
    h, w, _ = rgba.shape
    img = bpy.data.images.new(os.path.basename(path), width=w, height=h, alpha=True)
    img.colorspace_settings.name = "sRGB" if srgb else "Non-Color"
    img.pixels = rgba[::-1].ravel().tolist()
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    return img


def fbm(h, w, seed, octaves=5, scale=8.0):
    rng = np.random.default_rng(seed)
    acc = np.zeros((h, w), dtype=np.float32)
    amp = 1.0
    total = 0.0
    for i in range(octaves):
        gh = max(2, int(scale * (2 ** i) * h / 256.0) + 2)
        gw = max(2, int(scale * (2 ** i) * w / 256.0) + 2)
        grid = rng.random((gh, gw)).astype(np.float32)
        ys = np.linspace(0, gh - 1, h, dtype=np.float32)
        xs = np.linspace(0, gw - 1, w, dtype=np.float32)
        y0 = np.floor(ys).astype(np.int32)
        x0 = np.floor(xs).astype(np.int32)
        y1 = np.clip(y0 + 1, 0, gh - 1)
        x1 = np.clip(x0 + 1, 0, gw - 1)
        fy = (ys - y0)[:, None]
        fx = (xs - x0)[None, :]
        n00 = grid[y0[:, None], x0[None, :]]
        n01 = grid[y0[:, None], x1[None, :]]
        n10 = grid[y1[:, None], x0[None, :]]
        n11 = grid[y1[:, None], x1[None, :]]
        n0 = n00 * (1 - fx) + n01 * fx
        n1 = n10 * (1 - fx) + n11 * fx
        acc += (n0 * (1 - fy) + n1 * fy) * amp
        total += amp
        amp *= 0.5
    return acc / total


def rgb_map(base, noise, wear=0.08):
    rgb = np.zeros((SIZE, SIZE, 4), dtype=np.float32)
    for i in range(3):
        rgb[:, :, i] = np.clip(base[i] * (0.92 + noise * 0.16) - wear * (noise ** 2), 0.0, 1.0)
    rgb[:, :, 3] = 1.0
    return rgb


def rough_map(base, noise, spread):
    val = np.clip(base + (noise - 0.5) * spread, 0.04, 0.98)
    out = np.zeros((SIZE, SIZE, 4), dtype=np.float32)
    out[:, :, 0] = val
    out[:, :, 1] = val
    out[:, :, 2] = val
    out[:, :, 3] = 1.0
    return out


def normal_map(noise, strength):
    dx = np.roll(noise, -1, axis=1) - np.roll(noise, 1, axis=1)
    dy = np.roll(noise, -1, axis=0) - np.roll(noise, 1, axis=0)
    nx = -dx * strength
    ny = dy * strength
    nz = np.ones_like(noise)
    length = np.sqrt(nx * nx + ny * ny + nz * nz)
    out = np.zeros((SIZE, SIZE, 4), dtype=np.float32)
    out[:, :, 0] = (-nx / length) * 0.5 + 0.5
    out[:, :, 1] = (ny / length) * 0.5 + 0.5
    out[:, :, 2] = (nz / length) * 0.5 + 0.5
    out[:, :, 3] = 1.0
    return out


def prepare(stem, base, rough, spread, nstr, seed, wear=0.08):
    noise = fbm(SIZE, SIZE, seed, octaves=5, scale=10.0)
    albedo = save_rgba(os.path.join(TEX, stem + "_albedo.png"), rgb_map(base, noise, wear), True)
    roughness = save_rgba(os.path.join(TEX, stem + "_rough.png"), rough_map(rough, noise, spread), False)
    normal = save_rgba(os.path.join(TEX, stem + "_normal.png"), normal_map(noise, nstr), False)
    return albedo, roughness, normal


def link_maps(mat, maps, metallic):
    albedo, rough, normal = maps
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = next(node for node in nt.nodes if node.type == "BSDF_PRINCIPLED")
    for node in list(nt.nodes):
        if node.type == "TEX_IMAGE":
            nt.nodes.remove(node)

    def image_node(image, non_color, y):
        node = nt.nodes.new("ShaderNodeTexImage")
        node.image = image
        node.location = (-420, y)
        if non_color:
            image.colorspace_settings.name = "Non-Color"
        return node

    alb = image_node(albedo, False, 200)
    rg = image_node(rough, True, 0)
    nm = image_node(normal, True, -200)
    nmap = nt.nodes.new("ShaderNodeNormalMap")
    nmap.location = (-160, -200)
    nt.links.new(alb.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(rg.outputs["Color"], bsdf.inputs["Roughness"])
    nt.links.new(nm.outputs["Color"], nmap.inputs["Color"])
    nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
    bsdf.inputs["Metallic"].default_value = metallic
    return mat


def look_at(obj, target):
    direction = Vector(target) - obj.location
    obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()


def tool_meshes():
    meshes = []
    for obj in bpy.data.objects:
        if obj.type != "MESH":
            continue
        if obj.name in TOOL_NAMES or obj.name.startswith("FingerGroove"):
            meshes.append(obj)
    return meshes


def main():
    os.makedirs(TEX, exist_ok=True)
    os.makedirs(FIN, exist_ok=True)
    os.makedirs(KEEP, exist_ok=True)
    if not os.path.isfile(BLEND):
        raise FileNotFoundError(BLEND)
    bpy.ops.wm.open_mainfile(filepath=BLEND)
    housing = bpy.data.materials.get("Housing") or bpy.data.materials.new("Housing")
    metal = bpy.data.materials.get("BodyMetal") or bpy.data.materials.new("BodyMetal")
    grip = bpy.data.materials.get("Grip") or bpy.data.materials.new("Grip")
    dark = bpy.data.materials.get("DarkMetal") or bpy.data.materials.new("DarkMetal")
    link_maps(housing, prepare("housing", HOUSING, 0.62, 0.22, 3.4, 11, 0.10), 0.18)
    link_maps(metal, prepare("body_metal", METAL, 0.38, 0.16, 2.2, 21, 0.04), 0.78)
    link_maps(grip, prepare("grip", GRIP, 0.86, 0.10, 2.8, 31, 0.02), 0.0)
    link_maps(dark, prepare("dark_metal", DARK, 0.46, 0.14, 2.4, 41, 0.05), 0.55)

    meshes = tool_meshes()
    if not meshes:
        names = sorted(obj.name for obj in bpy.data.objects if obj.type == "MESH")
        raise RuntimeError("converter rebuild found no tool meshes: " + ",".join(names))
    say("CONVERTER_MESHES " + ",".join(sorted(obj.name for obj in meshes)))

    for obj in bpy.data.objects:
        if obj.type == "MESH":
            obj.hide_render = obj not in meshes
            obj.hide_set(obj not in meshes)

    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 512
    scene.render.resolution_y = 512
    scene.render.film_transparent = True
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    cam = bpy.data.objects.get("IconCam")
    if cam is None:
        cam_data = bpy.data.cameras.new("IconCam")
        cam = bpy.data.objects.new("IconCam", cam_data)
        scene.collection.objects.link(cam)
    cam.data.type = "ORTHO"
    low = Vector((1e9, 1e9, 1e9))
    high = Vector((-1e9, -1e9, -1e9))
    for obj in meshes:
        for corner in obj.bound_box:
            world = obj.matrix_world @ Vector(corner)
            low = Vector((min(low.x, world.x), min(low.y, world.y), min(low.z, world.z)))
            high = Vector((max(high.x, world.x), max(high.y, world.y), max(high.z, world.z)))
    center = (low + high) * 0.5
    span = max((high - low).x, (high - low).y, (high - low).z)
    cam.data.ortho_scale = span * 1.25
    cam.location = center + Vector((span * 0.85, -span * 1.15, span * 0.55))
    look_at(cam, center)
    scene.camera = cam
    if bpy.data.objects.get("IconSun") is None:
        sun = bpy.data.lights.new("IconSun", "SUN")
        sun.energy = 3.0
        sun_obj = bpy.data.objects.new("IconSun", sun)
        scene.collection.objects.link(sun_obj)
        sun_obj.rotation_euler = (0.7, 0.2, 0.4)
    icon = os.path.join(FIN, "matter_converter_item.png")
    scene.render.filepath = icon
    bpy.ops.render.render(write_still=True)

    bpy.ops.object.select_all(action="DESELECT")
    for obj in meshes:
        obj.hide_set(False)
        obj.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    glb = os.path.join(FIN, "matter_converter.glb")
    bpy.ops.export_scene.gltf(
        filepath=glb,
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_yup=True,
        export_animations=False,
        export_materials="EXPORT",
        export_texcoords=True,
        export_normals=True,
    )
    shutil.copyfile(glb, os.path.join(KEEP, "matter_converter.glb"))
    shutil.copyfile(icon, os.path.join(KEEP, "matter_converter_item.png"))
    keep_tex = os.path.join(ROOT, "assets", "art", "_raw", "matter converter", "textures")
    os.makedirs(keep_tex, exist_ok=True)
    for name in os.listdir(TEX):
        shutil.copyfile(os.path.join(TEX, name), os.path.join(keep_tex, name))
    say("CONVERTER_DONE %s" % glb)


if __name__ == "__main__":
    main()
