"""Build a scatter-ready set of lunar surface rocks from the Imagine references.

Each rock is authored in meters, origin at the bottom center, with a flattened
base so it can sit on terrain. The rocks are dark volcanic basalt and breccia,
jagged and almost black, so they stand apart from the light gray regolith.
"""
import math
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Vector

PROJECT = r"L:\GitHub Projects\Astrosol Unreal Main"
ROOT = os.path.join(PROJECT, "assets", "art", "terrain", "surface_rocks")
REF = r"L:\GitHub Projects\Astrosol Unreal Main\temp\art_extras\surface_rocks\ref"
MESH_DIR = os.path.join(ROOT, "meshes")
TEX_DIR = os.path.join(ROOT, "textures")
PREVIEW_DIR = os.path.join(PROJECT, "temp", "_asset-dump", "rocks", "preview")
LOG_PATH = os.path.join(PROJECT, "temp", "game.log")
REGOLITH = os.path.join(PROJECT, "assets", "art", "voxels", "regolith", "regolith.png")

TEX_SIZE = 2048


def say(msg):
    print(msg, flush=True)


def log_failure(record_name, where, why):
    line = "moon rocks | {} | where={} | why={}\n".format(record_name, where, why)
    os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(line)
    say(line.strip())


def clear_scene():
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.delete(use_global=False)
    for block in (bpy.data.meshes, bpy.data.materials, bpy.data.images, bpy.data.cameras, bpy.data.lights):
        for item in list(block):
            block.remove(item)


def fade(t):
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0)


def hash3(ix, iy, iz, seed):
    n = np.sin(ix * 127.1 + iy * 311.7 + iz * 74.7 + seed * 19.19) * 43758.5453
    return n - np.floor(n)


def value_noise(points, seed):
    x = points[:, 0]
    y = points[:, 1]
    z = points[:, 2]
    x0 = np.floor(x)
    y0 = np.floor(y)
    z0 = np.floor(z)
    fx = fade(x - x0)
    fy = fade(y - y0)
    fz = fade(z - z0)
    n000 = hash3(x0, y0, z0, seed)
    n100 = hash3(x0 + 1, y0, z0, seed)
    n010 = hash3(x0, y0 + 1, z0, seed)
    n110 = hash3(x0 + 1, y0 + 1, z0, seed)
    n001 = hash3(x0, y0, z0 + 1, seed)
    n101 = hash3(x0 + 1, y0, z0 + 1, seed)
    n011 = hash3(x0, y0 + 1, z0 + 1, seed)
    n111 = hash3(x0 + 1, y0 + 1, z0 + 1, seed)
    nx00 = n000 * (1 - fx) + n100 * fx
    nx10 = n010 * (1 - fx) + n110 * fx
    nx01 = n001 * (1 - fx) + n101 * fx
    nx11 = n011 * (1 - fx) + n111 * fx
    nxy0 = nx00 * (1 - fy) + nx10 * fy
    nxy1 = nx01 * (1 - fy) + nx11 * fy
    return nxy0 * (1 - fz) + nxy1 * fz


def fbm(points, seed, octaves=5):
    total = np.zeros(len(points), dtype=np.float32)
    amp = 0.5
    freq = 1.0
    norm = 0.0
    for i in range(octaves):
        total += (value_noise(points * freq, seed + i * 17.0) * 2.0 - 1.0) * amp
        norm += amp
        amp *= 0.5
        freq *= 2.03
    return total / max(norm, 1e-6)


def load_image_rgb(path):
    img = bpy.data.images.load(path)
    w, h = img.size
    px = np.array(img.pixels[:], dtype=np.float32).reshape((h, w, 4))
    rgb = px[::-1, :, :3].copy()
    bpy.data.images.remove(img)
    return rgb


def save_rgb(rgb, path):
    rgb = np.clip(rgb, 0.0, 1.0).astype(np.float32)
    h, w, _ = rgb.shape
    buf = np.zeros((h, w, 4), dtype=np.float32)
    buf[:, :, :3] = rgb
    buf[:, :, 3] = 1.0
    img = bpy.data.images.new(os.path.basename(path), width=w, height=h, alpha=True, float_buffer=False)
    img.pixels.foreach_set(buf[::-1].ravel())
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)
    say("wrote " + path)


def save_gray(gray, path):
    save_rgb(np.repeat(np.clip(gray, 0.0, 1.0)[:, :, None], 3, axis=2), path)


def resize_rgb(rgb, size):
    h, w, _ = rgb.shape
    ys = np.linspace(0, h - 1, size)
    xs = np.linspace(0, w - 1, size)
    y0 = np.floor(ys).astype(np.int32)
    x0 = np.floor(xs).astype(np.int32)
    y1 = np.minimum(y0 + 1, h - 1)
    x1 = np.minimum(x0 + 1, w - 1)
    wy = (ys - y0).astype(np.float32)[:, None, None]
    wx = (xs - x0).astype(np.float32)[None, :, None]
    top = rgb[y0][:, x0] * (1.0 - wx) + rgb[y0][:, x1] * wx
    bot = rgb[y1][:, x0] * (1.0 - wx) + rgb[y1][:, x1] * wx
    return top * (1.0 - wy) + bot * wy


def box_blur(gray, radius):
    if radius <= 0:
        return gray
    kernel = np.ones(radius * 2 + 1, dtype=np.float32)
    kernel /= kernel.sum()
    pad = np.pad(gray, ((0, 0), (radius, radius)), mode="wrap")
    tmp = np.apply_along_axis(lambda row: np.convolve(row, kernel, mode="valid"), 1, pad)
    pad = np.pad(tmp, ((radius, radius), (0, 0)), mode="wrap")
    return np.apply_along_axis(lambda col: np.convolve(col, kernel, mode="valid"), 0, pad)


def flatten_lighting(rgb):
    lum = rgb.mean(axis=2)
    blur = box_blur(lum, 48)
    scale = (lum.mean() / np.maximum(blur, 0.04))[:, :, None]
    flat = np.clip(rgb * scale, 0.0, 1.0)
    return flat


def darken_volcanic(rgb):
    # Keep the rock almost black so it reads against the light gray ground.
    lum = rgb.mean(axis=2, keepdims=True)
    dark = rgb * 0.42 + lum * 0.08
    dark = np.clip(dark, 0.015, 0.22)
    return dark.astype(np.float32)


def lift_albedo(rgb, rng, target=0.05):
    # Mean linear albedo. 0.006 left the rocks black under the flashlight.
    rgb = rgb * 0.84 + rgb.mean(axis=2, keepdims=True) * 0.16
    c = rgb.astype(np.float64)
    lin = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)
    lum = lin @ np.array([0.2126, 0.7152, 0.0722])
    rel = np.maximum(lum, 1e-4) / lum.mean()
    shaped = 0.35 + 0.65 * np.power(rel, 0.85)
    shaped /= shaped.mean()
    new_lum = shaped * target
    knee = target * 2.5
    new_lum = np.where(new_lum > knee, knee + (new_lum - knee) * 0.3, new_lum)
    chroma = np.clip(lin / np.maximum(lum, 1e-4)[:, :, None], 0.7, 1.3)
    c = np.clip(chroma * new_lum[:, :, None], 0.0, 1.0)
    out = np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)
    return np.clip(np.round(out * 255 + rng.uniform(-0.5, 0.5, out.shape)) / 255, 0, 1)


def height_from_albedo(rgb):
    lum = rgb.mean(axis=2)
    blur = box_blur(lum, 2)
    height = 1.0 - blur
    height = (height - height.min()) / max(height.max() - height.min(), 1e-5)
    return height.astype(np.float32)


def normal_from_height(height, strength=7.5):
    dx = np.zeros_like(height)
    dy = np.zeros_like(height)
    dx[:, 1:-1] = (height[:, 2:] - height[:, :-2]) * 0.5
    dy[1:-1, :] = (height[2:, :] - height[:-2, :]) * 0.5
    dx[:, 0] = height[:, 1] - height[:, 0]
    dx[:, -1] = height[:, -1] - height[:, -2]
    dy[0, :] = height[1, :] - height[0, :]
    dy[-1, :] = height[-1, :] - height[-2, :]
    nx = -dx * strength
    ny = -dy * strength
    nz = np.ones_like(height)
    length = np.sqrt(nx * nx + ny * ny + nz * nz)
    normal = np.stack((nx / length, ny / length, nz / length), axis=2)
    return normal * 0.5 + 0.5


def roughness_from_height(height):
    rough = 0.78 + height * 0.18
    return np.clip(rough, 0.72, 0.98)


def make_textures():
    os.makedirs(TEX_DIR, exist_ok=True)
    sets = (
        ("basalt", os.path.join(REF, "moon_rock_albedo_volcanic.jpg")),
        ("breccia", os.path.join(REF, "moon_rock_albedo_volcanic_breccia.jpg")),
    )
    rng = np.random.default_rng(7)
    for name, src in sets:
        flat = flatten_lighting(resize_rgb(load_image_rgb(src), TEX_SIZE))
        height = height_from_albedo(darken_volcanic(flat))
        rgb = lift_albedo(flat, rng)
        say("{} albedo mean {}".format(name, rgb.mean(axis=(0, 1))))
        save_rgb(rgb, os.path.join(TEX_DIR, "T_MoonRock_{}_A.png".format(name)))
        save_rgb(normal_from_height(height), os.path.join(TEX_DIR, "T_MoonRock_{}_N.png".format(name)))
        save_gray(roughness_from_height(height), os.path.join(TEX_DIR, "T_MoonRock_{}_R.png".format(name)))


def new_mesh_object(name, verts, faces):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], faces)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    return obj


def ico_mesh(subdiv):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=subdiv, radius=1.0, location=(0, 0, 0))
    obj = bpy.context.active_object
    mesh = obj.data
    verts = np.array([v.co[:] for v in mesh.vertices], dtype=np.float32)
    faces = [tuple(p.vertices) for p in mesh.polygons]
    bpy.data.objects.remove(obj, do_unlink=True)
    bpy.data.meshes.remove(mesh)
    return verts, faces


def cube_mesh(cuts):
    bpy.ops.mesh.primitive_cube_add(size=2.0, location=(0, 0, 0))
    obj = bpy.context.active_object
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.subdivide(number_cuts=cuts)
    bpy.ops.object.mode_set(mode="OBJECT")
    mesh = obj.data
    verts = np.array([v.co[:] for v in mesh.vertices], dtype=np.float32)
    faces = [tuple(p.vertices) for p in mesh.polygons]
    bpy.data.objects.remove(obj, do_unlink=True)
    bpy.data.meshes.remove(mesh)
    return verts, faces


def chip_corners(verts, seed, amount):
    rng = np.random.RandomState(seed)
    center = verts.mean(axis=0)
    local = verts - center
    radius = np.linalg.norm(local, axis=1)
    corner = radius > np.percentile(radius, 82)
    jitter = rng.uniform(0.55, 1.0, size=corner.sum()).astype(np.float32)
    verts[corner] = center + local[corner] * (1.0 - amount * jitter)[:, None]
    return verts


def normalize_shape(verts, scale):
    verts = verts * np.array(scale, dtype=np.float32)
    return verts


def displace(verts, seed, amount, freq):
    dirs = verts / np.maximum(np.linalg.norm(verts, axis=1, keepdims=True), 1e-6)
    n = fbm(verts * freq, seed, octaves=5)
    return verts + dirs * (n[:, None] * amount)


def cut_planes(verts, seed, count, keep, side_only=False):
    rng = np.random.RandomState(seed)
    for _ in range(count):
        normal = rng.normal(size=3).astype(np.float32)
        if side_only:
            # Keep boulder cuts on the sides so a plane does not slice the top off.
            normal[2] *= 0.22
        normal /= max(np.linalg.norm(normal), 1e-6)
        dist = keep * (0.55 + 0.35 * rng.rand())
        proj = verts @ normal
        mask = proj > dist
        verts[mask] -= normal * (proj[mask] - dist)[:, None]
    return verts


def punch_vesicles(verts, seed, count, radius, depth):
    rng = np.random.RandomState(seed)
    if count <= 0:
        return verts
    center = verts.mean(axis=0)
    dirs = verts - center
    dirs /= np.maximum(np.linalg.norm(dirs, axis=1, keepdims=True), 1e-6)
    centers = []
    for _ in range(count * 4):
        if len(centers) >= count:
            break
        idx = rng.randint(0, len(verts))
        if verts[idx, 2] < np.percentile(verts[:, 2], 16):
            continue
        centers.append(verts[idx].copy())
    for pit in centers:
        delta = verts - pit
        dist = np.linalg.norm(delta, axis=1)
        r = radius * (0.55 + 0.9 * rng.rand())
        fall = np.clip(1.0 - dist / r, 0.0, 1.0)
        # A steep bowl reads as a real vesicle instead of a soft dent.
        fall = np.power(fall, 0.55)
        verts -= dirs * (fall[:, None] * depth * (0.75 + 0.7 * rng.rand()))
    return verts


def clamp_spikes(verts, max_factor=1.16):
    center = verts.mean(axis=0)
    local = verts - center
    radius = np.linalg.norm(local, axis=1)
    limit = float(np.percentile(radius, 93) * max_factor)
    mask = radius > limit
    if np.any(mask):
        verts[mask] = center + local[mask] * (limit / np.maximum(radius[mask], 1e-6))[:, None]
    return verts


def flatten_base(verts, amount=0.22):
    zmin = verts[:, 2].min()
    zmax = verts[:, 2].max()
    cut = zmin + (zmax - zmin) * amount
    mask = verts[:, 2] < cut
    verts[mask, 2] = cut
    return verts


def sit_on_ground(verts):
    verts[:, 0] -= 0.5 * (verts[:, 0].min() + verts[:, 0].max())
    verts[:, 1] -= 0.5 * (verts[:, 1].min() + verts[:, 1].max())
    verts[:, 2] -= verts[:, 2].min()
    return verts


def mesh_arrays(obj):
    verts = np.array([v.co[:] for v in obj.data.vertices], dtype=np.float32)
    faces = [tuple(p.vertices) for p in obj.data.polygons]
    return verts, faces


def replace_mesh(obj, verts, faces):
    mesh = bpy.data.meshes.new(obj.name + "_edit")
    mesh.from_pydata(verts.tolist(), [], faces)
    mesh.update()
    old = obj.data
    obj.data = mesh
    bpy.data.meshes.remove(old)


def voxel_remesh(obj, voxel_size):
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    obj.data.remesh_voxel_size = voxel_size
    obj.data.remesh_voxel_adaptivity = 0.0
    bpy.ops.object.voxel_remesh()


def strip_long_faces(obj, max_edge):
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="DESELECT")
    bpy.ops.object.mode_set(mode="OBJECT")
    mesh = obj.data
    for edge in mesh.edges:
        a = mesh.vertices[edge.vertices[0]].co
        b = mesh.vertices[edge.vertices[1]].co
        if (a - b).length > max_edge:
            edge.select = True
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.delete(type="EDGE_FACE")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.fill_holes(sides=12)
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")


def cleanup_mesh(obj):
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.delete_loose()
    bpy.ops.mesh.dissolve_degenerate()
    bpy.ops.mesh.fill_holes(sides=10)
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")


def apply_object_ops(obj, decimate_ratio):
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    cleanup_mesh(obj)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.02)
    bpy.ops.object.mode_set(mode="OBJECT")
    mod = obj.modifiers.new("decimate", "DECIMATE")
    mod.ratio = decimate_ratio
    bpy.ops.object.modifier_apply(modifier=mod.name)
    # normals_make_consistent sometimes turns a whole rock inside out.
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    if bm.calc_volume(signed=True) < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces[:])
        bm.to_mesh(obj.data)
        log_failure("Moon rock was inside out", "apply_object_ops", obj.name + " faces flipped outward")
    bm.free()
    bpy.ops.object.shade_smooth()
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.edges_select_sharp(sharpness=math.radians(38.0))
    bpy.ops.mesh.mark_sharp()
    bpy.ops.object.mode_set(mode="OBJECT")
    obj.data.update()


def make_material(name, albedo_path):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    tex = nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(albedo_path)
    links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.9
    bsdf.inputs["Metallic"].default_value = 0.0
    links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def export_glb(obj, path):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(
        filepath=path,
        export_format="GLB",
        use_selection=True,
        export_apply=True,
        export_texcoords=True,
        export_normals=True,
        export_materials="NONE",
    )
    say("wrote " + path)


def render_preview(obj, path):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 768
    scene.render.resolution_y = 768
    scene.view_settings.view_transform = "Standard"
    scene.render.filepath = path
    scene.render.image_settings.file_format = "PNG"
    cam_data = bpy.data.cameras.new("preview_cam")
    cam = bpy.data.objects.new("preview_cam", cam_data)
    bpy.context.collection.objects.link(cam)
    scene.camera = cam
    extent = max(obj.dimensions)
    cam.location = (extent * 1.7, -extent * 2.1, extent * 1.25)
    direction = Vector((0.0, 0.0, extent * 0.35)) - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    sun_data = bpy.data.lights.new("preview_sun", "SUN")
    sun_data.energy = 16.0
    sun = bpy.data.objects.new("preview_sun", sun_data)
    bpy.context.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(48.0), math.radians(12.0), math.radians(35.0))
    world = bpy.data.worlds.new("preview_world")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.42, 0.40, 0.36, 1.0)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.35
    scene.world = world
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(cam, do_unlink=True)
    bpy.data.objects.remove(sun, do_unlink=True)
    bpy.data.cameras.remove(cam_data)
    bpy.data.lights.remove(sun_data)
    bpy.data.worlds.remove(world)
    say("preview " + path)


ROCKS = (
    {
        "name": "moon_rock_basalt_block",
        "kind": "cube",
        "cuts": 28,
        "scale": (0.42, 0.36, 0.34),
        "seed": 11,
        "noise": 0.13,
        "freq": 2.1,
        "chip": 0.22,
        "cuts_n": 6,
        "keep": 0.80,
        "vesicles": 56,
        "ves_r": 0.08,
        "ves_d": 0.034,
        "micro": 70,
        "flatten": 0.16,
        "decimate": 0.34,
        "mat": "basalt",
    },
    {
        "name": "moon_rock_basalt_lump",
        "kind": "ico",
        "subdiv": 6,
        "scale": (0.38, 0.34, 0.30),
        "seed": 23,
        "noise": 0.22,
        "freq": 2.3,
        "chip": 0.0,
        "cuts_n": 4,
        "keep": 0.86,
        "vesicles": 78,
        "ves_r": 0.075,
        "ves_d": 0.032,
        "micro": 90,
        "flatten": 0.18,
        "decimate": 0.32,
        "mat": "basalt",
    },
    {
        "name": "moon_rock_basalt_slab",
        "kind": "cube",
        "cuts": 26,
        "scale": (0.55, 0.40, 0.16),
        "seed": 37,
        "noise": 0.09,
        "freq": 2.5,
        "chip": 0.18,
        "cuts_n": 5,
        "keep": 0.84,
        "vesicles": 64,
        "ves_r": 0.065,
        "ves_d": 0.022,
        "micro": 80,
        "flatten": 0.14,
        "decimate": 0.34,
        "mat": "basalt",
    },
    {
        "name": "moon_rock_basalt_cobble",
        "kind": "ico",
        "subdiv": 6,
        "scale": (0.16, 0.14, 0.12),
        "seed": 41,
        "noise": 0.16,
        "freq": 2.8,
        "chip": 0.0,
        "cuts_n": 3,
        "keep": 0.88,
        "vesicles": 54,
        "ves_r": 0.04,
        "ves_d": 0.016,
        "micro": 60,
        "flatten": 0.20,
        "decimate": 0.34,
        "mat": "basalt",
    },
    {
        "name": "moon_rock_breccia_wedge",
        "kind": "cube",
        "cuts": 26,
        "scale": (0.36, 0.30, 0.40),
        "seed": 53,
        "noise": 0.14,
        "freq": 2.2,
        "chip": 0.24,
        "cuts_n": 5,
        "keep": 0.82,
        "vesicles": 22,
        "ves_r": 0.06,
        "ves_d": 0.02,
        "micro": 40,
        "flatten": 0.16,
        "decimate": 0.34,
        "mat": "breccia",
    },
    {
        "name": "moon_rock_breccia_lump",
        "kind": "ico",
        "subdiv": 6,
        "scale": (0.40, 0.33, 0.34),
        "seed": 67,
        "noise": 0.24,
        "freq": 2.4,
        "chip": 0.0,
        "cuts_n": 4,
        "keep": 0.88,
        "vesicles": 28,
        "ves_r": 0.065,
        "ves_d": 0.022,
        "micro": 50,
        "flatten": 0.10,
        "decimate": 0.32,
        "mat": "breccia",
    },
    {
        "name": "moon_rock_basalt_fracture",
        "kind": "cube",
        "cuts": 28,
        "scale": (0.68, 0.58, 0.62),
        "seed": 79,
        "noise": 0.14,
        "freq": 1.9,
        "chip": 0.20,
        "cuts_n": 8,
        "keep": 0.74,
        "vesicles": 48,
        "ves_r": 0.095,
        "ves_d": 0.036,
        "micro": 70,
        "flatten": 0.15,
        "decimate": 0.32,
        "mat": "basalt",
    },
    {
        "name": "moon_rock_volcanic_boulder",
        "kind": "ico",
        "subdiv": 6,
        "scale": (0.58, 0.50, 0.42),
        "seed": 83,
        "noise": 0.20,
        "freq": 2.0,
        "chip": 0.0,
        "cuts_n": 6,
        "keep": 0.80,
        "vesicles": 72,
        "ves_r": 0.085,
        "ves_d": 0.03,
        "micro": 80,
        "flatten": 0.18,
        "decimate": 0.32,
        "mat": "basalt",
    },
    {
        "name": "moon_rock_breccia_cobble",
        "kind": "ico",
        "subdiv": 5,
        "scale": (0.18, 0.15, 0.13),
        "seed": 97,
        "noise": 0.20,
        "freq": 2.7,
        "chip": 0.0,
        "cuts_n": 4,
        "keep": 0.82,
        "vesicles": 18,
        "ves_r": 0.038,
        "ves_d": 0.014,
        "micro": 36,
        "flatten": 0.20,
        "decimate": 0.36,
        "mat": "breccia",
    },
    {
        "name": "moon_rock_basalt_chip",
        "kind": "cube",
        "cuts": 20,
        "scale": (0.22, 0.14, 0.10),
        "seed": 101,
        "noise": 0.08,
        "freq": 3.0,
        "chip": 0.20,
        "cuts_n": 6,
        "keep": 0.78,
        "vesicles": 22,
        "ves_r": 0.038,
        "ves_d": 0.014,
        "micro": 30,
        "flatten": 0.16,
        "decimate": 0.36,
        "mat": "basalt",
    },
)

# Medium boulders are about 2-3 m across. Large boulders are about 6-8 m across.
# Scatter code can scale these later.
BOULDERS = (
    {
        "name": "moon_rock_medium_boulder_a",
        "kind": "ico",
        "subdiv": 6,
        "scale": (1.48, 1.32, 1.38),
        "seed": 211,
        "noise": 0.34,
        "freq": 1.6,
        "chip": 0.0,
        "cuts_n": 4,
        "keep": 0.90,
        "side_cuts": True,
        "vesicles": 90,
        "ves_r": 0.18,
        "ves_d": 0.07,
        "micro": 110,
        "flatten": 0.08,
        "decimate": 0.34,
        "voxel": 0.038,
        "mat": "basalt",
    },
    {
        "name": "moon_rock_medium_boulder_b",
        "kind": "ico",
        "subdiv": 6,
        "scale": (1.42, 1.28, 1.55),
        "seed": 223,
        "noise": 0.36,
        "freq": 1.5,
        "chip": 0.0,
        "cuts_n": 4,
        "keep": 0.90,
        "side_cuts": True,
        "vesicles": 80,
        "ves_r": 0.20,
        "ves_d": 0.075,
        "micro": 100,
        "flatten": 0.08,
        "decimate": 0.34,
        "voxel": 0.040,
        "mat": "basalt",
    },
    {
        "name": "moon_rock_medium_boulder_c",
        "kind": "ico",
        "subdiv": 6,
        "scale": (1.46, 1.32, 1.58),
        "seed": 241,
        "noise": 0.40,
        "freq": 1.55,
        "chip": 0.0,
        "cuts_n": 4,
        "keep": 0.90,
        "side_cuts": True,
        "vesicles": 70,
        "ves_r": 0.19,
        "ves_d": 0.07,
        "micro": 90,
        "flatten": 0.08,
        "decimate": 0.34,
        "voxel": 0.040,
        "mat": "breccia",
    },
    {
        "name": "moon_rock_medium_boulder_d",
        "kind": "ico",
        "subdiv": 6,
        "scale": (1.50, 1.34, 1.52),
        "seed": 251,
        "noise": 0.32,
        "freq": 1.6,
        "chip": 0.0,
        "cuts_n": 4,
        "keep": 0.90,
        "side_cuts": True,
        "vesicles": 86,
        "ves_r": 0.17,
        "ves_d": 0.065,
        "micro": 100,
        "flatten": 0.08,
        "decimate": 0.34,
        "voxel": 0.042,
        "mat": "basalt",
    },
    {
        "name": "moon_rock_large_boulder_a",
        "kind": "ico",
        "subdiv": 6,
        "scale": (4.05, 3.55, 3.65),
        "seed": 307,
        "noise": 0.88,
        "freq": 0.90,
        "chip": 0.0,
        "cuts_n": 4,
        "keep": 0.90,
        "side_cuts": True,
        "vesicles": 120,
        "ves_r": 0.42,
        "ves_d": 0.16,
        "micro": 140,
        "flatten": 0.08,
        "decimate": 0.30,
        "voxel": 0.080,
        "mat": "basalt",
    },
    {
        "name": "moon_rock_large_boulder_b",
        "kind": "ico",
        "subdiv": 6,
        "scale": (3.85, 3.45, 4.15),
        "seed": 373,
        "noise": 0.78,
        "freq": 0.92,
        "chip": 0.0,
        "cuts_n": 2,
        "keep": 0.93,
        "side_cuts": True,
        "vesicles": 110,
        "ves_r": 0.46,
        "ves_d": 0.17,
        "micro": 130,
        "flatten": 0.08,
        "decimate": 0.30,
        "voxel": 0.085,
        "mat": "basalt",
    },
    {
        "name": "moon_rock_large_boulder_c",
        "kind": "ico",
        "subdiv": 6,
        "scale": (4.45, 3.90, 3.95),
        "seed": 347,
        "noise": 0.98,
        "freq": 0.86,
        "chip": 0.0,
        "cuts_n": 4,
        "keep": 0.90,
        "side_cuts": True,
        "vesicles": 100,
        "ves_r": 0.48,
        "ves_d": 0.18,
        "micro": 120,
        "flatten": 0.08,
        "decimate": 0.30,
        "voxel": 0.088,
        "mat": "breccia",
    },
    {
        "name": "moon_rock_large_boulder_d",
        "kind": "ico",
        "subdiv": 6,
        "scale": (4.15, 3.65, 3.95),
        "seed": 361,
        "noise": 0.78,
        "freq": 0.90,
        "chip": 0.0,
        "cuts_n": 4,
        "keep": 0.90,
        "side_cuts": True,
        "vesicles": 115,
        "ves_r": 0.44,
        "ves_d": 0.16,
        "micro": 130,
        "flatten": 0.08,
        "decimate": 0.30,
        "voxel": 0.090,
        "mat": "basalt",
    },
)


def build_rock(spec, materials):
    if spec["kind"] == "cube":
        verts, faces = cube_mesh(spec["cuts"])
    else:
        verts, faces = ico_mesh(spec["subdiv"])
    verts = normalize_shape(verts, spec["scale"])
    if spec["kind"] == "cube":
        verts = chip_corners(verts, spec["seed"] + 1, spec["chip"])
    verts = displace(verts, spec["seed"], spec["noise"], spec["freq"])
    verts = displace(verts, spec["seed"] + 5, spec["noise"] * 0.32, spec["freq"] * 2.6)
    keep = max(spec["scale"]) * spec["keep"]
    side_cuts = spec.get("side_cuts", False)
    if spec["cuts_n"] > 0:
        verts = cut_planes(verts, spec["seed"] + 3, spec["cuts_n"], keep, side_cuts)
    verts = flatten_base(verts, spec["flatten"])
    verts = sit_on_ground(verts)
    obj = new_mesh_object(spec["name"], verts.tolist(), faces)
    voxel = spec.get("voxel", max(spec["scale"]) * 0.024)
    voxel_remesh(obj, voxel)
    verts, faces = mesh_arrays(obj)
    if spec["cuts_n"] > 0:
        verts = cut_planes(verts, spec["seed"] + 3, spec["cuts_n"], keep * 0.99, side_cuts)
    verts = punch_vesicles(verts, spec["seed"] + 9, spec["vesicles"], spec["ves_r"], spec["ves_d"])
    verts = punch_vesicles(verts, spec["seed"] + 13, spec["micro"], spec["ves_r"] * 0.38, spec["ves_d"] * 0.40)
    verts = clamp_spikes(verts)
    verts = flatten_base(verts, spec["flatten"] * 0.7)
    verts = sit_on_ground(verts)
    replace_mesh(obj, verts, faces)
    voxel_remesh(obj, voxel * 0.78)
    verts, faces = mesh_arrays(obj)
    if spec["cuts_n"] > 0:
        verts = cut_planes(verts, spec["seed"] + 7, max(2, spec["cuts_n"] - 1), keep * 0.97, side_cuts)
    verts = clamp_spikes(verts, 1.08)
    verts = flatten_base(verts, spec["flatten"] * 0.55)
    verts = sit_on_ground(verts)
    replace_mesh(obj, verts, faces)
    voxel_remesh(obj, voxel * 0.70)
    verts, faces = mesh_arrays(obj)
    verts = clamp_spikes(verts, 1.05)
    verts = flatten_base(verts, spec["flatten"] * 0.45)
    verts = sit_on_ground(verts)
    replace_mesh(obj, verts, faces)
    cleanup_mesh(obj)
    voxel_remesh(obj, voxel * 0.82)
    if spec.get("side_cuts", False):
        voxel_remesh(obj, voxel * 0.90)
    apply_object_ops(obj, spec["decimate"])
    obj.data.materials.append(materials[spec["mat"]])
    mesh_path = os.path.join(MESH_DIR, spec["name"] + ".glb")
    export_glb(obj, mesh_path)
    preview_path = os.path.join(PREVIEW_DIR, spec["name"] + ".png")
    render_preview(obj, preview_path)
    tris = sum(len(p.vertices) - 2 for p in obj.data.polygons)
    say("{} verts={} tris={} size={}".format(spec["name"], len(obj.data.vertices), tris, tuple(round(v, 3) for v in obj.dimensions)))
    bpy.data.objects.remove(obj, do_unlink=True)


def main():
    if "--overwrite-cleaned" not in sys.argv:
        raise RuntimeError("Rebuilding would undo the boulder cleanup and seamless textures. Pass --overwrite-cleaned to force it.")
    os.makedirs(MESH_DIR, exist_ok=True)
    os.makedirs(PREVIEW_DIR, exist_ok=True)
    clear_scene()
    make_textures()
    materials = {
        "basalt": make_material("MoonRockBasalt", os.path.join(TEX_DIR, "T_MoonRock_basalt_A.png")),
        "breccia": make_material("MoonRockBreccia", os.path.join(TEX_DIR, "T_MoonRock_breccia_A.png")),
    }
    specs = ROCKS
    if "--boulders-only" in sys.argv:
        specs = BOULDERS
    for spec in specs:
        build_rock(spec, materials)
    say("moon rock set done")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        log_failure("Moon rock build failed", "make_moon_rocks.main", str(exc))
        sys.exit(1)
