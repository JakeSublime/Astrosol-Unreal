import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
MAP_PATH = "/Game/Maps/MoonWorld"
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "moonworld_lights_fix.txt")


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


def main():
    lines = []
    try:
        level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        if not level_editor.load_level(MAP_PATH):
            log_failure("MoonWorld lights load", "fix_moonworld_lights.main", "Could not open {}".format(MAP_PATH))
            lines.append("FAIL load")
            return

        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
        suns = [actor for actor in actors if actor and actor.get_class().get_name() == "DirectionalLight"]
        skies = [actor for actor in actors if actor and actor.get_class().get_name() == "SkyLight"]

        if not suns:
            log_failure("MoonWorld lights sun", "fix_moonworld_lights.main", "MoonWorld has no DirectionalLight")
            lines.append("FAIL no sun")
            return

        for sun in suns:
            before = sun.get_actor_rotation()
            lines.append("sun_before rot=({:.1f},{:.1f},{:.1f})".format(before.pitch, before.yaw, before.roll))
            # Pitch down so the moon surface is lit from above.
            sun.set_actor_rotation(unreal.Rotator(0.0, -55.0, 35.0), False)
            sun.set_actor_location(unreal.Vector(0.0, 0.0, 5000.0), False, False)
            component = sun.get_component_by_class(unreal.DirectionalLightComponent)
            if component:
                component.set_editor_property("intensity", 20.0)
                component.set_editor_property("atmosphere_sun_light", True)
                component.set_mobility(unreal.ComponentMobility.MOVABLE)
            after = sun.get_actor_rotation()
            lines.append("sun_after rot=({:.1f},{:.1f},{:.1f})".format(after.pitch, after.yaw, after.roll))

        if not skies:
            log_failure("MoonWorld lights skylight", "fix_moonworld_lights.main", "MoonWorld has no SkyLight")
        for sky in skies:
            sky.set_actor_location(unreal.Vector(0.0, 0.0, 5000.0), False, False)
            component = sky.get_component_by_class(unreal.SkyLightComponent)
            if component:
                component.set_editor_property("intensity", 3.0)
                component.set_editor_property("real_time_capture", True)
                component.set_mobility(unreal.ComponentMobility.MOVABLE)
                try:
                    component.recapture_sky()
                except Exception as exc:
                    log_failure("MoonWorld lights skylight recapture", "fix_moonworld_lights.main", str(exc))
            loc = sky.get_actor_location()
            lines.append("skylight_z={:.1f}".format(loc.z))

        saved = bool(level_editor.save_current_level())
        if not saved:
            world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            saved = bool(unreal.EditorLoadingAndSavingUtils.save_map(world, MAP_PATH))
        if not saved:
            log_failure("MoonWorld lights save", "fix_moonworld_lights.main", "Failed to save {}".format(MAP_PATH))
            lines.append("FAIL save")
            return

        lines.append("OK")
    except Exception:
        log_failure("MoonWorld lights exception", "fix_moonworld_lights.main", traceback.format_exc())
        lines.append("FAIL exception")
    finally:
        with open(RESULT_PATH, "w", encoding="utf-8") as handle:
            handle.write("\n".join(lines) + "\n")
        try:
            unreal.SystemLibrary.quit_editor()
        except Exception:
            pass


main()
