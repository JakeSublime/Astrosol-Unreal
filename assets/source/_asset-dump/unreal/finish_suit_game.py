"""Assign suit physics assets and drop unused imported leftovers."""
import os
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "suit_game_finish_result.txt")
EDITOR_ASSET = unreal.EditorAssetLibrary
MESH_FOLDER = "/Game/Astrosol/Equipment/Suit/Meshes"
PHYS_FOLDER = "/Game/Astrosol/Equipment/Suit/Physics"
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


for path in EDITOR_ASSET.list_assets(MESH_FOLDER, False, False):
    mesh = EDITOR_ASSET.load_asset(path)
    if not isinstance(mesh, unreal.SkeletalMesh):
        continue
    name = mesh.get_name()
    phys_path = PHYS_FOLDER + "/" + name + "_PhysicsAsset"
    phys = EDITOR_ASSET.load_asset(phys_path) if EDITOR_ASSET.does_asset_exist(phys_path) else None
    if phys is None:
        lines.append("no physics " + name)
        continue
    try:
        mesh.set_editor_property("physics_asset", phys)
        EDITOR_ASSET.save_asset(path, False)
        current = mesh.get_editor_property("physics_asset")
        lines.append(
            "physics {} -> {}".format(name, current.get_name() if current else "None")
        )
    except Exception as exc:
        log_failure("Suit physics assign failed", name, str(exc))
        lines.append("physics failed {} {}".format(name, exc))

for folder in (
    "/Game/Astrosol/Equipment/Suit/Materials/Imported",
    "/Game/Astrosol/Equipment/Suit/Textures/Imported",
):
    if not EDITOR_ASSET.does_directory_exist(folder):
        continue
    blocked = False
    for asset_path in EDITOR_ASSET.list_assets(folder, True, False):
        refs = EDITOR_ASSET.find_package_referencers_for_asset(asset_path, False)
        live = [ref for ref in refs if "/Imported/" not in ref]
        if live:
            blocked = True
            lines.append("kept {} refs={}".format(asset_path, ",".join(live[:3])))
    if not blocked:
        EDITOR_ASSET.delete_directory(folder)
        lines.append("deleted " + folder)

skel = EDITOR_ASSET.load_asset(MESH_FOLDER + "/SKEL_Suit")
lines.append("skel {}".format(skel.get_path_name() if skel else "None"))
body = EDITOR_ASSET.load_asset(MESH_FOLDER + "/SuitBody")
if body:
    lines.append("body sockets {}".format(body.num_sockets() if hasattr(body, "num_sockets") else "?"))
    if hasattr(body, "num_sockets"):
        for index in range(body.num_sockets()):
            socket = body.get_socket_by_index(index)
            if socket:
                lines.append(
                    "socket {} bone={}".format(
                        socket.get_editor_property("socket_name"),
                        socket.get_editor_property("bone_name"),
                    )
                )

os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
with open(RESULT_PATH, "w", encoding="utf-8") as handle:
    handle.write("\n".join(lines) + "\n")
