"""Import the 15 percent less yellow sunshade and raise its light cut 15 percent."""
import os
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "shade_15_result.txt")
SHADE_SRC = os.path.join(PROJECT_DIR, "temp", "_asset-dump", "helmet", "raw", "textures", "shade_albedo.png")
TEX_FOLDER = "/Game/Astrosol/Equipment/Suit/Textures"
TEX_PATH = TEX_FOLDER + "/T_VisorShade_A.T_VisorShade_A"
MAT_PATH = "/Game/Astrosol/Equipment/Suit/Materials/MI_VisorShade.MI_VisorShade"
OLD_OPACITY = 0.74
NEW_OPACITY = OLD_OPACITY * 1.15

EDITOR_ASSET = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
lines = []


def log_failure(record_name, where, why):
    line = "{} | {} | where={} | why={}".format(datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), record_name, where, why)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(line + "\n")
    unreal.log_error(line)
    lines.append(line)


def main():
    instance = EDITOR_ASSET.load_asset(MAT_PATH)
    if instance is None:
        raise RuntimeError("MI_VisorShade is missing")
    current = MEL.get_material_instance_scalar_parameter_value(instance, "Opacity")
    lines.append("opacity before {}".format(current))
    lines.append("parent {}".format(instance.get_editor_property("parent").get_path_name()))
    if min(abs(current - OLD_OPACITY), abs(current - NEW_OPACITY)) > 0.001:
        raise RuntimeError("unexpected shade opacity {}".format(current))

    task = unreal.AssetImportTask()
    task.filename = SHADE_SRC.replace("\\", "/")
    task.destination_path = TEX_FOLDER
    task.destination_name = "T_VisorShade_A"
    task.automated = True
    task.save = True
    task.replace_existing = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    if not task.imported_object_paths:
        raise RuntimeError("shade texture import produced nothing")
    texture = EDITOR_ASSET.load_asset(TEX_PATH)
    texture.set_editor_property("srgb", True)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    if not EDITOR_ASSET.save_asset(TEX_PATH, False):
        raise RuntimeError("could not save T_VisorShade_A")

    MEL.set_material_instance_texture_parameter_value(instance, "BaseColor", texture)
    MEL.set_material_instance_scalar_parameter_value(instance, "Opacity", NEW_OPACITY)
    MEL.update_material_instance(instance)
    if not EDITOR_ASSET.save_asset(MAT_PATH, False):
        raise RuntimeError("could not save MI_VisorShade")
    lines.append("opacity after {}".format(MEL.get_material_instance_scalar_parameter_value(instance, "Opacity")))
    lines.append("BaseColor {}".format(MEL.get_material_instance_texture_parameter_value(instance, "BaseColor").get_path_name()))

    export = unreal.AssetExportTask()
    export.object = texture
    export.filename = os.path.join(PROJECT_DIR, "temp", "shade_15_check.png").replace("\\", "/")
    export.automated = True
    export.prompt = False
    export.replace_identical = True
    lines.append("exported check {}".format(unreal.Exporter.run_asset_export_task(export)))


try:
    main()
except Exception as exc:
    log_failure("Shade 15 percent import failed", "import_shade_15.main", str(exc))
    raise
finally:
    with open(RESULT_PATH, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")
