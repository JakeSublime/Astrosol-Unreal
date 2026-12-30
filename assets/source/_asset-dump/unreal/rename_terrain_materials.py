"""Rename Unreal terrain materials to the Mine layers names."""
import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "terrain_rename_result.txt")
EDITOR_ASSET = unreal.EditorAssetLibrary

RENAMES = (
    ("IronOre", "iron_ore", "NativeIron", "native_iron"),
    ("CopperOre", "copper_ore", "NativeCopper", "native_copper"),
    ("GoldOre", "gold_ore", "NativeGold", "native_gold"),
    ("Silica", "silica", "Cristobalite", "cristobalite"),
    ("Bauxite", "bauxite", "Anorthite", "anorthite"),
    ("NickelOre", "nickel_ore", "Taenite", "taenite"),
    ("Uraninite", "uraninite", "Zircon", "zircon"),
    ("Crystal", "crystal", "Diamond", "diamond"),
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


def write_result(text):
    os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
    with open(RESULT_PATH, "w", encoding="utf-8") as handle:
        handle.write(text)


def rename_asset(src, dest):
    if not EDITOR_ASSET.does_asset_exist(src):
        raise RuntimeError("missing asset " + src)
    if EDITOR_ASSET.does_asset_exist(dest):
        raise RuntimeError("destination already exists " + dest)
    dest_folder = dest.rsplit("/", 1)[0]
    if not EDITOR_ASSET.does_directory_exist(dest_folder):
        EDITOR_ASSET.make_directory(dest_folder)
    if not EDITOR_ASSET.rename_asset(src, dest):
        raise RuntimeError("rename failed {} -> {}".format(src, dest))


def main():
    notes = []
    try:
        for old_folder, old_name, new_folder, new_name in RENAMES:
            old_root = "/Game/Astrosol/Terrain/" + old_folder
            new_root = "/Game/Astrosol/Terrain/" + new_folder
            rename_asset(old_root + "/Textures/T_" + old_name + "_A", new_root + "/Textures/T_" + new_name + "_A")
            rename_asset(old_root + "/Textures/T_" + old_name + "_N", new_root + "/Textures/T_" + new_name + "_N")
            rename_asset(old_root + "/Textures/T_" + old_name + "_R", new_root + "/Textures/T_" + new_name + "_R")
            rename_asset(old_root + "/Materials/MI_" + old_name, new_root + "/Materials/MI_" + new_name)
            if EDITOR_ASSET.does_directory_exist(old_root):
                leftover = list(EDITOR_ASSET.list_assets(old_root, True, False))
                if leftover:
                    raise RuntimeError("{} still has {}".format(old_root, leftover))
                EDITOR_ASSET.delete_directory(old_root)
            notes.append("{} -> {}".format(old_name, new_name))
        EDITOR_ASSET.save_directory("/Game/Astrosol/Terrain")
        notes.insert(0, "OK")
        for folder, name in (
            ("Regolith", "regolith"),
            ("Basalt", "basalt"),
            ("Gabbro", "gabbro"),
            ("Peridotite", "peridotite"),
            ("Bedrock", "bedrock"),
            ("Ice", "ice"),
            ("Ilmenite", "ilmenite"),
            ("NativeIron", "native_iron"),
            ("NativeCopper", "native_copper"),
            ("NativeGold", "native_gold"),
            ("Cristobalite", "cristobalite"),
            ("Anorthite", "anorthite"),
            ("Taenite", "taenite"),
            ("Zircon", "zircon"),
            ("Diamond", "diamond"),
        ):
            path = "/Game/Astrosol/Terrain/{}/Materials/MI_{}".format(folder, name)
            notes.append("{} exists={}".format(path, EDITOR_ASSET.does_asset_exist(path)))
        for old_folder, old_name, _, _ in RENAMES:
            notes.append(
                "old /Game/Astrosol/Terrain/{}/Materials/MI_{} exists={}".format(
                    old_folder,
                    old_name,
                    EDITOR_ASSET.does_asset_exist(
                        "/Game/Astrosol/Terrain/{}/Materials/MI_{}".format(old_folder, old_name)
                    ),
                )
            )
    except Exception:
        why = traceback.format_exc()
        log_failure("Terrain rename exception", "rename_terrain_materials.main", why)
        notes.append("FAIL")
        notes.append(why)
    write_result("\n".join(notes) + "\n")


if __name__ == "__main__":
    main()
