"""Make the interior visor and crack panes clear unshaded glass."""
import os
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "visor_clear_glass_result.txt")
TEX = os.path.join(PROJECT_DIR, "temp", "_asset-dump", "helmet", "raw", "textures")
DEST = "/Game/Astrosol/Equipment/Suit/Textures"
MASTER_FOLDER = "/Game/Astrosol/Materials/Masters"
MASTER_PATH = MASTER_FOLDER + "/M_VisorGlass.M_VisorGlass"
MAT_FOLDER = "/Game/Astrosol/Equipment/Suit/Materials"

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


def configure_texture(asset, kind):
    if asset is None:
        return
    if kind == "linear":
        asset.set_editor_property("srgb", False)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    else:
        asset.set_editor_property("srgb", True)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    EDITOR_ASSET.save_asset(asset.get_path_name())


def import_texture(src, dest_name, kind):
    if not os.path.isfile(src):
        log_failure("Clear visor import missing file", dest_name, src)
        return None
    if not EDITOR_ASSET.does_directory_exist(DEST):
        EDITOR_ASSET.make_directory(DEST)
    task = unreal.AssetImportTask()
    task.filename = src
    task.destination_path = DEST
    task.destination_name = dest_name
    task.automated = True
    task.save = True
    task.replace_existing = True
    ASSET_TOOLS.import_asset_tasks([task])
    path = "{}/{}.{}".format(DEST, dest_name, dest_name)
    asset = EDITOR_ASSET.load_asset(path) if EDITOR_ASSET.does_asset_exist(path) else None
    if asset is None and task.imported_object_paths:
        asset = EDITOR_ASSET.load_asset(task.imported_object_paths[0])
    if asset is None:
        log_failure("Clear visor import produced nothing", dest_name, src)
        return None
    configure_texture(asset, kind)
    add("imported {} -> {}".format(dest_name, asset.get_path_name()))
    return asset


def ensure_master(default_opacity):
    if not EDITOR_ASSET.does_directory_exist(MASTER_FOLDER):
        EDITOR_ASSET.make_directory(MASTER_FOLDER)
    mat = EDITOR_ASSET.load_asset(MASTER_PATH) if EDITOR_ASSET.does_asset_exist(MASTER_PATH) else None
    if mat is None:
        factory = unreal.MaterialFactoryNew()
        mat = ASSET_TOOLS.create_asset("M_VisorGlass", MASTER_FOLDER, unreal.Material, factory)
    if mat is None:
        log_failure("Clear visor master", "fix_visor_clear_glass.ensure_master", "M_VisorGlass could not be created")
        return None
    MEL.delete_all_material_expressions(mat)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    try:
        mat.set_editor_property("used_with_skeletal_mesh", True)
    except Exception as exc:
        log_failure("Clear visor skeletal flag", "fix_visor_clear_glass.ensure_master", str(exc))
    color = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -480, -80)
    color.set_editor_property("parameter_name", "BaseColor")
    opacity_map = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -480, 140)
    opacity_map.set_editor_property("parameter_name", "OpacityMap")
    opacity_map.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    if default_opacity is None:
        log_failure("Clear visor opacity default", "fix_visor_clear_glass.ensure_master", "T_VisorGlass_O is missing, so M_VisorGlass cannot compile a linear opacity sample")
    else:
        opacity_map.set_editor_property("texture", default_opacity)
    opacity = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -480, 340)
    opacity.set_editor_property("parameter_name", "Opacity")
    opacity.set_editor_property("default_value", 1.0)
    mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -180, 220)
    MEL.connect_material_expressions(opacity_map, "R", mul, "A")
    MEL.connect_material_expressions(opacity, "", mul, "B")
    base_opacity = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -480, 440)
    base_opacity.set_editor_property("parameter_name", "BaseOpacity")
    base_opacity.set_editor_property("default_value", 0.0)
    cut = MEL.create_material_expression(mat, unreal.MaterialExpressionMax, -40, 280)
    MEL.connect_material_expressions(mul, "", cut, "A")
    MEL.connect_material_expressions(base_opacity, "", cut, "B")
    MEL.connect_material_property(color, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(cut, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    EDITOR_ASSET.save_asset(mat.get_path_name())
    add("saved M_VisorGlass")
    return mat


def ensure_instance(name, master, color, opacity_map):
    path = "{}/{}.{}".format(MAT_FOLDER, name, name)
    instance = EDITOR_ASSET.load_asset(path) if EDITOR_ASSET.does_asset_exist(path) else None
    if instance is None:
        factory = unreal.MaterialInstanceConstantFactoryNew()
        instance = ASSET_TOOLS.create_asset(name, MAT_FOLDER, unreal.MaterialInstanceConstant, factory)
    if instance is None:
        log_failure("Clear visor instance", "fix_visor_clear_glass.ensure_instance", name + " could not be created")
        return None
    MEL.set_material_instance_parent(instance, master)
    if color is not None:
        MEL.set_material_instance_texture_parameter_value(instance, "BaseColor", color)
    if opacity_map is not None:
        MEL.set_material_instance_texture_parameter_value(instance, "OpacityMap", opacity_map)
    MEL.set_material_instance_scalar_parameter_value(instance, "Opacity", 1.0)
    MEL.set_material_instance_scalar_parameter_value(instance, "BaseOpacity", 0.18 if name == "MI_VisorGlass" else 0.0)
    EDITOR_ASSET.save_asset(instance.get_path_name())
    add("saved " + name)
    return instance


def main():
    visor_a = import_texture(os.path.join(TEX, "glass_albedo.png"), "T_VisorGlass_A", "color")
    visor_o = import_texture(os.path.join(TEX, "glass_opacity.png"), "T_VisorGlass_O", "linear")
    light_a = import_texture(os.path.join(TEX, "crack_light_albedo.png"), "T_CrackLight_A", "color")
    light_o = import_texture(os.path.join(TEX, "crack_light_opacity.png"), "T_CrackLight_O", "linear")
    heavy_a = import_texture(os.path.join(TEX, "crack_heavy_albedo.png"), "T_CrackHeavy_A", "color")
    heavy_o = import_texture(os.path.join(TEX, "crack_heavy_opacity.png"), "T_CrackHeavy_O", "linear")
    master = ensure_master(visor_o)
    if master is None:
        return
    ensure_instance("MI_VisorGlass", master, visor_a, visor_o)
    ensure_instance("MI_CrackLight", master, light_a, light_o)
    ensure_instance("MI_CrackHeavy", master, heavy_a, heavy_o)
    os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
    with open(RESULT_PATH, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


main()
