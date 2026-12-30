"""Import the original Godot gas giant and keep faint rings visible."""
import os
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "godot_giant_import_result.txt")
SRC = os.path.join(PROJECT_DIR, "assets", "art", "skybox", "gas giant", "gas_giant_2.png")
ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDITOR_ASSET = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
MASTER_FOLDER = "/Game/Astrosol/Materials/Masters"
MASTER_PATH = MASTER_FOLDER + "/M_GasGiant"
TEX_PATH = "/Game/Astrosol/Sky/Textures/T_GasGiant.T_GasGiant"
MI_PATH = "/Game/Astrosol/Sky/Materials/MI_GasGiant.MI_GasGiant"
lines = []

# Godot cuts near-black with smoothstep on the picture values.
# Unreal samples sRGB textures as linear, so the cut uses the picture values again.
GIANT_OPACITY_CODE = """
float3 lin = Color;
float3 srgb;
srgb.r = lin.r <= 0.0031308 ? lin.r * 12.92 : 1.055 * pow(max(lin.r, 0.0), 1.0 / 2.4) - 0.055;
srgb.g = lin.g <= 0.0031308 ? lin.g * 12.92 : 1.055 * pow(max(lin.g, 0.0), 1.0 / 2.4) - 0.055;
srgb.b = lin.b <= 0.0031308 ? lin.b * 12.92 : 1.055 * pow(max(lin.b, 0.0), 1.0 / 2.4) - 0.055;
float lum = max(srgb.r, max(srgb.g, srgb.b));
float t = saturate(lum / (48.0 / 255.0));
float cut = t * t * (3.0 - 2.0 * t);
return Alpha * cut;
"""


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


def ensure_dir(path):
    if not EDITOR_ASSET.does_directory_exist(path):
        EDITOR_ASSET.make_directory(path)


def make_giant_master(texture):
    ensure_dir(MASTER_FOLDER)
    mat = EDITOR_ASSET.load_asset(MASTER_PATH) if EDITOR_ASSET.does_asset_exist(MASTER_PATH) else None
    if mat is None:
        factory = unreal.MaterialFactoryNew()
        mat = ASSET_TOOLS.create_asset("M_GasGiant", MASTER_FOLDER, unreal.Material, factory)
    if mat is None:
        log_failure("Godot giant master", "import_godot_giant.make_giant_master", "M_GasGiant could not be created")
        return None
    MEL.delete_all_material_expressions(mat)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    tex = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -520, -40)
    tex.set_editor_property("parameter_name", "SkyTexture")
    if texture is not None:
        tex.set_editor_property("texture", texture)
    custom = MEL.create_material_expression(mat, unreal.MaterialExpressionCustom, -180, 80)
    custom.set_editor_property("description", "GodotGiantNearBlackCut")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    custom.set_editor_property("code", GIANT_OPACITY_CODE)
    color_in = unreal.CustomInput()
    color_in.set_editor_property("input_name", "Color")
    alpha_in = unreal.CustomInput()
    alpha_in.set_editor_property("input_name", "Alpha")
    custom.set_editor_property("inputs", [color_in, alpha_in])
    if not MEL.connect_material_expressions(tex, "RGB", custom, "Color"):
        log_failure("Godot giant master", "import_godot_giant.make_giant_master", "SkyTexture RGB did not connect to the near-black cut")
    if not MEL.connect_material_expressions(tex, "A", custom, "Alpha"):
        log_failure("Godot giant master", "import_godot_giant.make_giant_master", "SkyTexture alpha did not connect to the near-black cut")
    MEL.connect_material_property(tex, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(custom, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    EDITOR_ASSET.save_asset(mat.get_path_name())
    add("saved M_GasGiant")
    return mat


def main():
    if not os.path.isfile(SRC):
        log_failure("Godot giant import missing file", "import_godot_giant.main", SRC)
        return
    task = unreal.AssetImportTask()
    task.filename = SRC
    task.destination_path = "/Game/Astrosol/Sky/Textures"
    task.destination_name = "T_GasGiant"
    task.automated = True
    task.save = True
    task.replace_existing = True
    ASSET_TOOLS.import_asset_tasks([task])
    texture = EDITOR_ASSET.load_asset(TEX_PATH)
    if texture is None:
        log_failure("Godot giant import produced nothing", "import_godot_giant.main", SRC)
        return
    texture.set_editor_property("srgb", True)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    EDITOR_ASSET.save_asset(texture.get_path_name())
    add("imported T_GasGiant from original gas_giant_2")
    master = make_giant_master(texture)
    if master is None:
        return
    instance = EDITOR_ASSET.load_asset(MI_PATH)
    if instance is None:
        log_failure("Godot giant material", "import_godot_giant.main", "MI_GasGiant is missing")
        return
    MEL.set_material_instance_parent(instance, master)
    MEL.set_material_instance_texture_parameter_value(instance, "SkyTexture", texture)
    EDITOR_ASSET.save_asset(instance.get_path_name())
    add("saved MI_GasGiant on M_GasGiant")
    os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
    with open(RESULT_PATH, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


main()
