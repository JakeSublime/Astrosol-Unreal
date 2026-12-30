import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
MAP_PATH = "/Game/Maps/MoonWorld"
MATERIAL_PATH = "/Game/Astrosol/Terrain/Regolith/Materials/MI_regolith"
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "regolith_ground_apply.txt")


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


def prop(obj, name):
    try:
        return obj.get_editor_property(name)
    except Exception as exc:
        return "ERR:{}".format(exc)


def save_map(level_editor):
    try:
        if level_editor.save_current_level():
            return True
    except Exception as exc:
        log_failure("Regolith ground save_current_level", "apply_regolith_ground.save_map", str(exc))
    try:
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        if unreal.EditorLoadingAndSavingUtils.save_map(world, MAP_PATH):
            return True
    except Exception as exc:
        log_failure("Regolith ground save_map", "apply_regolith_ground.save_map", str(exc))
    try:
        if unreal.EditorAssetLibrary.save_asset(MAP_PATH, False):
            return True
    except Exception as exc:
        log_failure("Regolith ground save_asset", "apply_regolith_ground.save_map", str(exc))
    return False


def main():
    lines = []
    try:
        material = unreal.EditorAssetLibrary.load_asset(MATERIAL_PATH)
        if material is None:
            log_failure(
                "Regolith ground material",
                "apply_regolith_ground.main",
                "Could not load {}".format(MATERIAL_PATH),
            )
            lines.append("FAIL material")
            return

        parent = prop(material, "parent")
        lines.append("material={}".format(material.get_path_name()))
        lines.append("parent={}".format(parent.get_path_name() if parent and not isinstance(parent, str) else parent))

        try:
            tile = unreal.MaterialEditingLibrary.get_material_instance_scalar_parameter_value(material, "TileSize")
            lines.append("tile_size={}".format(tile))
        except Exception as exc:
            log_failure("Regolith ground tile size", "apply_regolith_ground.main", str(exc))

        level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        if not level_editor.load_level(MAP_PATH):
            log_failure("Regolith ground load", "apply_regolith_ground.main", "Could not open {}".format(MAP_PATH))
            lines.append("FAIL load")
            return

        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
        voxel_worlds = [actor for actor in actors if actor and actor.get_class().get_name() == "VoxelWorld"]
        if not voxel_worlds:
            log_failure("Regolith ground voxel world", "apply_regolith_ground.main", "MoonWorld has no VoxelWorld")
            lines.append("FAIL no voxel world")
            return

        for voxel_world in voxel_worlds:
            before = prop(voxel_world, "voxel_material")
            lines.append("before_material={}".format(before))
            voxel_world.set_editor_property("voxel_material", material)
            voxel_world.set_editor_property("material_config", unreal.VoxelMaterialConfig.RGB)
            after = prop(voxel_world, "voxel_material")
            lines.append("after_material={}".format(after))
            if after is None or isinstance(after, str):
                log_failure(
                    "Regolith ground assign",
                    "apply_regolith_ground.main",
                    "VoxelWorld material did not stick: {}".format(after),
                )
                lines.append("FAIL assign")
                return

        if not save_map(level_editor):
            log_failure("Regolith ground save", "apply_regolith_ground.main", "Failed to save {}".format(MAP_PATH))
            lines.append("FAIL save")
            return

        lines.append("OK")
    except Exception:
        log_failure("Regolith ground exception", "apply_regolith_ground.main", traceback.format_exc())
        lines.append("FAIL exception")
    finally:
        with open(RESULT_PATH, "w", encoding="utf-8") as handle:
            handle.write("\n".join(lines) + "\n")
        try:
            unreal.SystemLibrary.quit_editor()
        except Exception:
            pass


main()
