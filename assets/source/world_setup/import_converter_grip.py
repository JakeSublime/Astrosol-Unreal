import os
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
SRC_NESTED = "/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Grip/StaticMeshes/SM_Grip"
DEST = "/Game/Astrosol/Equipment/MatterConverter/Meshes/SM_Grip"
MI_PATH = "/Game/Astrosol/Equipment/MatterConverter/Materials/MI_grip.MI_grip"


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


mesh = unreal.load_asset(DEST + ".SM_Grip")
if mesh is None:
    nested = unreal.load_asset(SRC_NESTED + ".SM_Grip")
    if nested is None:
        log_failure("AstrosolMining converter grip", "import_converter_grip", "Nested SM_Grip is missing")
        raise RuntimeError("nested grip missing")
    if not unreal.EditorAssetLibrary.rename_asset(SRC_NESTED, DEST):
        log_failure("AstrosolMining converter grip", "import_converter_grip", "Could not move SM_Grip beside the other converter meshes")
        raise RuntimeError("rename failed")
    mesh = unreal.load_asset(DEST + ".SM_Grip")

if mesh is None:
    log_failure("AstrosolMining converter grip", "import_converter_grip", "SM_Grip did not load after import")
    raise RuntimeError("grip load failed")

grip_mat = unreal.load_asset(MI_PATH)
if grip_mat is None:
    log_failure("AstrosolMining converter grip", "import_converter_grip", "MI_grip is missing")
else:
    mesh.set_material(0, grip_mat)

unreal.EditorAssetLibrary.save_asset(DEST)
box = mesh.get_bounding_box()
unreal.log("IMPORT SM_Grip min=%s max=%s mat=%s" % (box.min, box.max, mesh.get_material(0)))
