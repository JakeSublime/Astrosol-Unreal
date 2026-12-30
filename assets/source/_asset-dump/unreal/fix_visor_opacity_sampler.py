"""Keep visor opacity maps on a Linear Color sampler so M_VisorGlass compiles."""
import os
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "visor_opacity_sampler_result.txt")
EDITOR_ASSET = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
lines = []

OPACITY = (
    "/Game/Astrosol/Equipment/Suit/Textures/T_VisorGlass_O.T_VisorGlass_O",
    "/Game/Astrosol/Equipment/Suit/Textures/T_CrackLight_O.T_CrackLight_O",
    "/Game/Astrosol/Equipment/Suit/Textures/T_CrackHeavy_O.T_CrackHeavy_O",
)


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


def main():
    for path in OPACITY:
        texture = EDITOR_ASSET.load_asset(path) if EDITOR_ASSET.does_asset_exist(path) else None
        if texture is None:
            log_failure("Visor opacity sampler", "fix_visor_opacity_sampler.main", path + " is missing")
            continue
        texture.set_editor_property("srgb", False)
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
        texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
        EDITOR_ASSET.save_asset(texture.get_path_name())
        add("saved {} linear uncompressed displacement".format(path))

    mat = EDITOR_ASSET.load_asset("/Game/Astrosol/Materials/Masters/M_VisorGlass.M_VisorGlass")
    if mat is None:
        log_failure("Visor opacity sampler", "fix_visor_opacity_sampler.main", "M_VisorGlass is missing")
    else:
        MEL.recompile_material(mat)
        EDITOR_ASSET.save_asset(mat.get_path_name())
        add("recompiled M_VisorGlass")

    os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
    with open(RESULT_PATH, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


main()
