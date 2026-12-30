"""Verify master compile, finish material instances, and tidy leftover folders."""
import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "art_polish_result.txt")
EDITOR_ASSET = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()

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

GLASS_HINTS = ("glass", "liquid", "visor", "shade", "window")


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


def expr_texture(material, parameter_name):
    for expr in MEL.get_material_expressions(material):
        try:
            if str(expr.get_editor_property("parameter_name")) == parameter_name:
                tex = expr.get_editor_property("texture")
                return tex.get_path_name() if tex else "None"
        except Exception:
            continue
    return "missing"


def verify_masters():
    lines = []
    for path in (
        "/Game/Astrosol/Materials/Masters/M_OpaquePBR",
        "/Game/Astrosol/Materials/Masters/M_Glass",
        "/Game/Astrosol/Materials/Masters/M_UnlitSky",
        "/Game/Astrosol/Materials/Masters/M_MoonTerrain",
    ):
        mat = load_asset(path)
        if mat is None:
            lines.append(path + " MISSING")
            continue
        MEL.recompile_material(mat)
        lines.append(
            "{} BaseColor={} Normal={} Roughness={} Sky={}".format(
                path,
                expr_texture(mat, "BaseColor"),
                expr_texture(mat, "Normal"),
                expr_texture(mat, "Roughness"),
                expr_texture(mat, "SkyTexture"),
            )
        )
    return lines


def create_instance(folder, name, parent):
    if not EDITOR_ASSET.does_directory_exist(folder):
        EDITOR_ASSET.make_directory(folder)
    path = folder + "/" + name
    existing = load_asset(path)
    if existing:
        MEL.set_material_instance_parent(existing, parent)
        return existing
    factory = unreal.MaterialInstanceConstantFactoryNew()
    instance = ASSET_TOOLS.create_asset(name, folder, unreal.MaterialInstanceConstant, factory)
    if instance:
        MEL.set_material_instance_parent(instance, parent)
    return instance


def find_imported_texture(folder, stem, kind):
    imported = folder + "/Textures/Imported"
    names = []
    if kind == "albedo":
        names = (stem + "_albedo", stem + "_A", stem)
    elif kind == "normal":
        names = (stem + "_normal", stem + "_N")
    else:
        names = (stem + "_rough", stem + "_roughness", stem + "_R")
    for path in list_assets(imported, False):
        name = path.rsplit("/", 1)[-1].split(".")[0].lower()
        for candidate in names:
            if name == candidate.lower():
                return load_asset(path)
    return None


def ensure_missing_instances():
    opaque = load_asset("/Game/Astrosol/Materials/Masters/M_OpaquePBR")
    glass = load_asset("/Game/Astrosol/Materials/Masters/M_Glass")
    created = []
    for folder in ITEM_FOLDERS:
        imported_folder = folder + "/Materials/Imported"
        for path in list_assets(imported_folder, False):
            slot = path.rsplit("/", 1)[-1].split(".")[0]
            dest_name = "MI_" + slot
            dest = folder + "/Materials/" + dest_name
            if EDITOR_ASSET.does_asset_exist(dest):
                continue
            # Suit already has renamed MIs for the main body slots.
            aliases = {
                "SuitHard": folder + "/Materials/MI_suit_shell",
                "SuitSoft": folder + "/Materials/MI_suit_fabric",
                "SuitMetal": folder + "/Materials/MI_suit_metal",
                "SuitRubber": folder + "/Materials/MI_suit_rubber",
                "VisorGlass": folder + "/Materials/MI_VisorGlass",
                "VisorShade": folder + "/Materials/MI_VisorShade",
                "HelmetRing": folder + "/Materials/MI_HelmetRing",
                "Housing": folder + "/Materials/MI_housing",
                "BodyMetal": folder + "/Materials/MI_body_metal",
                "DarkMetal": folder + "/Materials/MI_dark_metal",
                "Grip": folder + "/Materials/MI_grip",
                "WaterShell": folder + "/Materials/MI_WaterShell",
            }
            if slot in aliases and EDITOR_ASSET.does_asset_exist(aliases[slot]):
                continue
            use_glass = any(hint in slot.lower() for hint in GLASS_HINTS)
            parent = glass if use_glass else opaque
            instance = create_instance(folder + "/Materials", dest_name, parent)
            stem = slot
            albedo = find_imported_texture(folder, stem, "albedo")
            normal = find_imported_texture(folder, stem, "normal")
            rough = find_imported_texture(folder, stem, "rough")
            if albedo:
                MEL.set_material_instance_texture_parameter_value(instance, "BaseColor", albedo)
            if normal:
                MEL.set_material_instance_texture_parameter_value(instance, "Normal", normal)
            if rough:
                MEL.set_material_instance_texture_parameter_value(instance, "Roughness", rough)
            if use_glass:
                MEL.set_material_instance_scalar_parameter_value(instance, "Opacity", 0.22)
            EDITOR_ASSET.save_asset(instance.get_path_name())
            created.append(dest)
    return created


def find_mi(folder, slot_name):
    aliases = {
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
    if slot_name in aliases:
        asset = load_asset(aliases[slot_name])
        if asset:
            return asset
    direct = load_asset(folder + "/Materials/MI_" + slot_name)
    if direct:
        return direct
    for path in list_assets(folder + "/Materials", False):
        name = path.rsplit("/", 1)[-1].split(".")[0]
        if name == "MI_" + slot_name or name.lower() == ("mi_" + slot_name).lower():
            return load_asset(path)
    return None


def assign_all():
    assigned = 0
    missing = []
    for folder in ITEM_FOLDERS:
        for path in list_assets(folder + "/Meshes", True):
            asset = load_asset(path)
            if isinstance(asset, unreal.StaticMesh):
                mats = asset.get_editor_property("static_materials")
                for index, slot in enumerate(mats):
                    slot_name = str(slot.get_editor_property("material_slot_name"))
                    chosen = find_mi(folder, slot_name)
                    if chosen is None:
                        missing.append(path + " slot=" + slot_name)
                        continue
                    asset.set_material(index, chosen)
                    assigned += 1
                EDITOR_ASSET.save_asset(path)
            elif isinstance(asset, unreal.SkeletalMesh):
                mats = asset.get_editor_property("materials")
                changed = False
                for slot in mats:
                    slot_name = str(slot.get_editor_property("material_slot_name"))
                    chosen = find_mi(folder, slot_name)
                    if chosen is None:
                        missing.append(path + " slot=" + slot_name)
                        continue
                    slot.set_editor_property("material_interface", chosen)
                    changed = True
                    assigned += 1
                if changed:
                    asset.set_editor_property("materials", mats)
                    EDITOR_ASSET.save_asset(path)
    return assigned, missing


def move_physics():
    moved = 0
    dest_folder = "/Game/Astrosol/Equipment/Suit/Physics"
    if not EDITOR_ASSET.does_directory_exist(dest_folder):
        EDITOR_ASSET.make_directory(dest_folder)
    for path in list_assets("/Game/Astrosol/Equipment/Suit/Meshes", False):
        name = path.rsplit("/", 1)[-1].split(".")[0]
        if name.endswith("_PhysicsAsset"):
            dest = dest_folder + "/" + name
            if EDITOR_ASSET.rename_asset(path, dest):
                moved += 1
    return moved


def delete_imported():
    deleted = []
    kept = []
    for folder in ITEM_FOLDERS:
        for sub in ("/Materials/Imported", "/Textures/Imported"):
            path = folder + sub
            if not EDITOR_ASSET.does_directory_exist(path):
                continue
            assets = list_assets(path, True)
            blocked = False
            for asset_path in assets:
                referencers = EDITOR_ASSET.find_package_referencers_for_asset(asset_path, False)
                live = [ref for ref in referencers if "/Imported/" not in ref]
                if live:
                    blocked = True
                    kept.append("{} refs={}".format(asset_path, ",".join(live[:4])))
            if not blocked:
                if EDITOR_ASSET.delete_directory(path):
                    deleted.append(path)
            else:
                kept.append(path + " kept")
    return deleted, kept


def main():
    notes = []
    try:
        notes.append("VERIFY")
        notes.extend(verify_masters())
        created = ensure_missing_instances()
        assigned, missing = assign_all()
        moved = move_physics()
        deleted, kept = delete_imported()
        EDITOR_ASSET.save_directory("/Game/Astrosol")
        notes.append("OK")
        notes.append("created={}".format(len(created)))
        notes.extend(created)
        notes.append("assigned={}".format(assigned))
        notes.append("missing={}".format(len(missing)))
        notes.extend(missing[:40])
        notes.append("physics_moved={}".format(moved))
        notes.append("deleted_imported={}".format(len(deleted)))
        notes.extend(deleted)
        notes.append("kept_imported={}".format(len(kept)))
        notes.extend(kept[:40])
    except Exception:
        why = traceback.format_exc()
        log_failure("Art polish exception", "polish_astrosol_art.main", why)
        notes.append("FAIL")
        notes.append(why)
    write_result("\n".join(notes) + "\n")


if __name__ == "__main__":
    main()
