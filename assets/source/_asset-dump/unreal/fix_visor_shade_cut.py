"""Give the visor a brightness cut and make the shade an unlit gold pane."""
import os
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "visor_shade_cut_result.txt")
SHADE_SRC = os.path.join(PROJECT_DIR, "temp", "_asset-dump", "helmet", "raw", "textures", "shade_albedo.png")
MASTER_FOLDER = "/Game/Astrosol/Materials/Masters"
VISOR_MASTER = MASTER_FOLDER + "/M_VisorGlass.M_VisorGlass"
SHADE_MASTER = MASTER_FOLDER + "/M_VisorShade"
MAT_FOLDER = "/Game/Astrosol/Equipment/Suit/Materials"
TEX_FOLDER = "/Game/Astrosol/Equipment/Suit/Textures"
# Godot visor glass alpha. The pane uses that cut to lower landscape brightness.
VISOR_BASE_OPACITY = 0.18
# Godot shade alpha. The lowered pane stays the sole sunlight cut.
SHADE_OPACITY = 0.58

ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDITOR_ASSET = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
lines = []


def log_failure(record_name, where, why):
    line = "{} | {} | where={} | why={}\n".format(
        datetime.now().strftime("%Y.%m.%d-%H.%M.%S"),
        record_name,
        where,
        why,
    )
    os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(line)
    unreal.log_error(line.strip())
    lines.append(line.strip())


def add(text):
    lines.append(text)
    unreal.log(text)


def load(path):
    if EDITOR_ASSET.does_asset_exist(path):
        return EDITOR_ASSET.load_asset(path)
    return None


def ensure_dir(path):
    if not EDITOR_ASSET.does_directory_exist(path):
        EDITOR_ASSET.make_directory(path)


def import_shade_texture():
    if not os.path.isfile(SHADE_SRC):
        log_failure("Shade cut missing texture", "fix_visor_shade_cut.import_shade_texture", SHADE_SRC)
        return None
    ensure_dir(TEX_FOLDER)
    task = unreal.AssetImportTask()
    task.filename = SHADE_SRC
    task.destination_path = TEX_FOLDER
    task.destination_name = "T_VisorShade_A"
    task.automated = True
    task.save = True
    task.replace_existing = True
    ASSET_TOOLS.import_asset_tasks([task])
    texture = load(TEX_FOLDER + "/T_VisorShade_A.T_VisorShade_A")
    if texture is None:
        log_failure("Shade cut import produced nothing", "fix_visor_shade_cut.import_shade_texture", SHADE_SRC)
        return None
    texture.set_editor_property("srgb", True)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    EDITOR_ASSET.save_asset(texture.get_path_name())
    add("imported T_VisorShade_A")
    return texture


def rebuild_visor_master():
    mat = load(VISOR_MASTER)
    if mat is None:
        log_failure("Visor cut master", "fix_visor_shade_cut.rebuild_visor_master", "M_VisorGlass is missing")
        return None
    opacity_default = load(TEX_FOLDER + "/T_VisorGlass_O.T_VisorGlass_O")
    color_default = load(TEX_FOLDER + "/T_VisorGlass_A.T_VisorGlass_A")
    MEL.delete_all_material_expressions(mat)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    try:
        mat.set_editor_property("used_with_skeletal_mesh", True)
    except Exception as exc:
        log_failure("Visor cut skeletal flag", "fix_visor_shade_cut.rebuild_visor_master", str(exc))
    color = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -720, -160)
    color.set_editor_property("parameter_name", "BaseColor")
    if color_default is not None:
        color.set_editor_property("texture", color_default)
    opacity_map = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -720, 40)
    opacity_map.set_editor_property("parameter_name", "OpacityMap")
    opacity_map.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    if opacity_default is None:
        log_failure("Visor cut opacity default", "fix_visor_shade_cut.rebuild_visor_master", "T_VisorGlass_O is missing")
    else:
        opacity_map.set_editor_property("texture", opacity_default)
    opacity = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -720, 240)
    opacity.set_editor_property("parameter_name", "Opacity")
    opacity.set_editor_property("default_value", 1.0)
    base_opacity = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -720, 340)
    base_opacity.set_editor_property("parameter_name", "BaseOpacity")
    base_opacity.set_editor_property("default_value", 0.0)
    scratch = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -460, 140)
    MEL.connect_material_expressions(opacity_map, "R", scratch, "A")
    MEL.connect_material_expressions(opacity, "", scratch, "B")
    cut = MEL.create_material_expression(mat, unreal.MaterialExpressionMax, -240, 220)
    MEL.connect_material_expressions(scratch, "", cut, "A")
    MEL.connect_material_expressions(base_opacity, "", cut, "B")
    scratch_mask = MEL.create_material_expression(mat, unreal.MaterialExpressionDivide, -460, 20)
    scratch_floor = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -720, -20)
    scratch_floor.set_editor_property("r", 0.02)
    MEL.connect_material_expressions(opacity_map, "R", scratch_mask, "A")
    MEL.connect_material_expressions(scratch_floor, "", scratch_mask, "B")
    scratch_sat = MEL.create_material_expression(mat, unreal.MaterialExpressionClamp, -280, 20)
    MEL.connect_material_expressions(scratch_mask, "", scratch_sat, "")
    dark = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -460, -200)
    dark.set_editor_property("constant", unreal.LinearColor(0.0, 0.0, 0.0, 1.0))
    tint = MEL.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -80, -80)
    MEL.connect_material_expressions(dark, "", tint, "A")
    MEL.connect_material_expressions(color, "RGB", tint, "B")
    MEL.connect_material_expressions(scratch_sat, "", tint, "Alpha")
    MEL.connect_material_property(tint, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(cut, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    EDITOR_ASSET.save_asset(mat.get_path_name())
    add("saved M_VisorGlass brightness cut")
    return mat


def set_instance_cut(name, master, base_opacity):
    path = "{}/{}.{}".format(MAT_FOLDER, name, name)
    instance = load(path)
    if instance is None:
        log_failure("Visor cut instance", "fix_visor_shade_cut.set_instance_cut", name + " is missing")
        return None
    MEL.set_material_instance_parent(instance, master)
    MEL.set_material_instance_scalar_parameter_value(instance, "Opacity", 1.0)
    MEL.set_material_instance_scalar_parameter_value(instance, "BaseOpacity", base_opacity)
    EDITOR_ASSET.save_asset(instance.get_path_name())
    add("saved {} BaseOpacity {}".format(name, base_opacity))
    return instance


def make_shade_master(texture):
    ensure_dir(MASTER_FOLDER)
    mat = load(SHADE_MASTER) if EDITOR_ASSET.does_asset_exist(SHADE_MASTER) else None
    if mat is None:
        factory = unreal.MaterialFactoryNew()
        mat = ASSET_TOOLS.create_asset("M_VisorShade", MASTER_FOLDER, unreal.Material, factory)
    if mat is None:
        log_failure("Shade cut master", "fix_visor_shade_cut.make_shade_master", "M_VisorShade could not be created")
        return None
    MEL.delete_all_material_expressions(mat)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    try:
        mat.set_editor_property("used_with_skeletal_mesh", True)
    except Exception as exc:
        log_failure("Shade cut skeletal flag", "fix_visor_shade_cut.make_shade_master", str(exc))
    color = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -420, -40)
    color.set_editor_property("parameter_name", "BaseColor")
    if texture is not None:
        color.set_editor_property("texture", texture)
    opacity = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -420, 160)
    opacity.set_editor_property("parameter_name", "Opacity")
    opacity.set_editor_property("default_value", SHADE_OPACITY)
    MEL.connect_material_property(color, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    EDITOR_ASSET.save_asset(mat.get_path_name())
    add("saved M_VisorShade")
    return mat


def set_shade_instance(master, texture):
    path = MAT_FOLDER + "/MI_VisorShade.MI_VisorShade"
    instance = load(path)
    if instance is None:
        log_failure("Shade cut instance", "fix_visor_shade_cut.set_shade_instance", "MI_VisorShade is missing")
        return None
    MEL.set_material_instance_parent(instance, master)
    if texture is not None:
        MEL.set_material_instance_texture_parameter_value(instance, "BaseColor", texture)
    MEL.set_material_instance_scalar_parameter_value(instance, "Opacity", SHADE_OPACITY)
    EDITOR_ASSET.save_asset(instance.get_path_name())
    add("saved MI_VisorShade")
    return instance


def main():
    texture = import_shade_texture()
    visor_master = rebuild_visor_master()
    if visor_master is None:
        return
    set_instance_cut("MI_VisorGlass", visor_master, VISOR_BASE_OPACITY)
    set_instance_cut("MI_CrackLight", visor_master, 0.0)
    set_instance_cut("MI_CrackHeavy", visor_master, 0.0)
    shade_master = make_shade_master(texture)
    if shade_master is None:
        return
    set_shade_instance(shade_master, texture)
    os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
    with open(RESULT_PATH, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


main()
