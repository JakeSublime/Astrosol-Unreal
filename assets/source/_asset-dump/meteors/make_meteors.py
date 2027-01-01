"""Build 24 whole meteor meshes, meteor textures, and pickup drops.

Each meteor is one closed rock. Code scales it and slices it later.
"""
import json
import math
import os

import bmesh
import bpy
import numpy as np
from mathutils import Vector

PROJECT = r"L:\GitHub Projects\Astrosol Unreal Main"
ART = os.path.join(PROJECT, "assets", "art", "terrain", "meteors")
MESH = os.path.join(ART, "meshes")
TEX = os.path.join(ART, "textures")
ICON = os.path.join(ART, "icons")
PREVIEW = os.path.join(PROJECT, "temp", "_asset-dump", "meteors", "preview")
MANIFEST = os.path.join(ART, "manifest.json")

MATERIALS = ("basalt", "breccia", "graphite")
SIZES = (("small", 3.5), ("medium", 6.5), ("large", 11.0), ("xl", 18.0))
PICKUPS = ("basalt", "breccia", "graphite", "gold", "diamond", "iron", "copper", "sphalerite")
COLORS = {
    "basalt": (0.07, 0.065, 0.06, 1),
    "breccia": (0.14, 0.12, 0.10, 1),
    "graphite": (0.045, 0.048, 0.052, 1),
    "gold": (0.72, 0.52, 0.14, 1),
    "diamond": (0.78, 0.86, 0.92, 1),
    "iron": (0.28, 0.22, 0.18, 1),
    "copper": (0.55, 0.28, 0.14, 1),
    "sphalerite": (0.42, 0.28, 0.12, 1),
}


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def fbm(points, seed, octaves=4):
    total = np.zeros(len(points))
    amp, freq = 0.5, 1.0
    for i in range(octaves):
        h = np.sin(points[:, 0] * 12.9898 * freq + points[:, 1] * 78.233 * freq + points[:, 2] * 37.719 * freq + seed + i)
        total += amp * ((h - np.floor(h)) - 0.5)
        freq *= 2.05
        amp *= 0.5
    return total


def build_meteor(name, diameter, seed, kind):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=4, radius=1.0)
    obj = bpy.context.active_object
    obj.name = name
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    co = np.array([v.co[:] for v in bm.verts], dtype=np.float64)
    rng_shape = np.random.default_rng(seed + 11)
    stretch = np.array([1.05, 0.92, 0.80]) + rng_shape.uniform(-0.12, 0.16, 3)
    co *= stretch
    radial = co / np.maximum(np.linalg.norm(co, axis=1, keepdims=True), 1e-6)
    lump = fbm(radial * 1.6, seed, 3)
    co = radial * (1.0 + 0.10 * lump[:, None])
    rng = np.random.default_rng(seed)
    pits = 10 if kind != "graphite" else 14
    for _ in range(pits):
        direction = rng.normal(size=3)
        direction /= np.linalg.norm(direction)
        radius = 0.22 + 0.28 * rng.random()
        depth = 0.18 + 0.16 * rng.random()
        dist = np.linalg.norm(radial - direction, axis=1)
        fall = np.clip(1.0 - dist / radius, 0.0, 1.0)
        co -= radial * (depth * fall * fall)[:, None]
    if kind == "graphite":
        co *= 1.0 + 0.03 * fbm(radial * 4.0, seed + 3, 2)[:, None]
    for vert, p in zip(bm.verts, co):
        vert.co = Vector(p)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(obj.data)
    bm.free()
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    span = max(max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs))
    scale = diameter / max(span, 1e-6)
    cx = 0.5 * (min(xs) + max(xs))
    cy = 0.5 * (min(ys) + max(ys))
    cz = 0.5 * (min(zs) + max(zs))
    for v in obj.data.vertices:
        v.co = (v.co - Vector((cx, cy, cz))) * scale
    obj.data.update()
    return obj


def export_glb(obj, path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(
        filepath=path, export_format="GLB", use_selection=True,
        export_apply=True, export_normals=True, export_materials="NONE",
    )


def blur(n):
    for _ in range(5):
        n = (n + np.roll(n, 1, 0) + np.roll(n, -1, 0) + np.roll(n, 1, 1) + np.roll(n, -1, 1)) / 5.0
    return n


def write_maps(stem, kind, variant):
    os.makedirs(TEX, exist_ok=True)
    size = 1024
    rng = np.random.default_rng(abs(hash(stem)) % (2**32))
    n = blur(rng.random((size, size)))
    pits = np.clip((blur(blur(rng.random((size, size)))) - 0.48) * 4.5, 0.0, 1.0)
    yy, xx = np.mgrid[0:size, 0:size]
    albedo = np.zeros((size, size, 4), np.float32)
    albedo[..., 3] = 1
    if kind == "basalt":
        base = np.array([0.09, 0.08, 0.07]) + 0.03 * variant
        albedo[..., :3] = base + 0.10 * n[..., None] - 0.07 * pits[..., None]
    elif kind == "breccia":
        base = np.array([0.16, 0.13, 0.10]) + 0.03 * variant
        chips = ((xx * 0.11 + yy * 0.07 + variant * 13) % 23) / 23.0
        albedo[..., :3] = base + 0.10 * n[..., None] + 0.06 * chips[..., None] - 0.08 * pits[..., None]
    elif kind == "graphite":
        flake = ((xx * 0.04 + yy * 0.015) % 11) / 11.0
        albedo[..., :3] = np.array([0.06, 0.062, 0.07]) + 0.08 * n[..., None] + 0.05 * flake[..., None] - 0.04 * pits[..., None]
    elif kind == "gold":
        albedo[..., :3] = np.array([0.70, 0.50, 0.12]) + 0.12 * n[..., None]
    elif kind == "diamond":
        albedo[..., :3] = np.array([0.76, 0.84, 0.90]) + 0.10 * n[..., None]
    elif kind == "iron":
        albedo[..., :3] = np.array([0.26, 0.20, 0.16]) + 0.10 * n[..., None]
    elif kind == "copper":
        albedo[..., :3] = np.array([0.52, 0.26, 0.12]) + 0.12 * n[..., None]
    else:
        albedo[..., :3] = np.array([0.40, 0.26, 0.10]) + 0.10 * n[..., None]
    albedo[..., :3] = np.clip(albedo[..., :3], 0.02, 0.95)
    height = n * 0.35 - pits * 0.65
    dx = np.roll(height, -1, 1) - np.roll(height, 1, 1)
    dy = np.roll(height, -1, 0) - np.roll(height, 1, 0)
    normal = np.zeros((size, size, 4), np.float32)
    normal[..., 0] = np.clip(0.5 - dx * 2.2, 0, 1)
    normal[..., 1] = np.clip(0.5 - dy * 2.2, 0, 1)
    normal[..., 2] = 1
    normal[..., 3] = 1
    rough = np.zeros((size, size, 4), np.float32)
    rough_v = 0.18 if kind == "diamond" else (0.38 if kind in ("gold", "iron", "copper") else 0.82)
    rough[..., 0] = rough_v + 0.08 * pits
    rough[..., 1] = rough[..., 0]
    rough[..., 2] = rough[..., 0]
    rough[..., 3] = 1
    for suffix, data in (("A", albedo), ("N", normal), ("R", rough)):
        path = os.path.join(TEX, "{}_{}.png".format(stem, suffix))
        image = bpy.data.images.new(stem + suffix, size, size, alpha=True)
        image.pixels = data.reshape(-1)
        image.filepath_raw = path
        image.file_format = "PNG"
        image.save()
        bpy.data.images.remove(image)


def render(obj, path, distance, color):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 640
    scene.render.resolution_y = 480
    scene.render.filepath = path
    scene.render.film_transparent = True
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.location = (distance * 0.9, -distance * 1.15, distance * 0.5)
    cam.rotation_euler = (math.radians(70), 0, math.radians(38))
    light = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    light.data.energy = 4.0
    scene.collection.objects.link(light)
    light.rotation_euler = (math.radians(48), 0, math.radians(28))
    mat = bpy.data.materials.new("preview")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = color
    bsdf.inputs["Roughness"].default_value = 0.85
    obj.data.materials.append(mat)
    bpy.ops.render.render(write_still=True)


def build_pickup(name, seed):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=0.09)
    obj = bpy.context.active_object
    obj.name = name
    rng = np.random.default_rng(seed)
    for v in obj.data.vertices:
        v.co *= 1.0 + 0.30 * (rng.random() - 0.5)
        v.co.z *= 0.7
    obj.data.update()
    return obj


def main():
    clear()
    for kind in MATERIALS:
        for variant in (0, 1):
            write_maps("T_Meteor_{}{}".format(kind.title(), "AB"[variant]), kind, variant)
    for kind in PICKUPS:
        write_maps("T_Drop_{}".format(kind.title()), kind, 0)

    manifest = {"meteors": [], "pickups": []}
    index = 0
    for kind in MATERIALS:
        for size_name, diameter in SIZES:
            for variant in ("A", "B"):
                clear()
                name = "SM_Meteor{}{}{}".format(kind.title(), size_name.title(), variant)
                obj = build_meteor(name, diameter, 20 + index * 7, kind)
                path = os.path.join(MESH, kind, name + ".glb")
                export_glb(obj, path)
                if variant == "A" and size_name in ("small", "xl"):
                    render(obj, os.path.join(PREVIEW, name + ".png"), diameter * 1.4, COLORS[kind])
                manifest["meteors"].append({
                    "name": name,
                    "material": kind,
                    "size": size_name,
                    "diameter_m": diameter,
                    "variant": variant,
                    "file": os.path.relpath(path, PROJECT).replace("\\", "/"),
                })
                index += 1

    for i, kind in enumerate(PICKUPS):
        for variant in ("A", "B"):
            clear()
            name = "SM_Drop{}{}".format(kind.title(), variant)
            obj = build_pickup(name, 80 + i * 3 + ord(variant))
            path = os.path.join(MESH, "drops", name + ".glb")
            export_glb(obj, path)
            if variant == "A":
                render(obj, os.path.join(ICON, "T_Icon_{}.png".format(kind.title())), 0.42, COLORS[kind])
            manifest["pickups"].append({
                "name": name,
                "material": kind,
                "file": os.path.relpath(path, PROJECT).replace("\\", "/"),
            })

    os.makedirs(ART, exist_ok=True)
    with open(MANIFEST, "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=2)
    print("done meteors", len(manifest["meteors"]), "pickups", len(manifest["pickups"]))


if __name__ == "__main__":
    main()
