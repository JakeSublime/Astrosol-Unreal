"""Import roadmap icons, meshes, and galena/cobaltite terrain maps."""
import os
import traceback
from datetime import datetime

import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
ART = os.path.join(PROJECT, "assets", "art", "items", "roadmap")
TEX = os.path.join(ART, "textures")
RESULT = os.path.join(PROJECT, "temp", "roadmap_art_import.txt")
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
}


def add(msg):
    LINES.append(str(msg))


def fail(why):
    line = "{} | roadmap art | where=import_roadmap_art | why={}".format(
        datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), why)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(line + "\n")
    add(line)


def import_file(src, dest_path, dest_name):
    if EAL.does_directory_exist(dest_path + "/" + dest_name) and not EAL.does_asset_exist(dest_path + "/" + dest_name):
        EAL.delete_directory(dest_path + "/" + dest_name)
    task = unreal.AssetImportTask()
    task.filename = src.replace("\\", "/")
    task.destination_path = dest_path
    task.destination_name = dest_name
    task.automated = True
    task.save = True
    task.replace_existing = True
    TOOLS.import_asset_tasks([task])
    dest = dest_path + "/" + dest_name
    asset = EAL.load_asset(dest)
    if asset is None:
        for path in list(task.imported_object_paths):
            loaded = EAL.load_asset(path)
            if loaded is None:
                continue
            pkg = loaded.get_path_name().split(".")[0]
            if pkg != dest and not EAL.rename_asset(pkg, dest):
                raise RuntimeError("could not move " + pkg)
            asset = EAL.load_asset(dest)
            break
    if asset is None:
        raise RuntimeError("import failed " + dest_name)
    if EAL.does_directory_exist(dest):
        EAL.delete_directory(dest)
    return asset


def ore_material(name, folder):
    parent = EAL.load_asset("/Game/Astrosol/Terrain/Troilite/Materials/MI_troilite")
    if parent is None:
        raise RuntimeError("MI_troilite missing")
    base = parent.get_editor_property("parent")
    maps = {}
    for suffix in ("A", "N", "R"):
        maps[suffix] = import_file(os.path.join(TEX, "T_{}_{}.png".format(name, suffix)), folder + "/Textures", "T_{}_{}".format(name, suffix))
    path = folder + "/Materials/MI_" + name
    if EAL.does_asset_exist(path):
        mi = EAL.load_asset(path)
    else:
        mi = TOOLS.create_asset("MI_" + name, folder + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, base)
    for param, suffix in (("BaseColor", "A"), ("Normal", "N"), ("Roughness", "R")):
        try:
            MEL.set_material_instance_texture_parameter_value(mi, param, maps[suffix])
        except Exception:
            pass
    MEL.update_material_instance(mi)
    EAL.save_asset(path, False)


def main():
    for item_id, folder in DEST.items():
        icon = "T_Icon_" + "".join(part.title() for part in item_id.split("_"))
        import_file(os.path.join(ART, "icons", item_id + ".png"), folder + "/Icons", icon)
        mesh = os.path.join(ART, "meshes", "SM_" + item_id + ".glb")
        if os.path.isfile(mesh):
            import_file(mesh, folder + "/Meshes", "SM_" + "".join(part.title() for part in item_id.split("_")))
    cable = DEST["cable"]
    import_file(os.path.join(ART, "meshes", "SM_CableSpan.glb"), cable + "/Meshes", "SM_CableSpan")
    import_file(os.path.join(ART, "meshes", "SM_CableTack.glb"), cable + "/Meshes", "SM_CableTack")
    ore_material("galena", "/Game/Astrosol/Terrain/Galena")
    ore_material("cobaltite", "/Game/Astrosol/Terrain/Cobaltite")
    add("done")


try:
    main()
except Exception:
    fail(traceback.format_exc())
    add("failed")
open(RESULT, "w", encoding="utf-8").write("\n".join(LINES) + "\n")
