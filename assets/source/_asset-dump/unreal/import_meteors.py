"""Import whole meteor meshes, drop meshes, textures, and M_MoonRock instances."""
import json
import os
import traceback
from datetime import datetime

import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
ART = os.path.join(PROJECT, "assets", "art", "terrain", "meteors")
MANIFEST = os.path.join(ART, "manifest.json")
RESULT = os.path.join(PROJECT, "temp", "_asset-dump", "meteors", "import_result.txt")
LOG_PATH = os.path.join(PROJECT, "temp", "game.log")
DEST = "/Game/Astrosol/Terrain/Meteors"
EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
MEL = unreal.MaterialEditingLibrary
LINES = []


def add(msg):
    LINES.append(str(msg))


def fail(why):
    line = "{} | meteor import | where=import_meteors | why={}".format(
        datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), why)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(line + "\n")
    add(line)


def import_file(src, dest_path, dest_name):
    dest = dest_path + "/" + dest_name
    if EAL.does_directory_exist(dest) and not EAL.does_asset_exist(dest):
        EAL.delete_directory(dest)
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
    if not isinstance(asset, (unreal.StaticMesh, unreal.Texture2D)):
        asset = None
        for path in list(task.imported_object_paths):
            loaded = EAL.load_asset(path)
            if isinstance(loaded, (unreal.StaticMesh, unreal.Texture2D)):
                pkg = loaded.get_path_name().split(".")[0]
                if pkg != dest and not EAL.rename_asset(pkg, dest):
                    raise RuntimeError("could not move " + pkg + " to " + dest)
                asset = EAL.load_asset(dest)
                break
    if asset is None:
        raise RuntimeError("import failed " + dest_name)
    leftover = dest_path + "/" + dest_name
    if EAL.does_directory_exist(leftover):
        EAL.delete_directory(leftover)
    return asset


def make_mi(name, stem):
    path = DEST + "/Materials/" + name
    master = EAL.load_asset("/Game/Astrosol/Materials/Masters/M_MoonRock")
    albedo = import_file(os.path.join(ART, "textures", stem + "_A.png"), DEST + "/Textures", stem + "_A")
    normal = import_file(os.path.join(ART, "textures", stem + "_N.png"), DEST + "/Textures", stem + "_N")
    rough = import_file(os.path.join(ART, "textures", stem + "_R.png"), DEST + "/Textures", stem + "_R")
    if EAL.does_asset_exist(path):
        mi = EAL.load_asset(path)
    else:
        mi = TOOLS.create_asset(name, DEST + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, master)
    MEL.set_material_instance_texture_parameter_value(mi, "BaseColor", albedo)
    MEL.set_material_instance_texture_parameter_value(mi, "Normal", normal)
    MEL.set_material_instance_texture_parameter_value(mi, "Roughness", rough)
    MEL.set_material_instance_scalar_parameter_value(mi, "TileSize", 500.0)
    MEL.set_material_instance_scalar_parameter_value(mi, "BlendPower", 6.0)
    MEL.set_material_instance_scalar_parameter_value(mi, "NormalStrength", 1.0)
    MEL.update_material_instance(mi)
    EAL.save_asset(path, False)
    return mi


def main():
    manifest = json.load(open(MANIFEST, encoding="utf-8"))
    mats = {}
    for kind in ("basalt", "breccia", "graphite"):
        for variant in ("A", "B"):
            key = kind + variant
            mats[key] = make_mi("MI_Meteor{}{}".format(kind.title(), variant), "T_Meteor_{}{}".format(kind.title(), variant))
    drops = {}
    for kind in ("basalt", "breccia", "graphite", "gold", "diamond", "iron", "copper", "sphalerite"):
        drops[kind] = make_mi("MI_Drop" + kind.title(), "T_Drop_" + kind.title())
        icon_src = os.path.join(ART, "icons", "T_Icon_{}.png".format(kind.title()))
        folder = "/Game/Astrosol/Items/Drops/" + kind.title() + "/Icons"
        import_file(icon_src, folder, "T_Icon_" + kind.title())

    for meteor in manifest["meteors"]:
        folder = DEST + "/" + meteor["material"].title() + "/Meshes"
        mesh = import_file(os.path.join(PROJECT, meteor["file"]), folder, meteor["name"])
        mesh.set_material(0, mats[meteor["material"] + meteor["variant"]])
        if SMS.get_convex_collision_count(mesh) == 0:
            SMS.set_convex_decomposition_collisions(mesh, 1, 32, 100000)
        EAL.save_asset(mesh.get_path_name().split(".")[0], False)
    for pickup in manifest["pickups"]:
        folder = "/Game/Astrosol/Items/Drops/" + pickup["material"].title() + "/Meshes"
        mesh = import_file(os.path.join(PROJECT, pickup["file"]), folder, pickup["name"])
        mesh.set_material(0, drops[pickup["material"]])
        EAL.save_asset(mesh.get_path_name().split(".")[0], False)
    add("imported meteors {} drops {}".format(len(manifest["meteors"]), len(manifest["pickups"])))
    add("done")


try:
    main()
except Exception:
    fail(traceback.format_exc())
    add("failed")
os.makedirs(os.path.dirname(RESULT), exist_ok=True)
open(RESULT, "w", encoding="utf-8").write("\n".join(LINES) + "\n")
