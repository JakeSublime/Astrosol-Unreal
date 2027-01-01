"""Make icons, simple meshes, cable pieces, and missing ore maps."""
import math
import os

import bpy
import numpy as np

PROJECT = r"L:\GitHub Projects\Astrosol Unreal Main"
ART = os.path.join(PROJECT, "assets", "art", "items", "roadmap")
VOX = os.path.join(PROJECT, "assets", "art", "voxels")
MESH = os.path.join(ART, "meshes")
ICON = os.path.join(ART, "icons")
TEX = os.path.join(ART, "textures")

# Cable is a power cable: about 14 mm across, small enough to unroll and hang.
CABLE_RADIUS = 0.007


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def mat(color, rough=0.55, metal=0.0):
    m = bpy.data.materials.new("m")
    m.use_nodes = True
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    return m


def assign(obj, color, rough=0.55, metal=0.0):
    obj.data.materials.append(mat(color, rough, metal))
    return obj


def cube(name, scale, loc, color, rough=0.55, metal=0.0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = scale
    bpy.ops.object.transform_apply(scale=True)
    return assign(obj, color, rough, metal)


def cyl(name, radius, depth, loc, color, rough=0.5, metal=0.0, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cylinder_add(radius=radius, depth=depth, location=loc, rotation=rot)
    obj = bpy.context.active_object
    obj.name = name
    return assign(obj, color, rough, metal)


def export_glb(path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", export_apply=True)


def render_icon(path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 256
    scene.render.resolution_y = 256
    scene.render.film_transparent = True
    scene.render.filepath = path
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.location = (0.16, -0.20, 0.12)
    cam.rotation_euler = (math.radians(68), 0, math.radians(40))
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.5
    scene.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(50), 0, math.radians(25))
    bpy.ops.render.render(write_still=True)


def save_png(path, rgba):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    h, w = rgba.shape[:2]
    image = bpy.data.images.new(os.path.basename(path), w, h, alpha=True)
    image.pixels = rgba.astype(np.float32).reshape(-1)
    image.filepath_raw = path
    image.file_format = "PNG"
    image.save()
    bpy.data.images.remove(image)


def ore_maps(name, base, fleck):
    size = 512
    rng = np.random.default_rng(abs(hash(name)) % (2**32))
    n = rng.random((size, size))
    for _ in range(4):
        n = (n + np.roll(n, 1, 0) + np.roll(n, -1, 0) + np.roll(n, 1, 1) + np.roll(n, -1, 1)) / 5
    speck = rng.random((size, size)) > 0.985
    albedo = np.zeros((size, size, 4), np.float32)
    albedo[..., 3] = 1
    albedo[..., :3] = np.array(base) + 0.08 * n[..., None]
    albedo[speck, :3] = fleck
    folder = os.path.join(VOX, name)
    save_png(os.path.join(folder, name + ".png"), albedo)
    normal = np.zeros_like(albedo)
    normal[..., 0] = 0.5
    normal[..., 1] = 0.5
    normal[..., 2] = 1
    normal[..., 3] = 1
    rough = np.zeros_like(albedo)
    rough[..., :3] = 0.78
    rough[..., 3] = 1
    save_png(os.path.join(TEX, "T_" + name + "_A.png"), albedo)
    save_png(os.path.join(TEX, "T_" + name + "_N.png"), normal)
    save_png(os.path.join(TEX, "T_" + name + "_R.png"), rough)


def cable_span():
    # 1 m of cable with a shallow hang, for tack to tack.
    curve = bpy.data.curves.new("span", "CURVE")
    curve.dimensions = "3D"
    curve.bevel_depth = CABLE_RADIUS
    curve.bevel_resolution = 3
    spline = curve.splines.new("POLY")
    spline.points.add(16)
    for i, p in enumerate(spline.points):
        t = i / 16
        p.co = ((t - 0.5) * 1.0, 0.0, -0.08 * math.sin(t * math.pi), 1)
    obj = bpy.data.objects.new("SM_CableSpan", curve)
    bpy.context.scene.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.convert(target="MESH")
    return assign(bpy.context.active_object, (0.08, 0.08, 0.09), 0.45)


def cable_roll():
    objs = []
    for i in range(7):
        bpy.ops.mesh.primitive_torus_add(
            major_radius=0.055, minor_radius=CABLE_RADIUS,
            location=(0, 0, (i - 3) * 0.016),
        )
        obj = bpy.context.active_object
        assign(obj, (0.08, 0.08, 0.09), 0.45)
        objs.append(obj)
    return objs


ITEMS = []


def add_icon(item_id, builder):
    ITEMS.append((item_id, builder))


def build_all():
    clear()
    ore_maps("galena", (0.28, 0.30, 0.34), (0.62, 0.64, 0.68))
    ore_maps("cobaltite", (0.22, 0.24, 0.28), (0.55, 0.62, 0.78))

    jobs = {
        "pale_ration": lambda: cube("r", (0.08, 0.05, 0.02), (0, 0, 0), (0.82, 0.78, 0.62), 0.7),
        "basalt_brick": lambda: cube("r", (0.10, 0.05, 0.035), (0, 0, 0), (0.12, 0.11, 0.10), 0.85),
        "breccia_brick": lambda: cube("r", (0.10, 0.05, 0.035), (0, 0, 0), (0.28, 0.24, 0.20), 0.85),
        "regolith_brick": lambda: cube("r", (0.10, 0.05, 0.035), (0, 0, 0), (0.42, 0.40, 0.36), 0.9),
        "carbon": lambda: cube("r", (0.05, 0.04, 0.03), (0, 0, 0), (0.04, 0.04, 0.045), 0.7),
        "lead_ingot": lambda: cube("r", (0.09, 0.04, 0.03), (0, 0, 0), (0.35, 0.36, 0.40), 0.35, 0.8),
        "zinc_ingot": lambda: cube("r", (0.09, 0.04, 0.03), (0, 0, 0), (0.62, 0.64, 0.66), 0.3, 0.85),
        "cobalt_ingot": lambda: cube("r", (0.09, 0.04, 0.03), (0, 0, 0), (0.35, 0.42, 0.62), 0.32, 0.8),
        "nitrogen": lambda: cyl("r", 0.035, 0.12, (0, 0, 0), (0.55, 0.62, 0.78), 0.35, 0.2),
        "silicone": lambda: cyl("r", 0.025, 0.10, (0, 0, 0), (0.75, 0.78, 0.72), 0.4),
        "glass": lambda: cube("r", (0.09, 0.06, 0.008), (0, 0, 0), (0.65, 0.78, 0.82), 0.08),
        "silicon_wafer": lambda: cyl("r", 0.05, 0.004, (0, 0, 0), (0.25, 0.28, 0.34), 0.25, 0.4),
        "plastic": lambda: cube("r", (0.07, 0.05, 0.015), (0, 0, 0), (0.75, 0.75, 0.72), 0.4),
        "sulfuric_acid": lambda: cyl("r", 0.03, 0.09, (0, 0, 0), (0.72, 0.78, 0.35), 0.2),
        "electrolytic_battery": lambda: cube("r", (0.06, 0.04, 0.08), (0, 0, 0), (0.15, 0.35, 0.55), 0.45),
        "sulfur_battery": lambda: cube("r", (0.06, 0.04, 0.08), (0, 0, 0), (0.45, 0.40, 0.12), 0.45),
        "light": lambda: cyl("r", 0.03, 0.04, (0, 0, 0), (0.85, 0.82, 0.65), 0.3),
        "solar_panel": lambda: cube("r", (0.12, 0.08, 0.008), (0, 0, 0), (0.08, 0.12, 0.28), 0.25, 0.3),
        "thermal_generator": lambda: cube("r", (0.10, 0.08, 0.08), (0, 0, 0), (0.25, 0.22, 0.20), 0.5, 0.4),
        "basic_crafter": lambda: cube("r", (0.11, 0.09, 0.08), (0, 0, 0), (0.30, 0.32, 0.36), 0.45, 0.35),
        "basic_furnace": lambda: cube("r", (0.10, 0.09, 0.10), (0, 0, 0), (0.28, 0.18, 0.12), 0.55, 0.3),
        "cable": lambda: cable_roll(),
    }
    for item_id, builder in jobs.items():
        clear()
        builder()
        render_icon(os.path.join(ICON, item_id + ".png"))
        export_glb(os.path.join(MESH, "SM_" + item_id + ".glb"))

    clear()
    cable_span()
    export_glb(os.path.join(MESH, "SM_CableSpan.glb"))
    render_icon(os.path.join(ICON, "cable_span.png"))

    clear()
    cyl("tack", 0.008, 0.03, (0, 0, 0), (0.45, 0.45, 0.48), 0.35, 0.7)
    cube("head", (0.012, 0.012, 0.006), (0, 0, 0.016), (0.45, 0.45, 0.48), 0.35, 0.7)
    export_glb(os.path.join(MESH, "SM_CableTack.glb"))
    print("done roadmap art")


if __name__ == "__main__":
    build_all()
