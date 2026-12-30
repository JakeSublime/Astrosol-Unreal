import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
MAP_PATH = "/Game/Maps/MoonWorld"
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "sky_rig_place.txt")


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


def save_map(level_editor):
    try:
        if level_editor.save_current_level():
            return True
    except Exception as exc:
        log_failure("Sky rig save_current_level", "place_sky_rig.save_map", str(exc))
    try:
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        if unreal.EditorLoadingAndSavingUtils.save_map(world, MAP_PATH):
            return True
    except Exception as exc:
        log_failure("Sky rig save_map", "place_sky_rig.save_map", str(exc))
    return False


def main():
    lines = []
    try:
        sky_class = unreal.load_class(None, "/Script/Astrosol.AstrosolSkyRig")
        if sky_class is None:
            log_failure("Sky rig class", "place_sky_rig.main", "AAstrosolSkyRig class failed to load")
            lines.append("FAIL class")
            return

        level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        if not level_editor.load_level(MAP_PATH):
            log_failure("Sky rig load", "place_sky_rig.main", "Could not open {}".format(MAP_PATH))
            lines.append("FAIL load")
            return

        actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        actors = actor_subsystem.get_all_level_actors()
        existing = [actor for actor in actors if actor and actor.get_class().get_name() == "AstrosolSkyRig"]
        if existing:
            sky = existing[0]
            lines.append("sky_rig=existing")
        else:
            sky = actor_subsystem.spawn_actor_from_class(sky_class, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
            if sky is None:
                log_failure("Sky rig spawn", "place_sky_rig.main", "Failed to spawn AAstrosolSkyRig")
                lines.append("FAIL spawn")
                return
            sky.set_actor_label("MoonSkyRig")
            lines.append("sky_rig=spawned")

        for actor in actors:
            if actor and actor.get_class().get_name() == "SkyAtmosphere":
                actor.set_actor_hidden_in_game(True)
                actor.set_is_temporarily_hidden_in_editor(True)
                lines.append("atmosphere_hidden={}".format(actor.get_actor_label()))

        if not save_map(level_editor):
            log_failure("Sky rig save", "place_sky_rig.main", "Failed to save {}".format(MAP_PATH))
            lines.append("FAIL save")
            return

        lines.append("OK")
    except Exception:
        log_failure("Sky rig exception", "place_sky_rig.main", traceback.format_exc())
        lines.append("FAIL exception")
    finally:
        with open(RESULT_PATH, "w", encoding="utf-8") as handle:
            handle.write("\n".join(lines) + "\n")
        try:
            unreal.SystemLibrary.quit_editor()
        except Exception:
            pass


main()
