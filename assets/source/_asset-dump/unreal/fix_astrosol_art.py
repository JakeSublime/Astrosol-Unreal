"""Fix master material compile errors and flatten Interchange import folders."""
import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "art_fix_result.txt")
EDITOR_ASSET = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary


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


def set_param_texture(material, parameter_name, texture):
    if material is None or texture is None:
        return
    for expr in MEL.get_material_expressions(material):
        try:
            if str(expr.get_editor_property("parameter_name")) == parameter_name:
                expr.set_editor_property("texture", texture)
        except Exception:
            continue


def fix_masters():
    color = load_asset("/Game/Astrosol/Equipment/Suit/Textures/T_suit_shell_A")
    normal = load_asset("/Game/Astrosol/Equipment/Suit/Textures/T_suit_shell_N")
    rough = load_asset("/Game/Astrosol/Equipment/Suit/Textures/T_suit_shell_R")
    sky = load_asset("/Game/Astrosol/Sky/Textures/T_Starfield")
    if not all((color, normal, rough, sky)):
        raise RuntimeError("default textures missing for master fix")
    for path in (
        "/Game/Astrosol/Materials/Masters/M_OpaquePBR",
        "/Game/Astrosol/Materials/Masters/M_Glass",
        "/Game/Astrosol/Materials/Masters/M_MoonTerrain",
    ):
        mat = load_asset(path)
        set_param_texture(mat, "BaseColor", color)
        set_param_texture(mat, "Normal", normal)
        set_param_texture(mat, "Roughness", rough)
        MEL.recompile_material(mat)
        EDITOR_ASSET.save_asset(path)
    sky_mat = load_asset("/Game/Astrosol/Materials/Masters/M_UnlitSky")
    set_param_texture(sky_mat, "SkyTexture", sky)
    MEL.recompile_material(sky_mat)
    EDITOR_ASSET.save_asset("/Game/Astrosol/Materials/Masters/M_UnlitSky")


def rename_asset(src, dest):
    if not EDITOR_ASSET.does_asset_exist(src):
        return False
    if EDITOR_ASSET.does_asset_exist(dest):
        return True
    dest_folder = dest.rsplit("/", 1)[0]
    if not EDITOR_ASSET.does_directory_exist(dest_folder):
        EDITOR_ASSET.make_directory(dest_folder)
    return EDITOR_ASSET.rename_asset(src, dest)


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


def flatten_suit():
    root = "/Game/Astrosol/Equipment/Suit/Meshes/suit_with_helmet_rig"
    moved = []
    for path in list_assets(root, True):
        name = path.rsplit("/", 1)[-1].split(".")[0]
        cls = asset_class_name(path)
        if cls in ("AnimSequence", "AnimSequenceBase"):
            dest = "/Game/Astrosol/Equipment/Suit/Animations/" + name.replace("SK_Suit", "A_Suit_")
        elif cls in ("Skeleton",):
            dest = "/Game/Astrosol/Equipment/Suit/Meshes/SKEL_Suit"
        elif cls in ("PhysicsAsset",):
            dest = "/Game/Astrosol/Equipment/Suit/Meshes/" + name
        elif cls in ("SkeletalMesh",):
            dest = "/Game/Astrosol/Equipment/Suit/Meshes/" + name
        elif cls in ("Texture2D",):
            dest = "/Game/Astrosol/Equipment/Suit/Textures/Imported/" + name
        elif cls in ("Material", "MaterialInstanceConstant"):
            dest = "/Game/Astrosol/Equipment/Suit/Materials/Imported/" + name
        else:
            dest = "/Game/Astrosol/Equipment/Suit/Meshes/" + name
        if rename_asset(path, dest):
            moved.append("{} -> {} ({})".format(path, dest, cls))
    return moved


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
        elif cls == "SkeletalMesh":
            dest = meshes_folder + "/" + name
        elif cls == "Texture2D":
            dest = item_folder + "/Textures/Imported/" + name
        elif cls in ("Material", "MaterialInstanceConstant"):
            dest = item_folder + "/Materials/Imported/" + name
        else:
            dest = meshes_folder + "/" + name
        if rename_asset(path, dest):
            moved.append("{} -> {} ({})".format(path, dest, cls))
    return moved


def flatten_all_meshes():
    notes = []
    notes.extend(flatten_suit())
    notes.extend(flatten_static_root("/Game/Astrosol/Equipment/MatterConverter"))
    for group in ("Supplies", "Rechargers", "Sands", "Ingots"):
        group_folder = "/Game/Astrosol/Items/" + group
        if not EDITOR_ASSET.does_directory_exist(group_folder):
            continue
        for item in EDITOR_ASSET.list_assets(group_folder, False, True):
            # list_assets with folders is unreliable; walk known item folders instead
            pass
    for folder in (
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
    ):
        notes.extend(flatten_static_root(folder))
    return notes


def find_instance_for_slot(item_folder, slot_name):
    candidates = (
        item_folder + "/Materials/MI_" + slot_name,
        item_folder + "/Materials/MI_" + slot_name.replace("Suit", "suit_").lower(),
    )
    slot_map = {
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
    }
    if slot_name in slot_map:
        return load_asset(slot_map[slot_name])
    for path in candidates:
        asset = load_asset(path)
        if asset:
            return asset
    # Fall back to any MI in the folder whose name contains the slot.
    for path in list_assets(item_folder + "/Materials", False):
        name = path.rsplit("/", 1)[-1].split(".")[0]
        if name.startswith("MI_") and slot_name.lower() in name.lower():
            return load_asset(path)
    return None


def assign_folder_meshes(item_folder):
    assigned = 0
    for path in list_assets(item_folder + "/Meshes", True):
        asset = load_asset(path)
        if asset is None:
            continue
        if isinstance(asset, unreal.StaticMesh):
            mats = asset.get_editor_property("static_materials")
            for index, slot in enumerate(mats):
                slot_name = str(slot.get_editor_property("material_slot_name"))
                chosen = find_instance_for_slot(item_folder, slot_name)
                if chosen is None:
                    chosen = find_instance_for_slot(item_folder, asset.get_name().replace("SM_", ""))
                if chosen is not None:
                    asset.set_material(index, chosen)
                    assigned += 1
            EDITOR_ASSET.save_asset(path)
        elif isinstance(asset, unreal.SkeletalMesh):
            mats = asset.get_editor_property("materials")
            changed = False
            for slot in mats:
                slot_name = str(slot.get_editor_property("material_slot_name"))
                chosen = find_instance_for_slot(item_folder, slot_name)
                if chosen is None:
                    chosen = find_instance_for_slot("/Game/Astrosol/Equipment/Suit", slot_name)
                if chosen is not None:
                    slot.set_editor_property("material_interface", chosen)
                    changed = True
                    assigned += 1
            if changed:
                asset.set_editor_property("materials", mats)
                EDITOR_ASSET.save_asset(path)
    return assigned


def assign_all():
    count = 0
    count += assign_folder_meshes("/Game/Astrosol/Equipment/Suit")
    count += assign_folder_meshes("/Game/Astrosol/Equipment/MatterConverter")
    for folder in (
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
    ):
        count += assign_folder_meshes(folder)
    return count


def delete_empty_import_dirs():
    leftovers = []
    for folder in list(EDITOR_ASSET.list_assets("/Game/Astrosol", True, True)):
        pass
    # Delete leftover nested Interchange folders if they are empty of needed assets.
    for folder in (
        "/Game/Astrosol/Equipment/Suit/Meshes/suit_with_helmet_rig",
        "/Game/Astrosol/Equipment/MatterConverter/Meshes/matter_converter",
        "/Game/Astrosol/Items/Supplies/Water/Meshes/water",
        "/Game/Astrosol/Items/Supplies/MedKit/Meshes/med_kit",
        "/Game/Astrosol/Items/Supplies/EmergencyRation/Meshes/emergency_ration",
        "/Game/Astrosol/Items/Supplies/Electrolyte/Meshes/electrolyte",
        "/Game/Astrosol/Items/Rechargers/Oxygen/Meshes/oxygen",
        "/Game/Astrosol/Items/Rechargers/Hydrogen/Meshes/hydrogen",
        "/Game/Astrosol/Items/Rechargers/BasicSuitRecharger/Meshes/basic_suit_recharger",
        "/Game/Astrosol/Items/Rechargers/SuitRepairKit/Meshes/suit_repair_kit",
        "/Game/Astrosol/Items/Sands/RegolithSand/Meshes/regolith_sand",
        "/Game/Astrosol/Items/Sands/BasaltSand/Meshes/basalt_sand",
        "/Game/Astrosol/Items/Ingots/IronIngot/Meshes/iron_ingot",
        "/Game/Astrosol/Items/Ingots/CopperIngot/Meshes/copper_ingot",
        "/Game/Astrosol/Items/Ingots/AluminumIngot/Meshes/aluminum_ingot",
    ):
        remaining = list_assets(folder, True)
        if remaining:
            leftovers.append("{} still has {}".format(folder, len(remaining)))
        elif EDITOR_ASSET.does_directory_exist(folder):
            EDITOR_ASSET.delete_directory(folder)
    return leftovers


def inventory():
    lines = []
    for path in (
        "/Game/Astrosol/Materials/Masters/M_OpaquePBR",
        "/Game/Astrosol/Materials/Masters/M_Glass",
        "/Game/Astrosol/Materials/Masters/M_UnlitSky",
        "/Game/Astrosol/Materials/Masters/M_MoonTerrain",
    ):
        lines.append("master {} exists={}".format(path, EDITOR_ASSET.does_asset_exist(path)))
    suit_meshes = [p for p in list_assets("/Game/Astrosol/Equipment/Suit/Meshes", True) if "SkeletalMesh" in asset_class_name(p) or asset_class_name(p) == "SkeletalMesh"]
    lines.append("suit_skeletal_meshes={}".format(len(suit_meshes)))
    for path in suit_meshes:
        lines.append("  " + path)
    anims = list_assets("/Game/Astrosol/Equipment/Suit/Animations", True)
    lines.append("suit_anims={}".format(len(anims)))
    return lines


def main():
    notes = []
    try:
        fix_masters()
        moved = flatten_all_meshes()
        assigned = assign_all()
        leftovers = delete_empty_import_dirs()
        EDITOR_ASSET.save_directory("/Game/Astrosol")
        notes.append("OK")
        notes.append("moved={}".format(len(moved)))
        notes.append("assigned={}".format(assigned))
        notes.extend(inventory())
        notes.extend(leftovers)
        notes.extend(moved[:80])
    except Exception:
        why = traceback.format_exc()
        log_failure("Art fix exception", "fix_astrosol_art.main", why)
        notes.append("FAIL")
        notes.append(why)
    write_result("\n".join(notes) + "\n")


if __name__ == "__main__":
    main()
