"""Reimport the outward-facing rock meshes and the lifted rock albedo."""
import os, traceback
from datetime import datetime
import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
ROOT = os.path.join(PROJECT, "assets", "art", "terrain", "surface_rocks")
OUT = os.path.join(PROJECT, "temp", "rock_fix_result.txt")
DEST = "/Game/Astrosol/Terrain/SurfaceRocks"
EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
L = []
MESHES = (
    ("moon_rock_basalt_block", "SM_MoonRockBasaltBlock"),
    ("moon_rock_large_boulder_b", "SM_MoonRockLargeBoulderB"),
    ("moon_rock_large_boulder_d", "SM_MoonRockLargeBoulderD"),
)


def add(*a):
    L.append(" ".join(str(x) for x in a))


def fail(what, why):
    line = "{} | {} | where=fix_rocks_import | why={}".format(datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), what, why)
    with open(os.path.join(PROJECT, "temp", "game.log"), "a", encoding="utf-8") as f:
        f.write(line + "\n")
    L.append(line)


def import_file(src, folder, name):
    t = unreal.AssetImportTask()
    t.filename = src.replace("\\", "/")
    t.destination_path = folder
    t.destination_name = name
    t.automated = True
    t.save = True
    t.replace_existing = True
    TOOLS.import_asset_tasks([t])
    paths = list(t.imported_object_paths)
    if not paths:
        raise RuntimeError("import produced nothing for " + src)
    return paths[0]


def state(mesh):
    b = mesh.get_bounds()
    return "origin=({:.1f},{:.1f},{:.1f}) ext=({:.1f},{:.1f},{:.1f}) convex={} nanite={} mat={}".format(
        b.origin.x, b.origin.y, b.origin.z, b.box_extent.x, b.box_extent.y, b.box_extent.z,
        SMS.get_convex_collision_count(mesh), mesh.get_editor_property("nanite_settings").enabled,
        mesh.get_material(0).get_name() if mesh.get_material(0) else None)


try:
    for kind in ("basalt", "breccia"):
        name = "T_MoonRock_{}_A".format(kind)
        import_file(os.path.join(ROOT, "textures", name + ".png"), DEST + "/Textures", name)
        tex = EAL.load_asset(DEST + "/Textures/" + name)
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        if not EAL.save_asset(DEST + "/Textures/" + name, False):
            raise RuntimeError("could not save " + name)
        add("texture", name)

    if os.environ.get("ROCK_FIX_TEX_ONLY") != "1":
        for stem, name in MESHES:
            dest = DEST + "/Meshes/" + name
            old = EAL.load_asset(dest)
            mat = old.get_material(0)
            before = state(old)
            add(name, "before", before)
            path = import_file(os.path.join(ROOT, "meshes", stem + ".glb"), DEST + "/Meshes", name)
            add("  imported", path)
            mesh = EAL.load_asset(path)
            if not isinstance(mesh, unreal.StaticMesh):
                raise RuntimeError("imported asset is not a static mesh: " + path)
            pkg = mesh.get_path_name().split(".")[0]
            if pkg != dest:
                del old
                if not EAL.delete_asset(dest):
                    raise RuntimeError("could not replace " + dest)
                if not EAL.rename_asset(pkg, dest):
                    raise RuntimeError("could not move " + pkg)
                folder = DEST + "/Meshes/" + stem
                if EAL.does_directory_exist(folder):
                    EAL.delete_directory(folder)
            mesh = EAL.load_asset(dest)
            mesh.set_material(0, mat)
            if not EAL.save_asset(dest, False):
                raise RuntimeError("could not save " + dest)
            after = state(mesh)
            add(name, "after ", after)
            if after != before:
                fail("Moon rock reimport changed mesh setup", name + " " + before + " -> " + after)
    add("done")
except Exception:
    fail("Moon rock fix import failed", traceback.format_exc())
open(OUT, "w").write("\n".join(L))
