"""Move imported moon rock meshes into one Meshes folder and report size."""
import os
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "moon_rock_flatten_result.txt")
DEST = "/Game/Astrosol/Terrain/SurfaceRocks/Meshes"

ROCKS = (
    "SM_MoonRockBasaltBlock",
    "SM_MoonRockBasaltLump",
    "SM_MoonRockBasaltSlab",
    "SM_MoonRockBasaltCobble",
    "SM_MoonRockBrecciaWedge",
    "SM_MoonRockBrecciaLump",
    "SM_MoonRockBasaltFracture",
    "SM_MoonRockVolcanicBoulder",
    "SM_MoonRockBrecciaCobble",
    "SM_MoonRockBasaltChip",
    "SM_MoonRockMediumBoulderA",
    "SM_MoonRockMediumBoulderB",
    "SM_MoonRockMediumBoulderC",
    "SM_MoonRockMediumBoulderD",
    "SM_MoonRockLargeBoulderA",
    "SM_MoonRockLargeBoulderB",
    "SM_MoonRockLargeBoulderC",
    "SM_MoonRockLargeBoulderD",
)

EDITOR_ASSET = unreal.EditorAssetLibrary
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


def find_mesh(name):
    assets = EDITOR_ASSET.list_assets(DEST, recursive=True, include_folder=False)
    for path in assets:
        if path.endswith("/" + name) or path.endswith("." + name) or path.split(".")[-1] == name:
            return path.split(".")[0]
        if path.rstrip("/").endswith("/" + name):
            return path.split(".")[0]
    # list_assets returns Package.Asset
    for path in assets:
        package = path.split(".")[0]
        if package.endswith("/" + name):
            return package
    return None


def main():
    for name in ROCKS:
        src = find_mesh(name)
        dest = "{}/{}".format(DEST, name)
        if src is None:
            log_failure("Moon rock flatten missing mesh", name, DEST)
            add("missing " + name)
            continue
        if src != dest:
            if EDITOR_ASSET.does_asset_exist(dest):
                EDITOR_ASSET.delete_asset(dest)
            moved = EDITOR_ASSET.rename_asset(src, dest)
            if not moved:
                log_failure("Moon rock flatten rename failed", name, src)
                add("rename failed " + name)
                continue
        mesh = EDITOR_ASSET.load_asset(dest)
        if mesh is None:
            log_failure("Moon rock flatten load failed", name, dest)
            add("load failed " + name)
            continue
        bounds = mesh.get_bounds()
        extent = bounds.box_extent
        mats = mesh.get_editor_property("static_materials")
        mat_names = []
        for slot in mats:
            iface = slot.get_editor_property("material_interface")
            mat_names.append(iface.get_name() if iface else "none")
        add("{} extent_cm=({:.1f},{:.1f},{:.1f}) mats={}".format(
            name, extent.x * 2.0, extent.y * 2.0, extent.z * 2.0, ",".join(mat_names)
        ))

    leftovers = EDITOR_ASSET.list_assets(DEST, recursive=False, include_folder=True)
    for path in leftovers:
        if EDITOR_ASSET.does_directory_exist(path):
            EDITOR_ASSET.delete_directory(path)
            add("removed folder " + path)

    os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
    with open(RESULT_PATH, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")
    add("moon rock flatten done")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        log_failure("Moon rock flatten failed", "flatten_moon_rocks.main", str(exc))
        os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
        with open(RESULT_PATH, "w", encoding="utf-8") as handle:
            handle.write("\n".join(lines) + "\n" + str(exc) + "\n")
        raise
