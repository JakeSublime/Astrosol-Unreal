"""Import the cleared visor and crack glass maps and point the glass materials at them."""
import os
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "clear_visor_import_result.txt")
TEX = os.path.join(PROJECT_DIR, "temp", "_asset-dump", "helmet", "raw", "textures")
DEST = "/Game/Astrosol/Equipment/Suit/Textures"
NESTED = "/Game/Astrosol/Equipment/Suit/Meshes/suit_with_helmet_rig/Textures"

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
    if kind == "normal":
        asset.set_editor_property("srgb", False)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    elif kind == "linear":
        asset.set_editor_property("srgb", False)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    else:
        asset.set_editor_property("srgb", True)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    EDITOR_ASSET.save_asset(asset.get_path_name())


def import_texture(src, dest_folder, dest_name, kind):
    if not os.path.isfile(src):
        log_failure("Clear visor import missing file", dest_name, src)
        return None
    if not EDITOR_ASSET.does_directory_exist(dest_folder):
        EDITOR_ASSET.make_directory(dest_folder)
    task = unreal.AssetImportTask()
    task.filename = src
    task.destination_path = dest_folder
    task.destination_name = dest_name
    task.automated = True
    task.save = True
    task.replace_existing = True
    ASSET_TOOLS.import_asset_tasks([task])
    path = "{}/{}.{}".format(dest_folder, dest_name, dest_name)
    asset = EDITOR_ASSET.load_asset(path) if EDITOR_ASSET.does_asset_exist(path) else None
    if asset is None and task.imported_object_paths:
        asset = EDITOR_ASSET.load_asset(task.imported_object_paths[0])
    if asset is None:
        log_failure("Clear visor import produced nothing", dest_name, src)
        return None
    configure_texture(asset, kind)
    add("imported {} -> {}".format(dest_name, asset.get_path_name()))
    return asset


def set_instance_texture(instance, name, texture):
    if instance is None or texture is None:
        return
    MEL.set_material_instance_texture_parameter_value(instance, name, texture)


def main():
    visor_a = import_texture(os.path.join(TEX, "glass_albedo.png"), DEST, "T_VisorGlass_A", "color")
    visor_n = import_texture(os.path.join(TEX, "glass_normal.png"), DEST, "T_VisorGlass_N", "normal")
    visor_r = import_texture(os.path.join(TEX, "glass_rough.png"), DEST, "T_VisorGlass_R", "linear")
    light_a = import_texture(os.path.join(TEX, "crack_light_albedo.png"), DEST, "T_CrackLight_A", "color")
    light_n = import_texture(os.path.join(TEX, "crack_light_normal.png"), DEST, "T_CrackLight_N", "normal")
    light_r = import_texture(os.path.join(TEX, "crack_light_rough.png"), DEST, "T_CrackLight_R", "linear")
    heavy_a = import_texture(os.path.join(TEX, "crack_heavy_albedo.png"), DEST, "T_CrackHeavy_A", "color")
    heavy_n = import_texture(os.path.join(TEX, "crack_heavy_normal.png"), DEST, "T_CrackHeavy_N", "normal")
    heavy_r = import_texture(os.path.join(TEX, "crack_heavy_rough.png"), DEST, "T_CrackHeavy_R", "linear")

    # Keep the nested crack names the old load path used, now as clear glass with the crack line.
    import_texture(os.path.join(TEX, "crack_light_albedo.png"), NESTED, "crack_light", "color")
    import_texture(os.path.join(TEX, "crack_heavy_albedo.png"), NESTED, "crack_heavy", "color")
    import_texture(os.path.join(TEX, "glass_albedo.png"), NESTED, "glass_albedo", "color")
    import_texture(os.path.join(TEX, "glass_normal.png"), NESTED, "glass_normal", "normal")
    import_texture(os.path.join(TEX, "glass_rough.png"), NESTED, "glass_rough", "linear")

    glass = EDITOR_ASSET.load_asset("/Game/Astrosol/Materials/Masters/M_Glass.M_Glass")
    if glass is None:
        log_failure("Clear visor glass master", "import_clear_visor.main", "M_Glass is missing")
    else:
        try:
            glass.set_editor_property("used_with_skeletal_mesh", True)
        except Exception as exc:
            log_failure("Clear visor skeletal flag", "import_clear_visor.main", str(exc))
        MEL.recompile_material(glass)
        EDITOR_ASSET.save_asset(glass.get_path_name())
        add("saved M_Glass")

    visor = EDITOR_ASSET.load_asset("/Game/Astrosol/Equipment/Suit/Materials/MI_VisorGlass.MI_VisorGlass")
    if visor is None:
        log_failure("Clear visor instance", "import_clear_visor.main", "MI_VisorGlass is missing")
    else:
        set_instance_texture(visor, "BaseColor", visor_a)
        set_instance_texture(visor, "Normal", visor_n)
        set_instance_texture(visor, "Roughness", visor_r)
        MEL.set_material_instance_scalar_parameter_value(visor, "Opacity", 0.16)
        EDITOR_ASSET.save_asset(visor.get_path_name())
        add("saved MI_VisorGlass opacity 0.16")

    for name, albedo, normal, rough in (
        ("MI_CrackLight", light_a, light_n, light_r),
        ("MI_CrackHeavy", heavy_a, heavy_n, heavy_r),
    ):
        path = "/Game/Astrosol/Equipment/Suit/Materials/{}.{}".format(name, name)
        instance = EDITOR_ASSET.load_asset(path) if EDITOR_ASSET.does_asset_exist(path) else None
        if instance is None:
            log_failure("Clear visor crack instance", "import_clear_visor.main", name + " is missing")
            continue
        if glass is not None:
            MEL.set_material_instance_parent(instance, glass)
        set_instance_texture(instance, "BaseColor", albedo)
        set_instance_texture(instance, "Normal", normal)
        set_instance_texture(instance, "Roughness", rough)
        MEL.set_material_instance_scalar_parameter_value(instance, "Opacity", 0.18)
        EDITOR_ASSET.save_asset(instance.get_path_name())
        add("saved " + name)

    os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
    with open(RESULT_PATH, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


main()
