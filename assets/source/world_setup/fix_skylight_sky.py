import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
MAP_PATH = "/Game/Maps/MoonWorld"
MATERIAL_PATH = "/Game/Astrosol/Materials/Masters/M_UnlitSky"
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "skylight_sky_fix.txt")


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
        log_failure("SkyLight fix save_current_level", "fix_skylight_sky.save_map", str(exc))
    try:
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        if unreal.EditorLoadingAndSavingUtils.save_map(world, MAP_PATH):
            return True
    except Exception as exc:
        log_failure("SkyLight fix save_map", "fix_skylight_sky.save_map", str(exc))
    return False


def main():
    lines = []
    try:
        material = unreal.EditorAssetLibrary.load_asset(MATERIAL_PATH)
        if material is None:
            log_failure("SkyLight fix material", "fix_skylight_sky.main", "Could not load {}".format(MATERIAL_PATH))
            lines.append("FAIL material")
            return

        set_ok = False
        for name in ("is_sky", "b_is_sky"):
            try:
                material.set_editor_property(name, False)
                lines.append("is_sky_prop={} value=False".format(name))
                set_ok = True
                break
            except Exception as exc:
                lines.append("is_sky_try_{}={}".format(name, exc))
        if not set_ok:
            log_failure("SkyLight fix is_sky", "fix_skylight_sky.main", "Could not mark M_UnlitSky as IsSky")
            lines.append("FAIL is_sky")
            return

        try:
            unreal.MaterialEditingLibrary.recompile_material(material)
        except Exception as exc:
            log_failure("SkyLight fix recompile", "fix_skylight_sky.main", str(exc))

        if not unreal.EditorAssetLibrary.save_asset(MATERIAL_PATH, False):
            log_failure("SkyLight fix material save", "fix_skylight_sky.main", "Failed to save {}".format(MATERIAL_PATH))
            lines.append("FAIL material save")
            return

        level_editor = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        if not level_editor.load_level(MAP_PATH):
            log_failure("SkyLight fix load", "fix_skylight_sky.main", "Could not open {}".format(MAP_PATH))
            lines.append("FAIL load")
            return

        actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
        starts = [actor for actor in actors if isinstance(actor, unreal.PlayerStart)]
        for start in starts:
            start.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
            lines.append("player_start_reset")

        skies = [actor for actor in actors if actor and actor.get_class().get_name() == "SkyLight"]
        for sky in skies:
            component = sky.get_component_by_class(unreal.SkyLightComponent)
            if component is None:
                log_failure("SkyLight fix component", "fix_skylight_sky.main", "SkyLight has no SkyLightComponent")
                continue
            component.set_editor_property("real_time_capture", False)
            try:
                component.recapture_sky()
            except Exception as exc:
                log_failure("SkyLight fix recapture", "fix_skylight_sky.main", str(exc))
            lines.append("skylight_realtime=False")

        if not save_map(level_editor):
            log_failure("SkyLight fix map save", "fix_skylight_sky.main", "Failed to save {}".format(MAP_PATH))
            lines.append("FAIL save")
            return

        lines.append("OK")
    except Exception:
        log_failure("SkyLight fix exception", "fix_skylight_sky.main", traceback.format_exc())
        lines.append("FAIL exception")
    finally:
        with open(RESULT_PATH, "w", encoding="utf-8") as handle:
            handle.write("\n".join(lines) + "\n")
        try:
            unreal.SystemLibrary.quit_editor()
        except Exception:
            pass


main()
