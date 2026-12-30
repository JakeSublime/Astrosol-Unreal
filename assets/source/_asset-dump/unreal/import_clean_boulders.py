"""Reimport the cleaned boulder meshes in place and assign the seamless rock materials."""
import json, os, traceback
from datetime import datetime
import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
ROOT = os.path.join(PROJECT, "assets", "art", "terrain", "surface_rocks")
OUT = os.path.join(PROJECT, "temp", "rock_clean_result.txt")
MAP = os.path.join(PROJECT, "temp", "_asset-dump", "rocks", "clean", "material_map.json")
DEST = "/Game/Astrosol/Terrain/SurfaceRocks"
EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
L = []


def add(*a):
    L.append(" ".join(str(x) for x in a))


def fail(what, why):
    line = "{} | {} | where=import_clean_boulders | why={}".format(datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), what, why)
    with open(os.path.join(PROJECT, "temp", "game.log"), "a", encoding="utf-8") as f:
        f.write(line + "\n")
    L.append(line)


def state(mesh):
    b = mesh.get_bounds()
    return "origin=({:.1f},{:.1f},{:.1f}) ext=({:.1f},{:.1f},{:.1f}) convex={} nanite={} tris={} mat={}".format(
        b.origin.x, b.origin.y, b.origin.z, b.box_extent.x, b.box_extent.y, b.box_extent.z,
        SMS.get_convex_collision_count(mesh), mesh.get_editor_property("nanite_settings").enabled,
        mesh.get_num_triangles(0), mesh.get_material(0).get_name() if mesh.get_material(0) else None)


try:
    mapping = json.load(open(MAP))
    for size in ("medium", "large"):
        for k in "abcd":
            stem = "moon_rock_{}_boulder_{}".format(size, k)
            name = "SM_MoonRock{}Boulder{}".format(size.title(), k.upper())
            dest = DEST + "/Meshes/" + name
            old = EAL.load_asset(dest)
            add(name, "before", state(old))
            t = unreal.AssetImportTask()
            t.filename = os.path.join(ROOT, "meshes", stem + ".glb").replace("\\", "/")
            t.destination_path = DEST + "/Meshes"
            t.destination_name = name
            t.automated = True
            t.save = True
            t.replace_existing = True
            TOOLS.import_asset_tasks([t])
            paths = list(t.imported_object_paths)
            if not paths:
                raise RuntimeError("import produced nothing for " + stem)
            mesh = EAL.load_asset(paths[0])
            if not isinstance(mesh, unreal.StaticMesh):
                raise RuntimeError("imported asset is not a static mesh: " + paths[0])
            pkg = mesh.get_path_name().split(".")[0]
            if pkg != dest:
                del old
                if not EAL.delete_asset(dest) or not EAL.rename_asset(pkg, dest):
                    raise RuntimeError("could not replace " + dest)
                folder = DEST + "/Meshes/" + stem
                if EAL.does_directory_exist(folder):
                    EAL.delete_directory(folder)
            mesh = EAL.load_asset(dest)
            mat = EAL.load_asset(mapping[name])
            if mat is None:
                raise RuntimeError("missing material " + mapping[name])
            mesh.set_material(0, mat)
            if SMS.get_convex_collision_count(mesh) == 0:
                fail("Boulder lost collision on reimport", name + " gets new convex collision")
                SMS.set_convex_decomposition_collisions(mesh, 1, 32, 100000)
            if not EAL.save_asset(dest, False):
                raise RuntimeError("could not save " + dest)
            add(name, "after ", state(mesh))
    add("assets", len(EAL.list_assets(DEST + "/Meshes", True, False)))
    add("done")
except Exception:
    fail("Boulder cleanup import failed", traceback.format_exc())
open(OUT, "w").write("\n".join(L))
