"""Import gas tank, gas lines, oxygenator, door, thermal, storage, and ladder art."""
import os
import traceback
from datetime import datetime

import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
ART = os.path.join(PROJECT, "assets", "art", "items", "gas")
RESULT = os.path.join(PROJECT, "temp", "gas_art_import.txt")
LOG_PATH = os.path.join(PROJECT, "temp", "game.log")
EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
LINES = []

DEST = {
    "GasTank": "/Game/Astrosol/Items/Machines/GasTank",
    "Oxygenator": "/Game/Astrosol/Items/Machines/Oxygenator",
    "ThermalControlUnit": "/Game/Astrosol/Items/Machines/ThermalControlUnit",
    "Door": "/Game/Astrosol/Items/Building/Door",
    "GasLine": "/Game/Astrosol/Items/Building/GasLine",
    "Storage": "/Game/Astrosol/Items/Storage/Storage",
    "Ladder": "/Game/Astrosol/Items/Building/Ladder",
}


def add(msg):
    LINES.append(str(msg))


def fail(why):
    line = "{} | gas art | where=import_gas_art | why={}".format(
        datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), why)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(line + "\n")
    add(line)


def wanted_type(src):
    return unreal.Texture2D if src.lower().endswith(".png") else unreal.StaticMesh


def find_typed(folder, dest_name, kind):
    if not EAL.does_directory_exist(folder):
        return None
    for path in EAL.list_assets(folder, True, False):
        loaded = EAL.load_asset(str(path).split(".")[0])
        if isinstance(loaded, kind) and loaded.get_name() == dest_name:
            return loaded.get_path_name().split(".")[0]
    return None


def import_file(src, dest_path, dest_name):
    dest = dest_path + "/" + dest_name
    kind = wanted_type(src)
    if kind is unreal.StaticMesh:
        current = EAL.load_asset(dest)
        if current is not None and not isinstance(current, unreal.StaticMesh):
            EAL.delete_asset(dest)
        nested_src = dest_path + "/" + os.path.splitext(os.path.basename(src))[0]
        if EAL.does_directory_exist(nested_src):
            EAL.delete_directory(nested_src)
    task = unreal.AssetImportTask()
    task.filename = src.replace("\\", "/")
    task.destination_path = dest_path
    if kind is unreal.Texture2D:
        task.destination_name = dest_name
    task.automated = True
    task.save = True
    task.replace_existing = True
    TOOLS.import_asset_tasks([task])
    found = dest if isinstance(EAL.load_asset(dest), kind) else None
    if found is None:
        stem = os.path.splitext(os.path.basename(src))[0]
        found = find_typed(dest_path, dest_name, kind) or find_typed(dest_path, stem, kind)
        if found is None:
            for path in task.imported_object_paths:
                loaded = EAL.load_asset(str(path).split(".")[0])
                if isinstance(loaded, kind):
                    found = loaded.get_path_name().split(".")[0]
                    break
    if found is None:
        raise RuntimeError("import failed " + dest_name + " paths=" + ",".join(task.imported_object_paths))
    if found != dest:
        if EAL.does_asset_exist(dest):
            EAL.delete_asset(dest)
        if not EAL.rename_asset(found, dest):
            raise RuntimeError("could not move " + found + " to " + dest)
    asset = EAL.load_asset(dest)
    if not isinstance(asset, kind):
        raise RuntimeError("import failed " + dest_name)
    nested_src = dest_path + "/" + os.path.splitext(os.path.basename(src))[0]
    if EAL.does_directory_exist(nested_src):
        EAL.delete_directory(nested_src)
    if EAL.does_directory_exist(dest):
        EAL.delete_directory(dest)
    return asset


def import_mesh(src_name, folder, dest_name):
    src = os.path.join(ART, "meshes", src_name + ".glb")
    if not os.path.isfile(src):
        raise RuntimeError("missing " + src)
    import_file(src, folder + "/Meshes", dest_name)


def import_icon(src_name, folder, dest_name):
    src = os.path.join(ART, "icons", src_name + ".png")
    if not os.path.isfile(src):
        raise RuntimeError("missing " + src)
    import_file(src, folder + "/Icons", dest_name)


def main():
    tank = DEST["GasTank"]
    import_icon("SM_GasTank", tank, "T_Icon_GasTank")
    for name in ("SM_GasTank", "SM_GasTankFill", "SM_GasTankLabelBlank",
                 "SM_GasTankLabelO2", "SM_GasTankLabelH2", "SM_GasTankLabelN2"):
        import_mesh(name, tank, name)

    oxy = DEST["Oxygenator"]
    import_icon("SM_Oxygenator", oxy, "T_Icon_Oxygenator")
    import_mesh("SM_Oxygenator", oxy, "SM_Oxygenator")

    thermal = DEST["ThermalControlUnit"]
    import_icon("SM_ThermalControlUnit", thermal, "T_Icon_ThermalControlUnit")
    import_mesh("SM_ThermalControlUnit", thermal, "SM_ThermalControlUnit")

    door = DEST["Door"]
    import_icon("SM_Door", door, "T_Icon_Door")
    for name in ("SM_Door", "SM_DoorFrame", "SM_DoorLeaf"):
        import_mesh(name, door, name)

    line = DEST["GasLine"]
    import_icon("SM_GasLine", line, "T_Icon_GasLine")
    for mask in range(64):
        name = "SM_GasLine_{:02d}".format(mask)
        import_mesh(name, line, name)

    storage = DEST["Storage"]
    import_icon("SM_Storage", storage, "T_Icon_Storage")
    import_mesh("SM_Storage", storage, "SM_Storage")

    ladder = DEST["Ladder"]
    import_icon("SM_Ladder", ladder, "T_Icon_Ladder")
    import_mesh("SM_Ladder", ladder, "SM_Ladder")
    add("done")


try:
    main()
except Exception:
    fail(traceback.format_exc())
    add("failed")
open(RESULT, "w", encoding="utf-8").write("\n".join(LINES) + "\n")
