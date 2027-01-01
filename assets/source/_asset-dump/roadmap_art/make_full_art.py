"""Replace stand-in roadmap art with real meshes, icons, brick cubes, and ore maps."""
import math
import os

import bpy
import numpy as np

PROJECT = r"L:\GitHub Projects\Astrosol Unreal Main"
ART = os.path.join(PROJECT, "assets", "art", "items", "roadmap")
MESH = os.path.join(ART, "meshes")
ICON = os.path.join(ART, "icons")
TEX = os.path.join(ART, "textures")
VOX = os.path.join(PROJECT, "assets", "art", "voxels")


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def material(color, rough=0.5, metal=0.0, emit=0.0):
    mat = bpy.data.materials.new("m")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*color, 1)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    if "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = (*color, 1)
        bsdf.inputs["Emission Strength"].default_value = emit
    return mat


def finish(obj, color, rough=0.5, metal=0.0, emit=0.0):
    obj.data.materials.append(material(color, rough, metal, emit))
    return obj


def box(name, size, loc, color, rough=0.5, metal=0.0, emit=0.0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = size
    bpy.ops.object.transform_apply(scale=True)
    bevel = obj.modifiers.new("bevel", "BEVEL")
    bevel.width = min(size) * 0.04
    bevel.segments = 2
    bpy.ops.object.modifier_apply(modifier="bevel")
    return finish(obj, color, rough, metal, emit)


def cyl(name, radius, depth, loc, color, rough=0.45, metal=0.2, rot=(0, 0, 0), emit=0.0):
    bpy.ops.mesh.primitive_cylinder_add(radius=radius, depth=depth, location=loc, rotation=rot, vertices=24)
    obj = bpy.context.active_object
    obj.name = name
    return finish(obj, color, rough, metal, emit)


def join_export(path):
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for obj in meshes:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_apply=True)
    return bpy.context.active_object


def render_icon(path, dist=1.4):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 512
    scene.render.resolution_y = 512
    scene.render.film_transparent = True
    scene.render.filepath = path
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.location = (dist * 0.85, -dist, dist * 0.55)
    cam.rotation_euler = (math.radians(68), 0, math.radians(40))
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 4.0
    scene.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(48), 0, math.radians(30))
    fill = bpy.data.objects.new("fill", bpy.data.lights.new("fill", "SUN"))
    fill.data.energy = 1.2
    scene.collection.objects.link(fill)
    fill.rotation_euler = (math.radians(20), 0, math.radians(200))
    bpy.ops.render.render(write_still=True)


def save_png(path, rgba):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    h, w = rgba.shape[:2]
    image = bpy.data.images.new(os.path.basename(path), w, h, alpha=True)
    image.pixels = np.clip(rgba, 0, 1).astype(np.float32).reshape(-1)
    image.filepath_raw = path
    image.file_format = "PNG"
    image.save()
    bpy.data.images.remove(image)


def noise(size, seed, blur=4):
    rng = np.random.default_rng(seed)
    n = rng.random((size, size))
    for _ in range(blur):
        n = (n + np.roll(n, 1, 0) + np.roll(n, -1, 0) + np.roll(n, 1, 1) + np.roll(n, -1, 1)) / 5
    return n


def brick_maps(name, base, mortar):
    size = 512
    n = noise(size, abs(hash(name)) % 99991, 3)
    yy, xx = np.mgrid[0:size, 0:size]
    row = (yy // 64) % 2
    seam = ((yy % 64) < 4) | (((xx + row * 64) % 128) < 4)
    albedo = np.zeros((size, size, 4), np.float32)
    albedo[..., 3] = 1
    albedo[..., :3] = np.array(base) + 0.08 * n[..., None]
    albedo[seam, :3] = mortar
    folder = os.path.join(TEX, name)
    save_png(os.path.join(folder, "A.png"), albedo)
    height = n * 0.2 - seam.astype(np.float32) * 0.6
    dx = np.roll(height, -1, 1) - np.roll(height, 1, 1)
    dy = np.roll(height, -1, 0) - np.roll(height, 1, 0)
    normal = np.zeros_like(albedo)
    normal[..., 0] = np.clip(0.5 - dx, 0, 1)
    normal[..., 1] = np.clip(0.5 - dy, 0, 1)
    normal[..., 2] = 1
    normal[..., 3] = 1
    rough = np.zeros_like(albedo)
    rough[..., :3] = 0.82
    rough[..., 3] = 1
    save_png(os.path.join(folder, "N.png"), normal)
    save_png(os.path.join(folder, "R.png"), rough)


def ore_maps(name, base, fleck):
    size = 1024
    n = noise(size, abs(hash(name)) % 99991, 4)
    speck = noise(size, 17, 1) > 0.72
    albedo = np.zeros((size, size, 4), np.float32)
    albedo[..., 3] = 1
    albedo[..., :3] = np.array(base) + 0.10 * n[..., None]
    albedo[speck, :3] = fleck
    save_png(os.path.join(VOX, name, name + ".png"), albedo)
    save_png(os.path.join(TEX, "T_" + name + "_A.png"), albedo)
    normal = np.zeros_like(albedo)
    normal[..., :3] = (0.5, 0.5, 1)
    normal[..., 3] = 1
    rough = np.zeros_like(albedo)
    rough[..., :3] = 0.75
    rough[..., 3] = 1
    save_png(os.path.join(TEX, "T_" + name + "_N.png"), normal)
    save_png(os.path.join(TEX, "T_" + name + "_R.png"), rough)


def furnace():
    box("body", (0.86, 0.86, 0.78), (0, 0, 0.42), (0.28, 0.16, 0.12), 0.55, 0.35)
    box("door", (0.42, 0.04, 0.38), (0, -0.44, 0.40), (0.12, 0.12, 0.13), 0.4, 0.6)
    box("window", (0.22, 0.02, 0.16), (0, -0.47, 0.42), (0.85, 0.35, 0.08), 0.2, 0.1, 2.0)
    cyl("stack", 0.08, 0.28, (0.28, 0.28, 0.92), (0.18, 0.18, 0.2), 0.4, 0.7)
    box("panel", (0.18, 0.03, 0.22), (-0.28, -0.44, 0.55), (0.15, 0.18, 0.22), 0.4, 0.3)
    for x in (-0.32, 0.32):
        for y in (-0.32, 0.32):
            box("foot", (0.10, 0.10, 0.06), (x, y, 0.03), (0.1, 0.1, 0.11), 0.5, 0.5)


def crafter():
    box("body", (0.86, 0.86, 0.62), (0, 0, 0.36), (0.22, 0.28, 0.38), 0.45, 0.4)
    box("bed", (0.62, 0.50, 0.04), (0, 0.05, 0.68), (0.08, 0.09, 0.1), 0.35, 0.5)
    box("screen", (0.28, 0.03, 0.18), (0.22, -0.44, 0.48), (0.15, 0.45, 0.7), 0.2, 0.1, 1.4)
    box("hopper", (0.22, 0.22, 0.16), (-0.24, 0.22, 0.78), (0.3, 0.32, 0.34), 0.4, 0.5)
    cyl("arm", 0.03, 0.28, (0, 0, 0.78), (0.55, 0.55, 0.58), 0.3, 0.8, rot=(math.radians(90), 0, 0))


def generator():
    box("body", (0.92, 0.92, 0.62), (0, 0, 0.38), (0.24, 0.22, 0.2), 0.5, 0.45)
    cyl("drum", 0.22, 0.5, (0, 0, 0.42), (0.35, 0.22, 0.12), 0.4, 0.3, rot=(0, math.radians(90), 0))
    box("vent", (0.5, 0.04, 0.28), (0, -0.47, 0.42), (0.12, 0.12, 0.13), 0.4, 0.6)
    cyl("exhaust", 0.07, 0.22, (-0.3, 0.3, 0.78), (0.16, 0.16, 0.17), 0.4, 0.7)
    box("panel", (0.2, 0.03, 0.16), (0.28, -0.47, 0.55), (0.2, 0.45, 0.25), 0.25, 0.1, 1.0)


def solar():
    box("frame", (1.36, 0.76, 0.04), (0, 0, 0.16), (0.12, 0.13, 0.15), 0.4, 0.6)
    for i in range(4):
        for j in range(2):
            box("cell", (0.30, 0.32, 0.015), (-0.48 + i * 0.32, -0.18 + j * 0.36, 0.19), (0.05, 0.1, 0.28), 0.2, 0.35)
    box("leg", (0.06, 0.06, 0.14), (0, 0, 0.07), (0.2, 0.2, 0.22), 0.4, 0.5)


def battery(color):
    box("case", (0.46, 0.36, 0.32), (0, 0, 0.18), color, 0.45, 0.25)
    box("lid", (0.48, 0.38, 0.04), (0, 0, 0.36), (0.12, 0.12, 0.13), 0.4, 0.5)
    cyl("plus", 0.025, 0.05, (-0.12, 0, 0.40), (0.7, 0.15, 0.1), 0.3, 0.6)
    cyl("minus", 0.025, 0.05, (0.12, 0, 0.40), (0.1, 0.1, 0.12), 0.3, 0.6)
    box("label", (0.22, 0.01, 0.1), (0, -0.185, 0.18), (0.8, 0.8, 0.75), 0.5)


def light():
    box("housing", (0.22, 0.16, 0.10), (0, 0, 0.18), (0.2, 0.2, 0.22), 0.4, 0.5)
    cyl("lens", 0.07, 0.04, (0, -0.08, 0.18), (0.95, 0.9, 0.7), 0.15, 0.0, rot=(math.radians(90), 0, 0), emit=3.0)
    box("bracket", (0.04, 0.04, 0.16), (0, 0.08, 0.08), (0.15, 0.15, 0.16), 0.4, 0.6)


def storage():
    box("body", (0.92, 0.72, 0.7), (0, 0, 0.38), (0.28, 0.32, 0.3), 0.5, 0.35)
    box("lid", (0.94, 0.74, 0.06), (0, 0, 0.76), (0.18, 0.2, 0.2), 0.4, 0.45)
    box("band", (0.94, 0.06, 0.08), (0, 0, 0.4), (0.45, 0.32, 0.12), 0.4, 0.4)
    box("latch", (0.1, 0.04, 0.08), (0, -0.38, 0.62), (0.55, 0.45, 0.2), 0.3, 0.7)
    for x in (-0.4, 0.4):
        box("rib", (0.04, 0.74, 0.62), (x, 0, 0.38), (0.16, 0.18, 0.18), 0.45, 0.4)


def ladder():
    for x in (-0.22, 0.22):
        box("rail", (0.05, 0.04, 2.0), (x, 0, 1.0), (0.35, 0.36, 0.38), 0.4, 0.65)
    for i in range(8):
        box("rung", (0.44, 0.035, 0.03), (0, 0, 0.18 + i * 0.24), (0.4, 0.4, 0.42), 0.35, 0.7)


def brick(name):
    obj = box("cube", (1.0, 1.0, 1.0), (0, 0, 0.5), (0.3, 0.3, 0.3), 0.85)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.uv.cube_project(cube_size=1.0)
    bpy.ops.object.mode_set(mode="OBJECT")
    mat = obj.data.materials[0]
    nodes = mat.node_tree.nodes
    links = mat.node_tree.links
    tex = nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(os.path.join(TEX, name, "A.png"))
    links.new(tex.outputs["Color"], nodes.get("Principled BSDF").inputs["Base Color"])
    ntex = nodes.new("ShaderNodeTexImage")
    ntex.image = bpy.data.images.load(os.path.join(TEX, name, "N.png"))
    nmap = nodes.new("ShaderNodeNormalMap")
    links.new(ntex.outputs["Color"], nmap.inputs["Color"])
    links.new(nmap.outputs["Normal"], nodes.get("Principled BSDF").inputs["Normal"])
    return obj


def ingot(color):
    bpy.ops.mesh.primitive_cube_add(size=1, location=(0, 0, 0.028))
    obj = bpy.context.active_object
    obj.name = "ingot"
    obj.scale = (0.20, 0.09, 0.055)
    bpy.ops.object.transform_apply(scale=True)
    for vert in obj.data.vertices:
        if vert.co.z > 0.02:
            vert.co.x *= 0.78
            vert.co.y *= 0.78
    bevel = obj.modifiers.new("bevel", "BEVEL")
    bevel.width = 0.004
    bevel.segments = 2
    bpy.ops.object.modifier_apply(modifier="bevel")
    return finish(obj, color, 0.28, 0.9)


def bottle(color, cap=(0.2, 0.2, 0.22)):
    cyl("body", 0.032, 0.10, (0, 0, 0.05), color, 0.18, 0.05)
    cyl("neck", 0.014, 0.03, (0, 0, 0.112), color, 0.18, 0.05)
    cyl("cap", 0.016, 0.016, (0, 0, 0.132), cap, 0.35, 0.4)


def carbon():
    rng = ((0.00, 0.00, 0.018, 0.028), (0.03, 0.01, 0.014, 0.02), (-0.025, 0.015, 0.012, 0.018),
           (0.01, -0.025, 0.013, 0.02), (-0.02, -0.02, 0.011, 0.016), (0.02, 0.025, 0.01, 0.015))
    for i, (x, y, z, r) in enumerate(rng):
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=r, location=(x, y, z))
        finish(bpy.context.active_object, (0.04, 0.04, 0.045), 0.78, 0.05)


def ration():
    box("pack", (0.14, 0.09, 0.035), (0, 0, 0.02), (0.82, 0.76, 0.56), 0.62)
    box("band", (0.145, 0.03, 0.038), (0, 0, 0.02), (0.55, 0.22, 0.16), 0.5)
    box("label", (0.07, 0.002, 0.02), (0, -0.046, 0.02), (0.9, 0.88, 0.78), 0.45)


def glass():
    box("pane", (0.16, 0.11, 0.008), (0, 0, 0.006), (0.72, 0.84, 0.88), 0.05, 0.0)
    box("edge", (0.164, 0.114, 0.003), (0, 0, 0.002), (0.55, 0.68, 0.72), 0.12, 0.0)


def wafer():
    cyl("disc", 0.075, 0.004, (0, 0, 0.003), (0.18, 0.22, 0.30), 0.18, 0.55)
    for i in range(-2, 3):
        box("line", (0.12, 0.002, 0.001), (0, i * 0.02, 0.0055), (0.35, 0.4, 0.48), 0.2, 0.4)


def plastic():
    box("sheet", (0.13, 0.09, 0.006), (0, 0, 0.004), (0.82, 0.82, 0.78), 0.28)
    box("sheet2", (0.125, 0.086, 0.006), (0.004, 0.003, 0.011), (0.76, 0.76, 0.72), 0.3)


def silicone():
    cyl("tube", 0.018, 0.11, (0, 0, 0.055), (0.8, 0.82, 0.76), 0.32)
    cyl("nozzle", 0.008, 0.03, (0, 0, 0.122), (0.7, 0.72, 0.66), 0.3)
    cyl("cap", 0.01, 0.012, (0, 0, 0.14), (0.25, 0.25, 0.28), 0.4, 0.3)


def cable_roll():
    for i in range(8):
        bpy.ops.mesh.primitive_torus_add(major_radius=0.07, minor_radius=0.007, location=(0, 0, i * 0.016), major_segments=28, minor_segments=10)
        finish(bpy.context.active_object, (0.07, 0.07, 0.08), 0.45, 0.15)


def cable_span():
    curve = bpy.data.curves.new("span", "CURVE")
    curve.dimensions = "3D"
    curve.bevel_depth = 0.007
    curve.bevel_resolution = 3
    spline = curve.splines.new("POLY")
    spline.points.add(20)
    for i, point in enumerate(spline.points):
        t = i / 20
        point.co = ((t - 0.5), 0, -0.08 * math.sin(t * math.pi), 1)
    obj = bpy.data.objects.new("span", curve)
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.convert(target="MESH")
    finish(bpy.context.active_object, (0.07, 0.07, 0.08), 0.45, 0.15)


def emit_asset(item_id, builder, dist):
    clear()
    builder()
    join_export(os.path.join(MESH, "SM_" + item_id + ".glb"))
    render_icon(os.path.join(ICON, item_id + ".png"), dist)


def main():
    clear()
    brick_maps("basalt_brick", (0.10, 0.09, 0.085), (0.05, 0.045, 0.04))
    brick_maps("breccia_brick", (0.28, 0.24, 0.20), (0.16, 0.14, 0.12))
    brick_maps("regolith_brick", (0.46, 0.43, 0.38), (0.32, 0.30, 0.27))
    ore_maps("sphalerite", (0.30, 0.22, 0.12), (0.62, 0.42, 0.16))
    ore_maps("galena", (0.28, 0.30, 0.34), (0.62, 0.64, 0.68))
    ore_maps("cobaltite", (0.22, 0.24, 0.28), (0.55, 0.62, 0.78))

    jobs = [
        ("basic_furnace", furnace, 2.1),
        ("basic_crafter", crafter, 2.1),
        ("thermal_generator", generator, 2.2),
        ("solar_panel", solar, 1.8),
        ("electrolytic_battery", lambda: battery((0.12, 0.28, 0.48)), 0.9),
        ("sulfur_battery", lambda: battery((0.42, 0.36, 0.10)), 0.9),
        ("light", light, 0.6),
        ("storage", storage, 2.1),
        ("ladder", ladder, 2.4),
        ("basalt_brick", lambda: brick("basalt_brick"), 2.2),
        ("breccia_brick", lambda: brick("breccia_brick"), 2.2),
        ("regolith_brick", lambda: brick("regolith_brick"), 2.2),
        ("lead_ingot", lambda: ingot((0.38, 0.40, 0.44)), 0.4),
        ("zinc_ingot", lambda: ingot((0.62, 0.64, 0.67)), 0.4),
        ("cobalt_ingot", lambda: ingot((0.32, 0.40, 0.62)), 0.4),
        ("carbon", carbon, 0.3),
        ("pale_ration", ration, 0.35),
        ("glass", glass, 0.4),
        ("silicon_wafer", wafer, 0.35),
        ("plastic", plastic, 0.35),
        ("silicone", silicone, 0.35),
        ("nitrogen", lambda: bottle((0.45, 0.55, 0.75), (0.2, 0.22, 0.28)), 0.4),
        ("sulfuric_acid", lambda: bottle((0.7, 0.76, 0.28), (0.35, 0.28, 0.08)), 0.35),
        ("cable", cable_roll, 0.35),
    ]
    for item_id, builder, dist in jobs:
        emit_asset(item_id, builder, dist)

    clear()
    cable_span()
    join_export(os.path.join(MESH, "SM_CableSpan.glb"))
    clear()
    cyl("pin", 0.008, 0.04, (0, 0, 0.02), (0.4, 0.4, 0.42), 0.3, 0.75)
    box("head", (0.028, 0.028, 0.01), (0, 0, 0.042), (0.4, 0.4, 0.42), 0.3, 0.75)
    join_export(os.path.join(MESH, "SM_CableTack.glb"))
    print("done full art")


if __name__ == "__main__":
    main()
