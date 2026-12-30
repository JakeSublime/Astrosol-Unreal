"""Import scatter-ready dark volcanic surface rocks into Unreal."""
import os
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "moon_rock_import_result.txt")
ROCK_ROOT = os.path.join(PROJECT_DIR, "assets", "art", "terrain", "surface_rocks")
MESH_DIR = os.path.join(ROCK_ROOT, "meshes")
TEX_DIR = os.path.join(ROCK_ROOT, "textures")
DEST = "/Game/Astrosol/Terrain/SurfaceRocks"
MASTER = "/Game/Astrosol/Materials/Masters/M_OpaquePBR"

ROCKS = (
    ("moon_rock_basalt_block", "SM_MoonRockBasaltBlock", "basalt"),
    ("moon_rock_basalt_lump", "SM_MoonRockBasaltLump", "basalt"),
    ("moon_rock_basalt_slab", "SM_MoonRockBasaltSlab", "basalt"),
    ("moon_rock_basalt_cobble", "SM_MoonRockBasaltCobble", "basalt"),
    ("moon_rock_breccia_wedge", "SM_MoonRockBrecciaWedge", "breccia"),
    ("moon_rock_breccia_lump", "SM_MoonRockBrecciaLump", "breccia"),
    ("moon_rock_basalt_fracture", "SM_MoonRockBasaltFracture", "basalt"),
    ("moon_rock_volcanic_boulder", "SM_MoonRockVolcanicBoulder", "basalt"),
    ("moon_rock_breccia_cobble", "SM_MoonRockBrecciaCobble", "breccia"),
    ("moon_rock_basalt_chip", "SM_MoonRockBasaltChip", "basalt"),
    ("moon_rock_medium_boulder_a", "SM_MoonRockMediumBoulderA", "basalt"),
    ("moon_rock_medium_boulder_b", "SM_MoonRockMediumBoulderB", "basalt"),
    ("moon_rock_medium_boulder_c", "SM_MoonRockMediumBoulderC", "breccia"),
    ("moon_rock_medium_boulder_d", "SM_MoonRockMediumBoulderD", "basalt"),
    ("moon_rock_large_boulder_a", "SM_MoonRockLargeBoulderA", "basalt"),
    ("moon_rock_large_boulder_b", "SM_MoonRockLargeBoulderB", "basalt"),
    ("moon_rock_large_boulder_c", "SM_MoonRockLargeBoulderC", "breccia"),
    ("moon_rock_large_boulder_d", "SM_MoonRockLargeBoulderD", "basalt"),
)

ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDITOR_ASSET = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
lines = []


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
    lines.append(line.strip())


def add(text):
    lines.append(text)
    unreal.log(text)


def ensure_dir(path):
    if not EDITOR_ASSET.does_directory_exist(path):
        EDITOR_ASSET.make_directory(path)


def load_asset(path):
    if EDITOR_ASSET.does_asset_exist(path):
        return EDITOR_ASSET.load_asset(path)
    return None


def import_file(src, dest_folder, dest_name):
    if not os.path.isfile(src):
        log_failure("Moon rock import missing file", dest_name, src)
        return None
    ensure_dir(dest_folder)
    task = unreal.AssetImportTask()
    task.filename = src
    task.destination_path = dest_folder
    task.destination_name = dest_name
    task.automated = True
    task.save = True
    task.replace_existing = True
    ASSET_TOOLS.import_asset_tasks([task])
    imported = list(task.imported_object_paths)
    if not imported:
        log_failure("Moon rock import produced nothing", dest_name, src)
        return None
    return imported[0]


def configure_texture(asset, kind):
    if asset is None:
        return
    if kind == "normal":
        asset.set_editor_property("srgb", False)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    elif kind == "linear":
        asset.set_editor_property("srgb", False)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    else:
        asset.set_editor_property("srgb", True)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    EDITOR_ASSET.save_asset(asset.get_path_name())


def import_texture(src, dest_folder, dest_name, kind):
    path = import_file(src, dest_folder, dest_name)
    asset = load_asset(path) if path else None
    if asset is None:
        asset = load_asset("{}/{}".format(dest_folder, dest_name))
    configure_texture(asset, kind)
    return asset


def create_instance(folder, name, parent):
    ensure_dir(folder)
    path = "{}/{}".format(folder, name)
    existing = load_asset(path)
    if existing:
        instance = existing
    else:
        factory = unreal.MaterialInstanceConstantFactoryNew()
        instance = ASSET_TOOLS.create_asset(name, folder, unreal.MaterialInstanceConstant, factory)
    if instance is None:
        log_failure("Moon rock material instance create failed", name, folder)
        return None
    MEL.set_material_instance_parent(instance, parent)
    return instance


def save_instance(instance):
    if instance is None:
        return
    MEL.update_material_instance(instance)
    EDITOR_ASSET.save_asset(instance.get_path_name())


def make_rock_material(name, albedo, normal, rough, master):
    instance = create_instance(DEST + "/Materials", name, master)
    if instance is None:
        return None
    if albedo:
        MEL.set_material_instance_texture_parameter_value(instance, "BaseColor", albedo)
    if normal:
        MEL.set_material_instance_texture_parameter_value(instance, "Normal", normal)
    if rough:
        MEL.set_material_instance_texture_parameter_value(instance, "Roughness", rough)
    MEL.set_material_instance_scalar_parameter_value(instance, "Metallic", 0.0)
    save_instance(instance)
    return instance


def assign_mesh_material(mesh, material):
    if mesh is None or material is None:
        return
    try:
        static_mats = mesh.get_editor_property("static_materials")
        for index, _slot in enumerate(static_mats):
            mesh.set_material(index, material)
        EDITOR_ASSET.save_asset(mesh.get_path_name())
    except Exception as exc:
        log_failure("Moon rock material assign failed", mesh.get_name(), str(exc))


def main():
    ensure_dir(DEST)
    ensure_dir(DEST + "/Meshes")
    ensure_dir(DEST + "/Textures")
    ensure_dir(DEST + "/Materials")
    master = load_asset(MASTER)
    if master is None:
        log_failure("Moon rock import missing master", MASTER, "M_OpaquePBR")
        raise RuntimeError("M_OpaquePBR missing")

    textures = {}
    for kind_name, suffix, tex_kind in (
        ("basalt", "A", "color"),
        ("basalt", "N", "normal"),
        ("basalt", "R", "linear"),
        ("breccia", "A", "color"),
        ("breccia", "N", "normal"),
        ("breccia", "R", "linear"),
    ):
        dest_name = "T_MoonRock_{}_{}".format(kind_name, suffix)
        src = os.path.join(TEX_DIR, dest_name + ".png")
        textures[dest_name] = import_texture(src, DEST + "/Textures", dest_name, tex_kind)
        add("texture {} {}".format(dest_name, textures[dest_name] is not None))

    materials = {
        "basalt": make_rock_material(
            "MI_MoonRockBasalt",
            textures["T_MoonRock_basalt_A"],
            textures["T_MoonRock_basalt_N"],
            textures["T_MoonRock_basalt_R"],
            master,
        ),
        "breccia": make_rock_material(
            "MI_MoonRockBreccia",
            textures["T_MoonRock_breccia_A"],
            textures["T_MoonRock_breccia_N"],
            textures["T_MoonRock_breccia_R"],
            master,
        ),
    }
    add("materials basalt={} breccia={}".format(materials["basalt"] is not None, materials["breccia"] is not None))

    for stem, dest_name, mat_key in ROCKS:
        src = os.path.join(MESH_DIR, stem + ".glb")
        path = import_file(src, DEST + "/Meshes", dest_name)
        mesh = load_asset(path) if path else None
        if mesh is None:
            mesh = load_asset("{}/Meshes/{}".format(DEST, dest_name))
        if mesh is None:
            log_failure("Moon rock mesh missing after import", dest_name, src)
            add("mesh {} missing".format(dest_name))
            continue
        assign_mesh_material(mesh, materials[mat_key])
        add("mesh {} ok".format(dest_name))

    os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
    with open(RESULT_PATH, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")
    add("moon rock import done")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        log_failure("Moon rock import failed", "import_moon_rocks.main", str(exc))
        os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
        with open(RESULT_PATH, "w", encoding="utf-8") as handle:
            handle.write("\n".join(lines) + "\n" + str(exc) + "\n")
        raise
