"""Device-style gas tank, gas lines, oxygenator, door, thermal unit, storage, and ladder."""
import json
import math
import os

import bpy

PROJECT = r"L:\GitHub Projects\Astrosol Unreal Main"
ART = os.path.join(PROJECT, "assets", "art", "items", "gas")
MESH = os.path.join(ART, "meshes")
ICON = os.path.join(ART, "icons")

STEEL = (0.42, 0.45, 0.48)
DARK = (0.12, 0.13, 0.15)
COPPER = (0.55, 0.32, 0.16)
GLASS = (0.55, 0.75, 0.82)
O2 = (0.35, 0.72, 0.95)
H2 = (0.85, 0.82, 0.35)
N2 = (0.45, 0.55, 0.78)
PIPE = (0.62, 0.64, 0.66)
FRAME = (0.22, 0.24, 0.27)
LEAF = (0.28, 0.32, 0.36)
HEAT = (0.55, 0.28, 0.16)
COLD = (0.22, 0.42, 0.55)


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def material(color, rough=0.5, metal=0.0, emit=0.0, alpha=1.0):
    mat = bpy.data.materials.new("m")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*color, 1)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    if "Alpha" in bsdf.inputs:
        bsdf.inputs["Alpha"].default_value = alpha
    if alpha < 1.0:
        mat.blend_method = "BLEND"
    if "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = (*color, 1)
        bsdf.inputs["Emission Strength"].default_value = emit
    return mat


def finish(obj, color, rough=0.5, metal=0.0, emit=0.0, alpha=1.0):
    obj.data.materials.append(material(color, rough, metal, emit, alpha))
    return obj


def box(name, size, loc, color, rough=0.5, metal=0.0, emit=0.0, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc, rotation=rot)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = size
    bpy.ops.object.transform_apply(scale=True, rotation=True)
    bevel = obj.modifiers.new("bevel", "BEVEL")
    bevel.width = min(size) * 0.06
    bevel.segments = 2
    bpy.ops.object.modifier_apply(modifier="bevel")
    return finish(obj, color, rough, metal, emit)


def cyl(name, radius, depth, loc, color, rough=0.45, metal=0.2, rot=(0, 0, 0), emit=0.0, verts=28, alpha=1.0):
    bpy.ops.mesh.primitive_cylinder_add(
        radius=radius, depth=depth, location=loc, rotation=rot, vertices=verts)
    obj = bpy.context.active_object
    obj.name = name
    return finish(obj, color, rough, metal, emit, alpha)


def sphere(name, radius, loc, color, rough=0.4, metal=0.3, scale=(1, 1, 1)):
    bpy.ops.mesh.primitive_uv_sphere_add(radius=radius, location=loc, segments=24, ring_count=12)
    obj = bpy.context.active_object
    obj.name = name
    obj.scale = scale
    bpy.ops.object.transform_apply(scale=True)
    return finish(obj, color, rough, metal)


def torus(name, major, minor, loc, color, rot=(0, 0, 0), metal=0.6):
    bpy.ops.mesh.primitive_torus_add(
        major_radius=major, minor_radius=minor, location=loc, rotation=rot,
        major_segments=28, minor_segments=10)
    obj = bpy.context.active_object
    obj.name = name
    return finish(obj, color, 0.35, metal)


def text_mesh(name, body, loc, rot, size, color):
    bpy.ops.object.text_add(location=loc, rotation=rot)
    obj = bpy.context.active_object
    obj.name = name
    obj.data.body = body
    obj.data.size = size
    obj.data.extrude = 0.003
    obj.data.align_x = "CENTER"
    obj.data.align_y = "CENTER"
    bpy.ops.object.convert(target="MESH")
    return finish(bpy.context.active_object, color, 0.4, 0.05)


def meshes():
    return [o for o in bpy.context.scene.objects if o.type == "MESH"]


def export_selected(path, objects):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    if len(objects) > 1:
        bpy.ops.object.join()
    os.makedirs(os.path.dirname(path), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=path, export_format="GLB", use_selection=True, export_apply=True)
    return bpy.context.active_object


def render_icon(path, dist=1.6):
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


def gas_tank_body():
    cyl("shell", 0.30, 0.62, (0, 0, 0.50), STEEL, 0.32, 0.72)
    sphere("top", 0.30, (0, 0, 0.81), STEEL, 0.32, 0.72, (1, 1, 0.42))
    sphere("bot", 0.30, (0, 0, 0.19), STEEL, 0.32, 0.72, (1, 1, 0.42))
    torus("band_hi", 0.305, 0.018, (0, 0, 0.68), DARK)
    torus("band_lo", 0.305, 0.018, (0, 0, 0.32), DARK)
    cyl("neck", 0.07, 0.08, (0, 0, 0.94), DARK, 0.35, 0.7)
    cyl("valve", 0.035, 0.06, (0.08, 0, 0.96), COPPER, 0.3, 0.75, rot=(0, math.radians(90), 0))
    cyl("wheel", 0.045, 0.012, (0.12, 0, 0.96), (0.7, 0.15, 0.12), 0.35, 0.4, rot=(0, math.radians(90), 0))
    for ang, axis in ((0, "x"), (90, "y"), (180, "x"), (270, "y")):
        rad = math.radians(ang)
        x, y = 0.34 * math.cos(rad), 0.34 * math.sin(rad)
        rot = (0, math.radians(90), 0) if axis == "x" else (math.radians(90), 0, 0)
        cyl("port", 0.045, 0.08, (x, y, 0.50), DARK, 0.35, 0.7, rot=rot)
        cyl("flange", 0.06, 0.016, (x * 1.08, y * 1.08, 0.50), STEEL, 0.3, 0.75, rot=rot)
    box("foot_a", (0.10, 0.10, 0.05), (-0.16, -0.16, 0.025), DARK, 0.45, 0.5)
    box("foot_b", (0.10, 0.10, 0.05), (0.16, -0.16, 0.025), DARK, 0.45, 0.5)
    box("foot_c", (0.10, 0.10, 0.05), (-0.16, 0.16, 0.025), DARK, 0.45, 0.5)
    box("foot_d", (0.10, 0.10, 0.05), (0.16, 0.16, 0.025), DARK, 0.45, 0.5)
    box("glass_frame", (0.08, 0.02, 0.42), (0.0, -0.31, 0.50), DARK, 0.4, 0.5)
    cyl("sight", 0.028, 0.38, (0.0, -0.325, 0.50), GLASS, 0.08, 0.0, alpha=0.35)


def set_origin(obj, loc):
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.context.scene.cursor.location = loc
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")


def gas_tank_fill():
    obj = cyl("fill", 0.022, 0.36, (0.0, -0.325, 0.50), O2, 0.2, 0.0, emit=0.4, alpha=0.85)
    set_origin(obj, (0.0, -0.325, 0.32))


def gas_tank_label(text, color):
    box("plate", (0.16, 0.012, 0.10), (0.0, -0.318, 0.72), (0.08, 0.09, 0.1), 0.45, 0.3)
    if text:
        text_mesh("mark", text, (0.0, -0.328, 0.72), (math.radians(90), 0, 0), 0.055, color)


def oxygenator():
    cyl("drum", 0.28, 0.62, (0, 0, 0.42), (0.38, 0.46, 0.52), 0.35, 0.55)
    sphere("cap", 0.28, (0, 0, 0.73), (0.38, 0.46, 0.52), 0.35, 0.55, (1, 1, 0.28))
    cyl("fan_ring", 0.22, 0.06, (0, 0, 0.86), DARK, 0.4, 0.6)
    for i in range(6):
        ang = i * math.pi / 3
        box("blade", (0.16, 0.03, 0.012), (0.08 * math.cos(ang), 0.08 * math.sin(ang), 0.86),
            STEEL, 0.3, 0.7, rot=(0, 0, ang))
    cyl("hub", 0.04, 0.05, (0, 0, 0.87), COPPER, 0.3, 0.7)
    box("intake", (0.16, 0.18, 0.12), (0.0, -0.34, 0.28), DARK, 0.4, 0.5)
    cyl("in_port", 0.05, 0.10, (0.0, -0.44, 0.28), STEEL, 0.3, 0.7, rot=(math.radians(90), 0, 0))
    box("vent", (0.22, 0.04, 0.16), (0.0, 0.30, 0.48), DARK, 0.4, 0.55)
    for z in (0.42, 0.48, 0.54):
        box("slat", (0.18, 0.02, 0.012), (0.0, 0.325, z), STEEL, 0.35, 0.6)
    box("panel", (0.12, 0.03, 0.10), (0.22, -0.22, 0.55), (0.15, 0.45, 0.7), 0.2, 0.1, emit=1.2)
    for x, y in ((-0.18, -0.18), (0.18, -0.18), (-0.18, 0.18), (0.18, 0.18)):
        box("foot", (0.08, 0.08, 0.05), (x, y, 0.025), DARK, 0.45, 0.5)


def thermal():
    box("base", (0.62, 0.48, 0.08), (0, 0, 0.04), DARK, 0.45, 0.5)
    for i in range(9):
        box("fin", (0.02, 0.44, 0.42), (-0.24 + i * 0.06, 0.0, 0.30), HEAT, 0.4, 0.55)
    cyl("fan_housing", 0.18, 0.10, (0.0, -0.28, 0.32), DARK, 0.4, 0.55, rot=(math.radians(90), 0, 0))
    for i in range(5):
        ang = i * math.pi * 2 / 5
        box("blade", (0.12, 0.025, 0.01), (0.05 * math.cos(ang), -0.30, 0.32 + 0.05 * math.sin(ang)),
            STEEL, 0.3, 0.7, rot=(0, ang, 0))
    cyl("duct", 0.07, 0.16, (0.22, 0.18, 0.52), COLD, 0.35, 0.45)
    cyl("duct2", 0.07, 0.16, (-0.22, 0.18, 0.52), HEAT, 0.35, 0.45)
    box("panel", (0.14, 0.03, 0.08), (0.18, -0.26, 0.52), (0.2, 0.55, 0.35), 0.2, 0.1, emit=1.0)
    box("foot_l", (0.10, 0.10, 0.04), (-0.24, -0.16, 0.02), DARK, 0.45, 0.5)
    box("foot_r", (0.10, 0.10, 0.04), (0.24, -0.16, 0.02), DARK, 0.45, 0.5)


def door_frame():
    box("left", (0.10, 0.16, 1.00), (-0.45, 0, 0.50), FRAME, 0.4, 0.55)
    box("right", (0.10, 0.16, 1.00), (0.45, 0, 0.50), FRAME, 0.4, 0.55)
    box("top", (1.00, 0.16, 0.10), (0, 0, 0.95), FRAME, 0.4, 0.55)
    box("sill", (1.00, 0.18, 0.06), (0, 0, 0.03), DARK, 0.45, 0.5)
    box("seal_l", (0.02, 0.04, 0.84), (-0.39, -0.06, 0.50), (0.08, 0.08, 0.09), 0.6)
    box("seal_r", (0.02, 0.04, 0.84), (0.39, -0.06, 0.50), (0.08, 0.08, 0.09), 0.6)
    cyl("hinge_a", 0.025, 0.08, (-0.40, -0.08, 0.22), STEEL, 0.3, 0.75)
    cyl("hinge_b", 0.025, 0.08, (-0.40, -0.08, 0.78), STEEL, 0.3, 0.75)
    box("lamp", (0.04, 0.03, 0.04), (0.0, -0.09, 0.96), (0.2, 0.8, 0.35), 0.2, 0.1, emit=2.0)


def door_leaf():
    box("leaf", (0.74, 0.05, 0.82), (0.02, -0.02, 0.50), LEAF, 0.38, 0.5)
    box("panel", (0.50, 0.016, 0.26), (0.04, -0.05, 0.62), (0.18, 0.22, 0.26), 0.4, 0.45)
    box("window", (0.26, 0.012, 0.14), (0.04, -0.055, 0.64), GLASS, 0.08, 0.0, emit=0.3)
    box("stripe", (0.66, 0.01, 0.035), (0.02, -0.05, 0.24), (0.75, 0.55, 0.12), 0.4, 0.2)
    cyl("handle", 0.016, 0.09, (0.28, -0.08, 0.48), STEEL, 0.3, 0.75, rot=(math.radians(90), 0, 0))
    cyl("barrel_a", 0.022, 0.07, (-0.40, -0.08, 0.22), STEEL, 0.3, 0.75)
    cyl("barrel_b", 0.022, 0.07, (-0.40, -0.08, 0.78), STEEL, 0.3, 0.75)
    for obj in meshes():
        set_origin(obj, (-0.40, -0.08, 0.0))


def storage():
    box("body", (0.86, 0.66, 0.58), (0, 0, 0.34), (0.26, 0.30, 0.28), 0.48, 0.4)
    box("lid", (0.90, 0.70, 0.07), (0, 0, 0.68), (0.16, 0.18, 0.18), 0.4, 0.5)
    box("recess", (0.62, 0.02, 0.34), (0, -0.335, 0.34), (0.18, 0.20, 0.19), 0.5, 0.3)
    for x in (-0.40, 0.40):
        box("rib", (0.05, 0.68, 0.56), (x, 0, 0.34), (0.14, 0.16, 0.16), 0.42, 0.5)
        box("corner_t", (0.08, 0.08, 0.08), (x, -0.30, 0.64), STEEL, 0.35, 0.65)
        box("corner_b", (0.08, 0.08, 0.08), (x, -0.30, 0.08), STEEL, 0.35, 0.65)
    box("latch", (0.12, 0.04, 0.08), (0, -0.36, 0.58), (0.62, 0.48, 0.18), 0.3, 0.7)
    box("handle", (0.22, 0.04, 0.04), (0, -0.36, 0.40), STEEL, 0.3, 0.7)
    box("band", (0.88, 0.04, 0.05), (0, 0, 0.50), COPPER, 0.4, 0.55)


def ladder():
    for x in (-0.20, 0.20):
        box("rail", (0.045, 0.035, 2.00), (x, 0.02, 1.00), STEEL, 0.35, 0.7)
        box("standoff_lo", (0.04, 0.10, 0.04), (x, 0.08, 0.18), DARK, 0.4, 0.55)
        box("standoff_hi", (0.04, 0.10, 0.04), (x, 0.08, 1.82), DARK, 0.4, 0.55)
        box("foot", (0.08, 0.08, 0.04), (x, 0.02, 0.02), DARK, 0.45, 0.5)
    for i in range(8):
        cyl("rung", 0.016, 0.40, (0, 0.02, 0.22 + i * 0.22), (0.5, 0.52, 0.54), 0.3, 0.75,
            rot=(0, math.radians(90), 0), verts=16)


FACES = (
    (1, 0, 0),
    (-1, 0, 0),
    (0, 1, 0),
    (0, -1, 0),
    (0, 0, 1),
    (0, 0, -1),
)


def gas_line(mask):
    sphere("hub", 0.07, (0, 0, 0), PIPE, 0.32, 0.7)
    if mask == 0:
        for axis in FACES:
            cyl("cap", 0.055, 0.03, (axis[0] * 0.08, axis[1] * 0.08, axis[2] * 0.08), DARK, 0.4, 0.55,
                rot=_axis_rot(axis))
        return
    for bit, axis in enumerate(FACES):
        if mask & (1 << bit) == 0:
            continue
        mid = (axis[0] * 0.25, axis[1] * 0.25, axis[2] * 0.25)
        end = (axis[0] * 0.48, axis[1] * 0.48, axis[2] * 0.48)
        rot = _axis_rot(axis)
        cyl("pipe", 0.05, 0.46, mid, PIPE, 0.32, 0.7, rot=rot)
        cyl("flange", 0.07, 0.03, end, DARK, 0.35, 0.65, rot=rot)


def _axis_rot(axis):
    if axis[0] != 0:
        return (0, math.radians(90), 0)
    if axis[1] != 0:
        return (math.radians(90), 0, 0)
    return (0, 0, 0)


def emit_joined(name, builder, dist=None):
    clear()
    builder()
    export_selected(os.path.join(MESH, name + ".glb"), meshes())
    if dist is not None:
        render_icon(os.path.join(ICON, name + ".png"), dist)


def main():
    os.makedirs(MESH, exist_ok=True)
    os.makedirs(ICON, exist_ok=True)

    emit_joined("SM_GasTank", gas_tank_body)
    clear()
    gas_tank_body()
    gas_tank_label("O2", O2)
    gas_tank_fill()
    render_icon(os.path.join(ICON, "SM_GasTank.png"), 1.8)
    clear()
    gas_tank_fill()
    export_selected(os.path.join(MESH, "SM_GasTankFill.glb"), meshes())
    for key, text, color in (
        ("Blank", "", STEEL),
        ("O2", "O2", O2),
        ("H2", "H2", H2),
        ("N2", "N2", N2),
    ):
        clear()
        gas_tank_label(text, color)
        export_selected(os.path.join(MESH, "SM_GasTankLabel" + key + ".glb"), meshes())

    emit_joined("SM_Oxygenator", oxygenator, 1.8)
    emit_joined("SM_ThermalControlUnit", thermal, 1.6)
    emit_joined("SM_Storage", storage, 1.8)
    emit_joined("SM_Ladder", ladder, 2.4)

    clear()
    door_frame()
    export_selected(os.path.join(MESH, "SM_DoorFrame.glb"), meshes())
    clear()
    door_leaf()
    export_selected(os.path.join(MESH, "SM_DoorLeaf.glb"), meshes())
    clear()
    door_frame()
    door_leaf()
    export_selected(os.path.join(MESH, "SM_Door.glb"), meshes())
    render_icon(os.path.join(ICON, "SM_Door.png"), 2.0)

    names = []
    for mask in range(64):
        name = "SM_GasLine_{:02d}".format(mask)
        clear()
        gas_line(mask)
        export_selected(os.path.join(MESH, name + ".glb"), meshes())
        names.append(name)
    clear()
    gas_line(3)
    render_icon(os.path.join(ICON, "SM_GasLine.png"), 1.2)
    clear()
    gas_line(7)
    render_icon(os.path.join(ICON, "SM_GasLineTee.png"), 1.2)

    manifest = {
        "voxel_m": 1.0,
        "gas_line_bits": {
            "0": "+X",
            "1": "-X",
            "2": "+Y",
            "3": "-Y",
            "4": "+Z",
            "5": "-Z",
        },
        "gas_line_meshes": names,
        "gas_tank_fits_m": [1.0, 1.0, 1.0],
        "oxygenator_fits_m": [1.0, 1.0, 1.0],
        "thermal_fits_m": [0.7, 0.7, 0.6],
        "door_fits_m": [1.0, 0.2, 1.0],
        "ladder_height_m": 2.0,
        "storage_fits_m": [0.92, 0.72, 0.76],
    }
    with open(os.path.join(ART, "manifest.json"), "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=2)
    print("done gas art")


if __name__ == "__main__":
    main()
