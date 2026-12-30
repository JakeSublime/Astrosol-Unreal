import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
MAP_PATH = "/Game/Maps/MoonWorld"
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "moonworld_spawn_fix.txt")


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
            log_failure(
                "MoonWorld spawn fix load",
                "fix_moonworld_spawn.main",
                "Could not open {}".format(MAP_PATH),
            )
            lines.append("FAIL load")
            return

        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
        player_starts = [actor for actor in actors if isinstance(actor, unreal.PlayerStart)]
        atmospheres = [actor for actor in actors if actor and actor.get_class().get_name() == "SkyAtmosphere"]

        if not player_starts:
            log_failure(
                "MoonWorld spawn fix player start",
                "fix_moonworld_spawn.main",
                "MoonWorld has no PlayerStart",
            )
            lines.append("FAIL no player start")
            return

        for player_start in player_starts:
            player_start.set_actor_location(unreal.Vector(0.0, 0.0, 4000.0), False, False)
            loc = player_start.get_actor_location()
            lines.append("player_start_z={:.1f}".format(loc.z))

        for atmosphere in atmospheres:
            component = atmosphere.get_component_by_class(unreal.SkyAtmosphereComponent)
            if component is None:
                log_failure(
                    "MoonWorld spawn fix atmosphere",
                    "fix_moonworld_spawn.main",
                    "SkyAtmosphere actor has no SkyAtmosphereComponent",
                )
                continue
            component.set_editor_property(
                "transform_mode",
                unreal.SkyAtmosphereTransformMode.PLANET_TOP_AT_COMPONENT_TRANSFORM,
            )
            atmosphere.set_actor_location(unreal.Vector(0.0, 0.0, 0.0), False, False)
            lines.append("atmosphere_mode=PlanetTopAtComponentTransform")
            lines.append("atmosphere_z=0.0")

        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        if world:
            world.modify()

        saved = False
        try:
            saved = bool(level_editor.save_current_level())
        except Exception as exc:
            log_failure(
                "MoonWorld spawn fix save_current_level",
                "fix_moonworld_spawn.main",
                str(exc),
            )
        if not saved:
            try:
                world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
                saved = bool(unreal.EditorLoadingAndSavingUtils.save_map(world, MAP_PATH))
            except Exception as exc:
                log_failure(
                    "MoonWorld spawn fix save_map",
                    "fix_moonworld_spawn.main",
                    str(exc),
                )
        if not saved:
            try:
                saved = bool(unreal.EditorAssetLibrary.save_asset(MAP_PATH, False))
            except Exception as exc:
                log_failure(
                    "MoonWorld spawn fix save_asset",
                    "fix_moonworld_spawn.main",
                    str(exc),
                )
        if not saved:
            log_failure(
                "MoonWorld spawn fix save",
                "fix_moonworld_spawn.main",
                "Failed to save {}".format(MAP_PATH),
            )
            lines.append("FAIL save")
            return

        lines.append("OK")
    except Exception:
        log_failure(
            "MoonWorld spawn fix exception",
            "fix_moonworld_spawn.main",
            traceback.format_exc(),
        )
        lines.append("FAIL exception")
    finally:
        with open(RESULT_PATH, "w", encoding="utf-8") as handle:
            handle.write("\n".join(lines) + "\n")
        try:
            unreal.SystemLibrary.quit_editor()
        except Exception:
            pass


main()
