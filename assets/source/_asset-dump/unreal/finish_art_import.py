"""Flatten Interchange item folders, assign Astrosol materials, and verify the import."""
import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "art_finish_result.txt")
EDITOR_ASSET = unreal.EditorAssetLibrary

CONVERTER_ALIASES = {
    "Housing": "/Game/Astrosol/Equipment/MatterConverter/Materials/MI_housing",
    "BodyMetal": "/Game/Astrosol/Equipment/MatterConverter/Materials/MI_body_metal",
    "DarkMetal": "/Game/Astrosol/Equipment/MatterConverter/Materials/MI_dark_metal",
    "Grip": "/Game/Astrosol/Equipment/MatterConverter/Materials/MI_grip",
    "Plasma": "/Game/Astrosol/Equipment/MatterConverter/Materials/MI_Plasma",
}

TERRAIN = (
    "regolith", "basalt", "gabbro", "peridotite", "bedrock", "ice",
    "breccia", "dark_basalt", "norite", "pyroxenite", "hot_peridotite",
    "native_iron", "native_copper", "native_gold", "taenite", "cristobalite",
    "anorthite", "ilmenite", "zircon", "diamond", "troilite", "chromite",
    "thorite", "merrillite", "olivine", "wolframite", "graphite",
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


def load_asset(path):
    if EDITOR_ASSET.does_asset_exist(path):
        return EDITOR_ASSET.load_asset(path)
    return None


def list_assets(folder, recursive=True):
    if not EDITOR_ASSET.does_directory_exist(folder):
        return []
    return list(EDITOR_ASSET.list_assets(folder, recursive, False))


def asset_class_name(path):
    data = EDITOR_ASSET.find_asset_data(path)
    if data is None:
        return ""
    try:
        return str(data.asset_class_path.asset_name)
    except Exception:
        try:
            return str(data.asset_class)
        except Exception:
            return ""


def rename_replace(src, dest):
    if not EDITOR_ASSET.does_asset_exist(src):
        return False
    dest_folder = dest.rsplit("/", 1)[0]
    if not EDITOR_ASSET.does_directory_exist(dest_folder):
        EDITOR_ASSET.make_directory(dest_folder)
    if EDITOR_ASSET.does_asset_exist(dest) and src != dest:
        if not EDITOR_ASSET.delete_asset(dest):
            log_failure("Art finish could not replace asset", dest, src)
            return False
    return EDITOR_ASSET.rename_asset(src, dest)


def item_folders():
    folders = []
    root = os.path.join(PROJECT_DIR, "Content", "Astrosol", "Items")
    if not os.path.isdir(root):
        log_failure("Art finish missing item content", root, "Content/Astrosol/Items is missing")
        return folders
    for group in sorted(os.listdir(root)):
        group_dir = os.path.join(root, group)
        if not os.path.isdir(group_dir):
            continue
        for item in sorted(os.listdir(group_dir)):
            item_dir = os.path.join(group_dir, item)
            if os.path.isdir(item_dir):
                folders.append("/Game/Astrosol/Items/{}/{}".format(group, item))
    return folders


def flatten_static_root(item_folder):
    meshes_folder = item_folder + "/Meshes"
    moved = []
    for path in list_assets(meshes_folder, True):
        name = path.rsplit("/", 1)[-1].split(".")[0]
        cls = asset_class_name(path)
        parent = path.rsplit("/", 1)[0]
        if parent == meshes_folder:
            continue
        if cls == "StaticMesh":
            dest = meshes_folder + "/SM_" + name
        elif cls == "Texture2D":
            dest = item_folder + "/Textures/Imported/" + name
        elif cls in ("Material", "MaterialInstanceConstant"):
            dest = item_folder + "/Materials/Imported/" + name
        else:
            dest = meshes_folder + "/" + name
        if rename_replace(path, dest):
            moved.append("{} -> {}".format(path, dest))
        else:
            log_failure("Art finish flatten failed", path, dest)
    return moved


def find_mi(folder, slot_name):
    if folder.endswith("MatterConverter") and slot_name in CONVERTER_ALIASES:
        asset = load_asset(CONVERTER_ALIASES[slot_name])
        if asset:
            return asset
    direct = load_asset(folder + "/Materials/MI_" + slot_name)
    if direct:
        return direct
    slot_l = slot_name.lower()
    for path in list_assets(folder + "/Materials", False):
        name = path.rsplit("/", 1)[-1].split(".")[0]
        if name.lower() == ("mi_" + slot_name).lower():
            return load_asset(path)
        if name.startswith("MI_") and name[3:].lower() == slot_l:
            return load_asset(path)
    return None


def assign_folder_meshes(folder):
    assigned = 0
    missing = []
    for path in list_assets(folder + "/Meshes", True):
        asset = load_asset(path)
        if not isinstance(asset, unreal.StaticMesh):
            continue
        mats = asset.get_editor_property("static_materials")
        for index, slot in enumerate(mats):
            slot_name = str(slot.get_editor_property("material_slot_name"))
            chosen = find_mi(folder, slot_name)
            if chosen is None:
                missing.append("{} slot={}".format(path, slot_name))
                continue
            asset.set_material(index, chosen)
            assigned += 1
        EDITOR_ASSET.save_asset(path)
    return assigned, missing


def delete_imported(folder):
    deleted = []
    kept = []
    for sub in ("/Materials/Imported", "/Textures/Imported"):
        path = folder + sub
        if not EDITOR_ASSET.does_directory_exist(path):
            continue
        blocked = False
        for asset_path in list_assets(path, True):
            refs = EDITOR_ASSET.find_package_referencers_for_asset(asset_path, False)
            live = [ref for ref in refs if "/Imported/" not in ref]
            if live:
                blocked = True
                kept.append("{} refs={}".format(asset_path, ",".join(live[:3])))
        if not blocked:
            if EDITOR_ASSET.delete_directory(path):
                deleted.append(path)
        else:
            kept.append(path + " kept")
    return deleted, kept


def leftover_slots(folder):
    leftover = []
    for path in list_assets(folder + "/Meshes", True):
        asset = load_asset(path)
        if not isinstance(asset, unreal.StaticMesh):
            continue
        parent = path.rsplit("/", 1)[0]
        if parent != folder + "/Meshes":
            leftover.append(path + " still nested")
        for slot in asset.get_editor_property("static_materials"):
            mat = slot.get_editor_property("material_interface")
            name = mat.get_path_name() if mat else "None"
            if "/Imported/" in name or name == "None" or "/Materials/MI_" not in name:
                leftover.append("{} {}".format(path, name))
    return leftover


def verify_terrain():
    missing = []
    for name in TERRAIN:
        folder = "/Game/Astrosol/Terrain/" + "".join(part.capitalize() for part in name.split("_"))
        for asset in (
            folder + "/Textures/T_" + name + "_A",
            folder + "/Textures/T_" + name + "_N",
            folder + "/Textures/T_" + name + "_R",
            folder + "/Materials/MI_" + name,
        ):
            if not EDITOR_ASSET.does_asset_exist(asset):
                missing.append(asset)
        instance = load_asset(folder + "/Materials/MI_" + name)
        if instance is None:
            continue
        try:
            tile = unreal.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(instance, "TileSize")
            if abs(float(tile) - 400.0) > 0.01:
                missing.append("{} TileSize={}".format(name, tile))
        except Exception as exc:
            missing.append("{} TileSize read failed {}".format(name, exc))
    return missing


def main():
    notes = []
    try:
        folders = item_folders()
        notes.append("items={}".format(len(folders)))
        moved = 0
        assigned = 0
        missing = []
        leftover = []
        for folder in folders + ["/Game/Astrosol/Equipment/MatterConverter"]:
            moved += len(flatten_static_root(folder))
            count, miss = assign_folder_meshes(folder)
            assigned += count
            missing.extend(miss)
            delete_imported(folder)
            leftover.extend(leftover_slots(folder))
        terrain_missing = verify_terrain()
        notes.append("moved={}".format(moved))
        notes.append("assigned={}".format(assigned))
        notes.append("missing_slots={}".format(len(missing)))
        notes.extend(missing[:40])
        notes.append("leftover={}".format(len(leftover)))
        notes.extend(leftover[:40])
        notes.append("terrain_missing={}".format(len(terrain_missing)))
        notes.extend(terrain_missing)
        if missing or leftover or terrain_missing:
            notes.insert(0, "FAIL")
            log_failure(
                "Art finish incomplete",
                "finish_art_import.main",
                "missing={} leftover={} terrain={}".format(len(missing), len(leftover), len(terrain_missing)),
            )
        else:
            notes.insert(0, "OK")
        EDITOR_ASSET.save_directory("/Game/Astrosol")
    except Exception:
        why = traceback.format_exc()
        log_failure("Art finish exception", "finish_art_import.main", why)
        notes = ["FAIL", why]
    write_result("\n".join(notes) + "\n")


if __name__ == "__main__":
    main()
