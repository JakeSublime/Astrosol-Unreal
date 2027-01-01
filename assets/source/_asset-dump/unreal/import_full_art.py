"""Import full roadmap meshes, icons, brick maps, and ore terrain materials."""
import os
import traceback
from datetime import datetime

import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
ART = os.path.join(PROJECT, "assets", "art", "items", "roadmap")
TEX = os.path.join(ART, "textures")
RESULT = os.path.join(PROJECT, "temp", "full_art_import.txt")
LOG_PATH = os.path.join(PROJECT, "temp", "game.log")
EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
LINES = []

DEST = {
    "pale_ration": "/Game/Astrosol/Items/Supplies/PaleRation",
    "basalt_brick": "/Game/Astrosol/Items/Bricks/BasaltBrick",
    "breccia_brick": "/Game/Astrosol/Items/Bricks/BrecciaBrick",
    "regolith_brick": "/Game/Astrosol/Items/Bricks/RegolithBrick",
    "carbon": "/Game/Astrosol/Items/Powders/Carbon",
    "lead_ingot": "/Game/Astrosol/Items/Ingots/LeadIngot",
    "zinc_ingot": "/Game/Astrosol/Items/Ingots/ZincIngot",
    "cobalt_ingot": "/Game/Astrosol/Items/Ingots/CobaltIngot",
    "nitrogen": "/Game/Astrosol/Items/Supplies/Nitrogen",
    "silicone": "/Game/Astrosol/Items/Supplies/Silicone",
    "glass": "/Game/Astrosol/Items/Supplies/Glass",
    "silicon_wafer": "/Game/Astrosol/Items/Supplies/SiliconWafer",
    "plastic": "/Game/Astrosol/Items/Supplies/Plastic",
    "sulfuric_acid": "/Game/Astrosol/Items/Supplies/SulfuricAcid",
    "electrolytic_battery": "/Game/Astrosol/Items/Power/ElectrolyticBattery",
    "sulfur_battery": "/Game/Astrosol/Items/Power/SulfurBattery",
    "light": "/Game/Astrosol/Items/Power/Light",
    "solar_panel": "/Game/Astrosol/Items/Power/SolarPanel",
    "thermal_generator": "/Game/Astrosol/Items/Power/ThermalGenerator",
    "basic_crafter": "/Game/Astrosol/Items/Machines/BasicCrafter",
    "basic_furnace": "/Game/Astrosol/Items/Machines/BasicFurnace",
    "cable": "/Game/Astrosol/Items/Power/Cable",
    "storage": "/Game/Astrosol/Items/Storage/Storage",
    "ladder": "/Game/Astrosol/Items/Building/Ladder",
}


def add(msg):
    LINES.append(str(msg))


def fail(why):
    line = "{} | full art | where=import_full_art | why={}".format(
        datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), why)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(line + "\n")
    add(line)


def pascal(item_id):
    return "".join(part.title() for part in item_id.split("_"))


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


def make_mi(path, parent, maps):
    folder, name = path.rsplit("/", 1)
    if EAL.does_asset_exist(path):
        mi = EAL.load_asset(path)
    else:
        mi = TOOLS.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    for param, tex in maps.items():
        MEL.set_material_instance_texture_parameter_value(mi, param, tex)
    MEL.update_material_instance(mi)
    EAL.save_asset(path, False)
    return mi


def ore_material(name, folder):
    parent = EAL.load_asset("/Game/Astrosol/Materials/Masters/M_MoonTerrain")
    if parent is None:
        raise RuntimeError("M_MoonTerrain missing")
    maps = {}
    for suffix in ("A", "N", "R"):
        maps[suffix] = import_file(
            os.path.join(TEX, "T_{}_{}.png".format(name, suffix)),
            folder + "/Textures",
            "T_{}_{}".format(name, suffix))
    make_mi(folder + "/Materials/MI_" + name, parent, {
        "BaseColor": maps["A"],
        "Normal": maps["N"],
        "Roughness": maps["R"],
    })


def brick_material(item_id, folder):
    parent = EAL.load_asset("/Game/Astrosol/Materials/Masters/M_OpaquePBR")
    if parent is None:
        raise RuntimeError("M_OpaquePBR missing")
    maps = {}
    for suffix in ("A", "N", "R"):
        maps[suffix] = import_file(
            os.path.join(TEX, item_id, suffix + ".png"),
            folder + "/Textures",
            "T_{}_{}".format(pascal(item_id), suffix))
    mi = make_mi(folder + "/Materials/MI_" + pascal(item_id), parent, {
        "BaseColor": maps["A"],
        "Normal": maps["N"],
        "Roughness": maps["R"],
    })
    mesh = EAL.load_asset(folder + "/Meshes/SM_" + pascal(item_id))
    if isinstance(mesh, unreal.StaticMesh):
        mesh.set_material(0, mi)
        EAL.save_asset(mesh.get_path_name().split(".")[0], False)


def main():
    for item_id, folder in DEST.items():
        import_file(os.path.join(ART, "icons", item_id + ".png"), folder + "/Icons", "T_Icon_" + pascal(item_id))
        mesh = os.path.join(ART, "meshes", "SM_" + item_id + ".glb")
        if os.path.isfile(mesh):
            import_file(mesh, folder + "/Meshes", "SM_" + pascal(item_id))
    cable = DEST["cable"]
    import_file(os.path.join(ART, "meshes", "SM_CableSpan.glb"), cable + "/Meshes", "SM_CableSpan")
    import_file(os.path.join(ART, "meshes", "SM_CableTack.glb"), cable + "/Meshes", "SM_CableTack")
    for item_id in ("basalt_brick", "breccia_brick", "regolith_brick"):
        brick_material(item_id, DEST[item_id])
    ore_material("galena", "/Game/Astrosol/Terrain/Galena")
    ore_material("cobaltite", "/Game/Astrosol/Terrain/Cobaltite")
    ore_material("sphalerite", "/Game/Astrosol/Terrain/Sphalerite")
    add("done")


try:
    main()
except Exception:
    fail(traceback.format_exc())
    add("failed")
open(RESULT, "w", encoding="utf-8").write("\n".join(LINES) + "\n")
