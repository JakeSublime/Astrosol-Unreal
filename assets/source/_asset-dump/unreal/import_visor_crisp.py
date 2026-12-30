"""Import crisp visor crack maps and the darker, less yellow shade pane."""
import os
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "visor_crisp_result.txt")
TEX = os.path.join(PROJECT_DIR, "temp", "_asset-dump", "helmet", "raw", "textures")
SHADE_SRC = os.path.join(TEX, "shade_albedo.png")
MASTER_FOLDER = "/Game/Astrosol/Materials/Masters"
VISOR_MASTER = MASTER_FOLDER + "/M_VisorGlass.M_VisorGlass"
SHADE_MASTER = MASTER_FOLDER + "/M_VisorShade.M_VisorShade"
MAT_FOLDER = "/Game/Astrosol/Equipment/Suit/Materials"
TEX_FOLDER = "/Game/Astrosol/Equipment/Suit/Textures"
VISOR_BASE_OPACITY = 0.18
SHADE_OPACITY = 0.72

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


def configure_sharp(asset, color):
    if asset is None:
        return
    asset.set_editor_property("srgb", bool(color))
    # Opacity maps stay linear and uncompressed so the crack lines keep hard edges.
    if color:
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    else:
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
    asset.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    try:
        asset.set_editor_property("filter", unreal.TextureFilter.TF_DEFAULT)
    except Exception as exc:
        log_failure("Crisp visor filter", "import_visor_crisp.configure_sharp", str(exc))
    EDITOR_ASSET.save_asset(asset.get_path_name())


def import_texture(src, dest_name, color):
    if not os.path.isfile(src):
        log_failure("Crisp visor missing texture", "import_visor_crisp.import_texture", src)
        return None
    ensure_dir(TEX_FOLDER)
    task = unreal.AssetImportTask()
    task.filename = src.replace("\\", "/")
    task.destination_path = TEX_FOLDER
    task.destination_name = dest_name
    task.automated = True
    task.save = True
    task.replace_existing = True
    ASSET_TOOLS.import_asset_tasks([task])
    texture = load(TEX_FOLDER + "/{}.{}".format(dest_name, dest_name))
    if texture is None:
        log_failure("Crisp visor import produced nothing", "import_visor_crisp.import_texture", src)
        return None
    configure_sharp(texture, color)
    add("imported {}".format(dest_name))
    return texture


def rebuild_visor_master(opacity_default, color_default):
    mat = load(VISOR_MASTER)
    if mat is None:
        log_failure("Crisp visor master", "import_visor_crisp.rebuild_visor_master", "M_VisorGlass is missing")
        return None
    MEL.delete_all_material_expressions(mat)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    try:
        mat.set_editor_property("used_with_skeletal_mesh", True)
    except Exception as exc:
        log_failure("Crisp visor skeletal flag", "import_visor_crisp.rebuild_visor_master", str(exc))
    color = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -720, -160)
    color.set_editor_property("parameter_name", "BaseColor")
    if color_default is not None:
        color.set_editor_property("texture", color_default)
    opacity_map = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -720, 40)
    opacity_map.set_editor_property("parameter_name", "OpacityMap")
    opacity_map.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    if opacity_default is None:
        log_failure("Crisp visor opacity default", "import_visor_crisp.rebuild_visor_master", "T_VisorGlass_O is missing")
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
    # Hard line mask. Soft fringe below this stays off the pane.
    step = MEL.create_material_expression(mat, unreal.MaterialExpressionSubtract, -460, 20)
    floor = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -720, -20)
    floor.set_editor_property("r", 0.35)
    MEL.connect_material_expressions(opacity_map, "R", step, "A")
    MEL.connect_material_expressions(floor, "", step, "B")
    rise = MEL.create_material_expression(mat, unreal.MaterialExpressionDivide, -280, 20)
    span = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -460, 80)
    span.set_editor_property("r", 0.20)
    MEL.connect_material_expressions(step, "", rise, "A")
    MEL.connect_material_expressions(span, "", rise, "B")
    scratch_sat = MEL.create_material_expression(mat, unreal.MaterialExpressionClamp, -120, 20)
    MEL.connect_material_expressions(rise, "", scratch_sat, "")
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
    add("saved M_VisorGlass crisp lines")
    return mat


def set_instance(name, master, color, opacity_map, base_opacity):
    path = "{}/{}.{}".format(MAT_FOLDER, name, name)
    instance = load(path)
    if instance is None:
        log_failure("Crisp visor instance", "import_visor_crisp.set_instance", name + " is missing")
        return None
    MEL.set_material_instance_parent(instance, master)
    if color is not None:
        MEL.set_material_instance_texture_parameter_value(instance, "BaseColor", color)
    if opacity_map is not None:
        MEL.set_material_instance_texture_parameter_value(instance, "OpacityMap", opacity_map)
    MEL.set_material_instance_scalar_parameter_value(instance, "Opacity", 1.0)
    MEL.set_material_instance_scalar_parameter_value(instance, "BaseOpacity", base_opacity)
    EDITOR_ASSET.save_asset(instance.get_path_name())
    add("saved {} BaseOpacity {}".format(name, base_opacity))
    return instance


def set_shade(texture):
    mat = load(SHADE_MASTER)
    instance = load(MAT_FOLDER + "/MI_VisorShade.MI_VisorShade")
    if mat is None or instance is None:
        log_failure("Crisp shade", "import_visor_crisp.set_shade", "M_VisorShade or MI_VisorShade is missing")
        return
    if texture is not None:
        MEL.set_material_instance_texture_parameter_value(instance, "BaseColor", texture)
    MEL.set_material_instance_scalar_parameter_value(instance, "Opacity", SHADE_OPACITY)
    EDITOR_ASSET.save_asset(instance.get_path_name())
    add("saved MI_VisorShade opacity {}".format(SHADE_OPACITY))


def main():
    visor_a = import_texture(os.path.join(TEX, "glass_albedo.png"), "T_VisorGlass_A", True)
    visor_o = import_texture(os.path.join(TEX, "glass_opacity.png"), "T_VisorGlass_O", False)
    light_a = import_texture(os.path.join(TEX, "crack_light_albedo.png"), "T_CrackLight_A", True)
    light_o = import_texture(os.path.join(TEX, "crack_light_opacity.png"), "T_CrackLight_O", False)
    heavy_a = import_texture(os.path.join(TEX, "crack_heavy_albedo.png"), "T_CrackHeavy_A", True)
    heavy_o = import_texture(os.path.join(TEX, "crack_heavy_opacity.png"), "T_CrackHeavy_O", False)
    shade = import_texture(SHADE_SRC, "T_VisorShade_A", True)
    master = rebuild_visor_master(visor_o, visor_a)
    if master is None:
        return
    set_instance("MI_VisorGlass", master, visor_a, visor_o, VISOR_BASE_OPACITY)
    set_instance("MI_CrackLight", master, light_a, light_o, 0.0)
    set_instance("MI_CrackHeavy", master, heavy_a, heavy_o, 0.0)
    set_shade(shade)
    os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
    with open(RESULT_PATH, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


main()
