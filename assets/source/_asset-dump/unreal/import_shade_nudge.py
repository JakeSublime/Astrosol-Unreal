"""Import the less-yellow, slightly darker sunshade pane."""
import os
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "shade_nudge_result.txt")
SHADE_SRC = os.path.join(PROJECT_DIR, "temp", "_asset-dump", "helmet", "raw", "textures", "shade_albedo.png")
MAT_FOLDER = "/Game/Astrosol/Equipment/Suit/Materials"
TEX_FOLDER = "/Game/Astrosol/Equipment/Suit/Textures"
# A couple percent more dimming than the last shade opacity of 0.72.
SHADE_OPACITY = 0.74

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


def import_shade():
    if not os.path.isfile(SHADE_SRC):
        log_failure("Shade nudge missing texture", "import_shade_nudge.import_shade", SHADE_SRC)
        return None
    task = unreal.AssetImportTask()
    task.filename = SHADE_SRC.replace("\\", "/")
    task.destination_path = TEX_FOLDER
    task.destination_name = "T_VisorShade_A"
    task.automated = True
    task.save = True
    task.replace_existing = True
    ASSET_TOOLS.import_asset_tasks([task])
    texture = load(TEX_FOLDER + "/T_VisorShade_A.T_VisorShade_A")
    if texture is None:
        log_failure("Shade nudge import produced nothing", "import_shade_nudge.import_shade", SHADE_SRC)
        return None
    texture.set_editor_property("srgb", True)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    EDITOR_ASSET.save_asset(texture.get_path_name())
    add("imported T_VisorShade_A")
    return texture


def set_shade(texture):
    instance = load(MAT_FOLDER + "/MI_VisorShade.MI_VisorShade")
    if instance is None:
        log_failure("Shade nudge instance", "import_shade_nudge.set_shade", "MI_VisorShade is missing")
        return
    if texture is not None:
        MEL.set_material_instance_texture_parameter_value(instance, "BaseColor", texture)
    MEL.set_material_instance_scalar_parameter_value(instance, "Opacity", SHADE_OPACITY)
    EDITOR_ASSET.save_asset(instance.get_path_name())
    add("saved MI_VisorShade opacity {}".format(SHADE_OPACITY))
    add("opacity now {}".format(MEL.get_material_instance_scalar_parameter_value(instance, "Opacity")))


def main():
    texture = import_shade()
    set_shade(texture)
    os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
    with open(RESULT_PATH, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


main()
