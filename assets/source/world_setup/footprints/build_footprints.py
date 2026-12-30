"""Import boot print textures and build /Game/Astrosol/Effects/Footprints/M_Footprint.

UnrealEditor-Cmd.exe Astrosol.uproject -unattended -nullrhi -ExecutePythonScript="<this file>"
Saves only the footprint textures and material. Does not save the map.
"""
import os
import traceback
from datetime import datetime

import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
HERE = os.path.join(PROJECT, "assets", "source", "world_setup", "footprints")
WORK = os.path.join(PROJECT, "temp", "footprints")
DEST = "/Game/Astrosol/Effects/Footprints"
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MP = unreal.MaterialProperty
OUT = []
os.makedirs(WORK, exist_ok=True)


def add(*parts):
    OUT.append(" ".join(str(part) for part in parts))


def fail(what, why):
    line = "{} | {} | where=build_footprints | why={}".format(
        datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), what, why)
    with open(os.path.join(PROJECT, "temp", "game.log"), "a", encoding="utf-8") as handle:
        handle.write(line + "\n")
    OUT.append(line)


def E(material, cls, x=-900, y=0, **kwargs):
    node = MEL.create_material_expression(material, getattr(unreal, "MaterialExpression" + cls), x, y)
    for key, value in kwargs.items():
        node.set_editor_property(key, value)
    return node


def C(src, src_out, dst, dst_in):
    if not MEL.connect_material_expressions(src, src_out, dst, dst_in):
        names = [str(name) for name in MEL.get_material_expression_input_names(dst)]
        raise RuntimeError("connect failed {} -> {} (has {})".format(src.get_name(), dst_in, names))


def P(src, src_out, prop):
    if not MEL.connect_material_property(src, src_out, getattr(MP, "MP_" + prop)):
        raise RuntimeError("connect failed " + prop)


def import_texture(filename, asset_name, *, normal=False, mask=False):
    source = os.path.join(HERE, filename)
    if not os.path.isfile(source):
        raise RuntimeError("missing texture source " + source)
    path = DEST + "/" + asset_name
    task = unreal.AssetImportTask()
    task.filename = source
    task.destination_path = DEST
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = False
    TOOLS.import_asset_tasks([task])
    texture = EAL.load_asset(path)
    if not texture:
        raise RuntimeError("import failed for " + path)
    texture.set_editor_property("srgb", False)
    if normal:
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
    elif mask:
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
    EAL.save_asset(path, False)
    add("imported", path, "normal" if normal else "mask")
    return texture


def ensure_folder():
    if not EAL.does_directory_exist(DEST):
        EAL.make_directory(DEST)


def build_material(mask, normal):
    path = DEST + "/M_Footprint"
    if EAL.does_asset_exist(path):
        material = EAL.load_asset(path)
        for _ in range(5):
            MEL.delete_all_material_expressions(material)
            if not MEL.get_material_expressions(material):
                break
    else:
        material = TOOLS.create_asset("M_Footprint", DEST, unreal.Material, unreal.MaterialFactoryNew())

    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    # UE 5.9 dropped DecalBlendMode. Domain plus connected Base Color, Normal, and
    # Opacity is what writes the print into the GBuffer / DBuffer so the tread
    # darkens and catches the sun, gas giant, and flashlight.
    material.set_editor_property("two_sided", False)

    mask_sample = E(material, "TextureSample", -900, -80, texture=mask)
    normal_sample = E(material, "TextureSample", -900, 180, texture=normal)
    try:
        normal_sample.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    except Exception:
        add("sampler_type normal skipped")

    decal_color = E(material, "DecalColor", -900, 420)
    # Default pin is RGB. Alpha is the named A output, which SetDecalColor writes per print.
    # Part coverage lets the ground show through. Pressed lugs cover the most.
    strength = E(material, "Multiply", -620, 300, const_b=0.7)
    C(mask_sample, "R", strength, "A")
    opacity = E(material, "Multiply", -360, 300)
    C(strength, "", opacity, "A")
    C(decal_color, "A", opacity, "B")

    dark = E(material, "Constant3Vector", -620, -80, constant=unreal.LinearColor(0.14, 0.125, 0.11, 1.0))
    P(dark, "", "BASE_COLOR")
    P(normal_sample, "RGB", "NORMAL")
    P(opacity, "", "OPACITY")

    compiled = list(MEL.recompile_material(material) or [])
    stats = MEL.get_statistics(material)
    ps = stats.get_editor_property("num_pixel_shader_instructions")
    add("compiled", compiled, "ps", ps)
    if compiled or ps <= 0:
        raise RuntimeError("M_Footprint did not compile: {}".format(compiled))

    domain = material.get_editor_property("material_domain")
    blend = material.get_editor_property("blend_mode")
    add("domain", domain, "blend", blend)
    if domain != unreal.MaterialDomain.MD_DEFERRED_DECAL:
        raise RuntimeError("M_Footprint is not a deferred decal")
    expressions = [expr.get_class().get_name() for expr in MEL.get_material_expressions(material)]
    add("expressions", expressions)
    if "MaterialExpressionDecalColor" not in expressions:
        raise RuntimeError("Decal Color node is missing from M_Footprint")

    EAL.save_asset(path, False)
    add("saved", path)
    return material


def verify_decal_color():
    # Engine 5.9 keeps UDecalComponent.DecalColor and the Decal Color material node.
    # Per-print fade writes alpha through SetDecalColor so one material serves every print.
    add("decal_color_api", hasattr(unreal, "DecalComponent"), hasattr(unreal, "MaterialExpressionDecalColor"))
    if not hasattr(unreal, "MaterialExpressionDecalColor"):
        raise RuntimeError("MaterialExpressionDecalColor is missing in this engine version")
    add("decal_color_alpha_pin", "A")


try:
    verify_decal_color()
    ensure_folder()
    mask = import_texture("T_Footprint.png", "T_Footprint", mask=True)
    normal = import_texture("T_Footprint_N.png", "T_Footprint_N", normal=True)
    build_material(mask, normal)
    add("done")
except Exception:
    fail("Footprint material build failed", traceback.format_exc())
    add("failed")

with open(os.path.join(WORK, "build_result.txt"), "w", encoding="utf-8") as handle:
    handle.write("\n".join(OUT) + "\n")
