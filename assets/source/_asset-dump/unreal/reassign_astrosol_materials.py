"""Force mesh slots onto Astrosol material instances and drop unused Imported leftovers."""
import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "art_reassign_result.txt")
EDITOR_ASSET = unreal.EditorAssetLibrary

ITEM_FOLDERS = (
    "/Game/Astrosol/Equipment/Suit",
    "/Game/Astrosol/Equipment/MatterConverter",
    "/Game/Astrosol/Items/Supplies/Water",
    "/Game/Astrosol/Items/Supplies/MedKit",
    "/Game/Astrosol/Items/Supplies/EmergencyRation",
    "/Game/Astrosol/Items/Supplies/Electrolyte",
    "/Game/Astrosol/Items/Rechargers/Oxygen",
    "/Game/Astrosol/Items/Rechargers/Hydrogen",
    "/Game/Astrosol/Items/Rechargers/BasicSuitRecharger",
    "/Game/Astrosol/Items/Rechargers/SuitRepairKit",
    "/Game/Astrosol/Items/Sands/RegolithSand",
    "/Game/Astrosol/Items/Sands/BasaltSand",
    "/Game/Astrosol/Items/Ingots/IronIngot",
    "/Game/Astrosol/Items/Ingots/CopperIngot",
    "/Game/Astrosol/Items/Ingots/AluminumIngot",
)

ALIASES = {
    "SuitHard": "/Game/Astrosol/Equipment/Suit/Materials/MI_suit_shell",
    "SuitSoft": "/Game/Astrosol/Equipment/Suit/Materials/MI_suit_fabric",
    "SuitMetal": "/Game/Astrosol/Equipment/Suit/Materials/MI_suit_metal",
    "SuitRubber": "/Game/Astrosol/Equipment/Suit/Materials/MI_suit_rubber",
    "VisorGlass": "/Game/Astrosol/Equipment/Suit/Materials/MI_VisorGlass",
    "VisorShade": "/Game/Astrosol/Equipment/Suit/Materials/MI_VisorShade",
    "HelmetRing": "/Game/Astrosol/Equipment/Suit/Materials/MI_HelmetRing",
    "Housing": "/Game/Astrosol/Equipment/MatterConverter/Materials/MI_housing",
    "BodyMetal": "/Game/Astrosol/Equipment/MatterConverter/Materials/MI_body_metal",
    "DarkMetal": "/Game/Astrosol/Equipment/MatterConverter/Materials/MI_dark_metal",
    "Grip": "/Game/Astrosol/Equipment/MatterConverter/Materials/MI_grip",
    "Plasma": "/Game/Astrosol/Equipment/MatterConverter/Materials/MI_Plasma",
}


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


def write_progress(text):
    path = os.path.join(PROJECT_DIR, "temp", "art_reassign_progress.txt")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "a", encoding="utf-8") as handle:
        handle.write(text + "\n")


def load_asset(path):
    if EDITOR_ASSET.does_asset_exist(path):
        return EDITOR_ASSET.load_asset(path)
    return None


def list_assets(folder, recursive=True):
    if not EDITOR_ASSET.does_directory_exist(folder):
        return []
    return list(EDITOR_ASSET.list_assets(folder, recursive, False))


def find_mi(folder, slot_name, mesh_name):
    if slot_name in ALIASES:
        asset = load_asset(ALIASES[slot_name])
        if asset:
            return asset
    for candidate in (
        folder + "/Materials/MI_" + slot_name,
        folder + "/Materials/MI_" + mesh_name.replace("SM_", ""),
    ):
        asset = load_asset(candidate)
        if asset:
            return asset
    slot_l = slot_name.lower()
    mesh_l = mesh_name.replace("SM_", "").lower()
    for path in list_assets(folder + "/Materials", False):
        name = path.rsplit("/", 1)[-1].split(".")[0]
        if not name.startswith("MI_"):
            continue
        key = name[3:].lower()
        if key == slot_l or key == mesh_l or slot_l in key or key in slot_l:
            return load_asset(path)
    return None


def current_mat_name(mat):
    if mat is None:
        return "None"
    return mat.get_path_name()


def reassign():
    notes = []
    assigned = 0
    failed = []
    for folder in ITEM_FOLDERS:
        for path in list_assets(folder + "/Meshes", True):
            asset = load_asset(path)
            mesh_name = path.rsplit("/", 1)[-1].split(".")[0]
            if isinstance(asset, unreal.StaticMesh):
                mats = list(asset.get_editor_property("static_materials"))
                for index, slot in enumerate(mats):
                    slot_name = str(slot.get_editor_property("material_slot_name"))
                    before = current_mat_name(slot.get_editor_property("material_interface"))
                    chosen = find_mi(folder, slot_name, mesh_name)
                    if chosen is None:
                        failed.append("{} slot={} before={}".format(path, slot_name, before))
                        continue
                    asset.set_material(index, chosen)
                    assigned += 1
                    notes.append("{} [{}] {} -> {}".format(mesh_name, slot_name, before, chosen.get_path_name()))
                EDITOR_ASSET.save_asset(path, False)
                write_progress("saved " + path)
            elif isinstance(asset, unreal.SkeletalMesh):
                mats = list(asset.get_editor_property("materials"))
                new_mats = []
                for slot in mats:
                    slot_name = str(slot.get_editor_property("material_slot_name"))
                    before = current_mat_name(slot.get_editor_property("material_interface"))
                    chosen = find_mi(folder, slot_name, mesh_name)
                    if chosen is None:
                        chosen = find_mi(folder, mesh_name, mesh_name)
                    if chosen is None:
                        failed.append("{} slot={} before={}".format(path, slot_name, before))
                        new_mats.append(slot)
                        continue
                    slot.set_editor_property("material_interface", chosen)
                    new_mats.append(slot)
                    assigned += 1
                    notes.append("{} [{}] {} -> {}".format(mesh_name, slot_name, before, chosen.get_path_name()))
                asset.set_editor_property("materials", new_mats)
                EDITOR_ASSET.save_asset(path, False)
                write_progress("saved " + path)
    return assigned, failed, notes


def verify_slots():
    leftover = []
    for folder in ITEM_FOLDERS:
        for path in list_assets(folder + "/Meshes", True):
            asset = load_asset(path)
            if isinstance(asset, unreal.StaticMesh):
                for slot in asset.get_editor_property("static_materials"):
                    mat = slot.get_editor_property("material_interface")
                    name = current_mat_name(mat)
                    if "/Imported/" in name or name == "None":
                        leftover.append("{} {}".format(path, name))
            elif isinstance(asset, unreal.SkeletalMesh):
                for slot in asset.get_editor_property("materials"):
                    mat = slot.get_editor_property("material_interface")
                    name = current_mat_name(mat)
                    if "/Imported/" in name or name == "None":
                        leftover.append("{} {}".format(path, name))
    return leftover


def delete_imported():
    deleted = []
    kept = []
    for folder in ITEM_FOLDERS:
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


def main():
    notes = []
    try:
        write_progress("start")
        assigned, failed, changes = reassign()
        write_progress("reassign done")
        leftover = verify_slots()
        deleted, kept = ([], [])
        if not leftover:
            deleted, kept = delete_imported()
        EDITOR_ASSET.save_directory("/Game/Astrosol")
        notes.append("OK")
        notes.append("assigned={}".format(assigned))
        notes.append("failed={}".format(len(failed)))
        notes.extend(failed[:30])
        notes.append("leftover={}".format(len(leftover)))
        notes.extend(leftover[:40])
        notes.append("deleted={}".format(len(deleted)))
        notes.extend(deleted)
        notes.append("kept={}".format(len(kept)))
        notes.extend(kept[:30])
        notes.extend(changes[:20])
    except Exception:
        why = traceback.format_exc()
        log_failure("Art reassign exception", "reassign_astrosol_materials.main", why)
        notes.append("FAIL")
        notes.append(why)
    write_result("\n".join(notes) + "\n")


if __name__ == "__main__":
    main()
