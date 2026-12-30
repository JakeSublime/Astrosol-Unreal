"""Clean reimport of the split first-person suit onto one shared skeleton."""
import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "suit_game_import_result.txt")
GLB = os.path.join(PROJECT_DIR, "assets", "art", "equipment", "suit", "suit_with_helmet_rig.glb")

ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDITOR_ASSET = unreal.EditorAssetLibrary

ROOT = "/Game/Astrosol/Equipment/Suit"
MESH_FOLDER = ROOT + "/Meshes"
ANIM_FOLDER = ROOT + "/Animations"
PHYS_FOLDER = ROOT + "/Physics"
MAT_FOLDER = ROOT + "/Materials"
IMPORT_ROOT = MESH_FOLDER + "/suit_with_helmet_rig"

ALIASES = {
    "SuitHard": MAT_FOLDER + "/MI_suit_shell",
    "SuitSoft": MAT_FOLDER + "/MI_suit_fabric",
    "SuitMetal": MAT_FOLDER + "/MI_suit_metal",
    "SuitRubber": MAT_FOLDER + "/MI_suit_rubber",
    "VisorGlass": MAT_FOLDER + "/MI_VisorGlass",
    "VisorShade": MAT_FOLDER + "/MI_VisorShade",
    "HelmetRing": MAT_FOLDER + "/MI_HelmetRing",
    "HelmetFloor": MAT_FOLDER + "/MI_HelmetFloor",
    "CrackLight": MAT_FOLDER + "/MI_CrackLight",
    "CrackHeavy": MAT_FOLDER + "/MI_CrackHeavy",
    "LeakCore": MAT_FOLDER + "/MI_LeakCore",
    "LeakFace": MAT_FOLDER + "/MI_LeakFace",
    "LeakJet": MAT_FOLDER + "/MI_LeakJet",
    "LeakMist": MAT_FOLDER + "/MI_LeakMist",
    "LeakPulse": MAT_FOLDER + "/MI_LeakPulse",
    "LeakWisp": MAT_FOLDER + "/MI_LeakWisp",
}

KEEP_MESHES = (
    "SuitBody",
    "SuitArmL",
    "SuitArmR",
    "SuitLegL",
    "SuitLegR",
    "HelmetRing",
    "HelmetFloor",
    "VisorGlass",
    "VisorShade",
    "CrackLight",
    "CrackHeavy",
    "LeakCore",
    "LeakFace0",
    "LeakFace1",
    "LeakFace2",
    "LeakFace3",
    "LeakJet",
    "LeakMist",
    "LeakPulse0",
    "LeakPulse1",
    "LeakPulse2",
    "LeakPulse3",
    "LeakPulse4",
    "LeakWisp0",
    "LeakWisp1",
    "LeakWisp2",
)
KEEP_ANIMS = (
    "fall_damage",
    "float",
    "hold_item",
    "hold_tool",
    "jog_back",
    "jog_forward",
    "jump",
    "land",
    "visor_up",
    "visor_down",
    "oxygen_leak",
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


def ensure_dir(path):
    if not EDITOR_ASSET.does_directory_exist(path):
        EDITOR_ASSET.make_directory(path)


def wipe_folder(path):
    if EDITOR_ASSET.does_directory_exist(path):
        EDITOR_ASSET.delete_directory(path)
    ensure_dir(path)


def rename_asset(src, dest):
    if not EDITOR_ASSET.does_asset_exist(src):
        raise RuntimeError("missing rename source " + src)
    dest_folder = dest.rsplit("/", 1)[0]
    ensure_dir(dest_folder)
    if EDITOR_ASSET.does_asset_exist(dest):
        raise RuntimeError("rename dest already exists " + dest)
    if not EDITOR_ASSET.rename_asset(src, dest):
        raise RuntimeError("rename failed {} -> {}".format(src, dest))
    return dest


def import_glb():
    if not os.path.isfile(GLB):
        raise RuntimeError("missing suit glb " + GLB)
    task = unreal.AssetImportTask()
    task.filename = GLB
    task.destination_path = MESH_FOLDER
    task.destination_name = "SK_Suit"
    task.automated = True
    task.save = True
    task.replace_existing = True
    ASSET_TOOLS.import_asset_tasks([task])
    imported = list(task.imported_object_paths)
    if not imported:
        raise RuntimeError("suit import produced nothing")
    return imported


def flatten_import():
    moved = []
    skeleton_src = None
    for path in list_assets(IMPORT_ROOT, True):
        if asset_class_name(path) == "Skeleton":
            skeleton_src = path
            break
    if skeleton_src is None:
        raise RuntimeError("imported suit skeleton missing")
    moved.append(rename_asset(skeleton_src, MESH_FOLDER + "/SKEL_Suit"))

    for path in list_assets(IMPORT_ROOT, True):
        name = path.rsplit("/", 1)[-1].split(".")[0]
        cls = asset_class_name(path)
        if cls in ("AnimSequence", "AnimSequenceBase"):
            clean = name.replace("SK_Suit", "").strip("_")
            dest = ANIM_FOLDER + "/A_Suit_" + clean
        elif cls == "PhysicsAsset":
            dest = PHYS_FOLDER + "/" + name
        elif cls == "SkeletalMesh":
            dest = MESH_FOLDER + "/" + name
        elif cls in ("Material", "MaterialInstanceConstant"):
            dest = MAT_FOLDER + "/Imported/" + name
        elif cls == "Texture2D":
            dest = ROOT + "/Textures/Imported/" + name
        else:
            continue
        moved.append("{} -> {}".format(path, rename_asset(path, dest)))
    if EDITOR_ASSET.does_directory_exist(IMPORT_ROOT):
        EDITOR_ASSET.delete_directory(IMPORT_ROOT)
    return moved


def assign_materials():
    notes = []
    for name in KEEP_MESHES:
        path = MESH_FOLDER + "/" + name
        mesh = EDITOR_ASSET.load_asset(path)
        if not isinstance(mesh, unreal.SkeletalMesh):
            raise RuntimeError("missing mesh " + name)
        mats = list(mesh.get_editor_property("materials"))
        new_mats = []
        for slot in mats:
            slot_name = str(slot.get_editor_property("material_slot_name"))
            chosen_path = ALIASES.get(slot_name) or ALIASES.get(name)
            chosen = EDITOR_ASSET.load_asset(chosen_path) if chosen_path else None
            if chosen is None:
                raise RuntimeError("no material {} {}".format(name, slot_name))
            slot.set_editor_property("material_interface", chosen)
            new_mats.append(slot)
            notes.append("{} [{}] -> {}".format(name, slot_name, chosen.get_name()))
        mesh.set_editor_property("materials", new_mats)
        EDITOR_ASSET.save_asset(path, False)
    return notes


def verify():
    lines = []
    missing = []
    skel = EDITOR_ASSET.load_asset(MESH_FOLDER + "/SKEL_Suit")
    if skel is None:
        missing.append("SKEL_Suit")
    for name in KEEP_MESHES:
        path = MESH_FOLDER + "/" + name
        mesh = EDITOR_ASSET.load_asset(path) if EDITOR_ASSET.does_asset_exist(path) else None
        if not isinstance(mesh, unreal.SkeletalMesh):
            missing.append(name)
            continue
        skeleton = mesh.get_editor_property("skeleton")
        bounds = mesh.get_bounds()
        skel_name = skeleton.get_name() if skeleton else "None"
        if skel_name != "SKEL_Suit":
            missing.append(name + " skeleton " + skel_name)
        slots = []
        for slot in mesh.get_editor_property("materials"):
            mat = slot.get_editor_property("material_interface")
            slots.append(
                "{}={}".format(
                    slot.get_editor_property("material_slot_name"),
                    mat.get_name() if mat else "None",
                )
            )
        lines.append(
            "MESH {} skeleton={} origin=({:.2f},{:.2f},{:.2f}) extent=({:.2f},{:.2f},{:.2f}) {}".format(
                name,
                skel_name,
                bounds.origin.x,
                bounds.origin.y,
                bounds.origin.z,
                bounds.box_extent.x,
                bounds.box_extent.y,
                bounds.box_extent.z,
                ",".join(slots),
            )
        )
    for clip in KEEP_ANIMS:
        path = ANIM_FOLDER + "/A_Suit_" + clip
        anim = EDITOR_ASSET.load_asset(path) if EDITOR_ASSET.does_asset_exist(path) else None
        if anim is None:
            missing.append("anim " + clip)
            continue
        skeleton = anim.get_editor_property("skeleton")
        skel_name = skeleton.get_name() if skeleton else "None"
        if skel_name != "SKEL_Suit":
            missing.append("anim {} skeleton {}".format(clip, skel_name))
        lines.append("ANIM {} skeleton={}".format(clip, skel_name))
    return lines, missing


def main():
    notes = []
    try:
        ensure_dir(MESH_FOLDER)
        ensure_dir(ANIM_FOLDER)
        ensure_dir(PHYS_FOLDER)
        imported = import_glb()
        notes.append("imported {}".format(len(imported)))
        notes.extend(flatten_import())
        notes.extend(assign_materials())
        lines, missing = verify()
        notes.extend(lines)
        if missing:
            log_failure("Suit game import incomplete", "import_suit_game", ",".join(missing))
            notes.append("MISSING " + ",".join(missing))
            write_result("FAIL\n" + "\n".join(notes) + "\n")
            raise RuntimeError("suit game import missing " + ",".join(missing))
        write_result("OK\n" + "\n".join(notes) + "\n")
    except Exception as exc:
        log_failure("Suit game import failed", "import_suit_game", str(exc))
        write_result("FAIL\n{}\n{}\n{}".format(exc, traceback.format_exc(), "\n".join(notes)))
        raise


main()
