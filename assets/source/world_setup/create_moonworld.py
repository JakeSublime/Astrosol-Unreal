import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
MAP_PATH = "/Game/Maps/MoonWorld"
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "moonworld_create_result.txt")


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


def write_result(text):
    os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
    with open(RESULT_PATH, "w", encoding="utf-8") as handle:
        handle.write(text)


def set_prop(obj, names, value):
    last_error = None
    for name in names:
        try:
            obj.set_editor_property(name, value)
            return True
        except Exception as exc:
            last_error = exc
    log_failure(
        "MoonWorld set property",
        "create_moonworld.set_prop",
        "Could not set {} on {}: {}".format("/".join(names), obj, last_error),
    )
    return False


def set_movable(actor):
    if actor is None:
        return
    root = actor.root_component
    if root:
        root.set_mobility(unreal.ComponentMobility.MOVABLE)
    for component in actor.get_components_by_class(unreal.SceneComponent):
        component.set_mobility(unreal.ComponentMobility.MOVABLE)


def spawn(actor_class, location, rotation=None, label=None):
    if rotation is None:
        rotation = unreal.Rotator(0.0, 0.0, 0.0)
    actor = unreal.EditorLevelLibrary.spawn_actor_from_class(actor_class, location, rotation)
    if actor is None:
        log_failure(
            "MoonWorld spawn actor",
            "create_moonworld.spawn",
            "Failed to spawn {}".format(actor_class),
        )
        return None
    if label:
        actor.set_actor_label(label)
    return actor


def create_blank_map():
    if unreal.EditorAssetLibrary.does_asset_exist(MAP_PATH):
        unreal.EditorLevelLibrary.load_level(MAP_PATH)
        actors = unreal.EditorLevelLibrary.get_all_level_actors()
        for actor in actors:
            if actor and not isinstance(actor, unreal.WorldSettings):
                unreal.EditorLevelLibrary.destroy_actor(actor)
        return True

    created = False
    try:
        created = bool(unreal.EditorLevelLibrary.new_level(MAP_PATH, False))
    except TypeError:
        created = bool(unreal.EditorLevelLibrary.new_level(MAP_PATH))
    except Exception as exc:
        log_failure(
            "MoonWorld new_level",
            "create_moonworld.create_blank_map",
            str(exc),
        )
        created = False

    if not created:
        try:
            subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
            created = bool(subsystem.new_level(MAP_PATH))
        except Exception as exc:
            log_failure(
                "MoonWorld LevelEditorSubsystem new_level",
                "create_moonworld.create_blank_map",
                str(exc),
            )
            created = False

    if not created:
        log_failure(
            "MoonWorld create map",
            "create_moonworld.create_blank_map",
            "Could not create {}".format(MAP_PATH),
        )
    return created


def configure_voxel_world(voxel_world):
    generator_class = unreal.load_class(None, "/Script/Astrosol.AstrosolMoonGenerator")
    if generator_class is None:
        log_failure(
            "MoonWorld generator class",
            "create_moonworld.configure_voxel_world",
            "Could not load /Script/Astrosol.AstrosolMoonGenerator",
        )
        return False

    material = unreal.load_asset("/Voxel/Examples/Materials/RGB/M_VoxelMaterial_Colors")
    if material is None:
        log_failure(
            "MoonWorld voxel material",
            "create_moonworld.configure_voxel_world",
            "Could not load /Voxel/Examples/Materials/RGB/M_VoxelMaterial_Colors",
        )

    ok = True
    ok = set_prop(voxel_world, ["voxel_size"], 100.0) and ok
    ok = set_prop(voxel_world, ["render_octree_depth"], 8) and ok
    ok = set_prop(voxel_world, ["create_world_automatically", "b_create_world_automatically"], True) and ok
    ok = set_prop(voxel_world, ["use_camera_if_no_invokers_found", "b_use_camera_if_no_invokers_found"], True) and ok
    ok = set_prop(voxel_world, ["render_type"], unreal.VoxelRenderType.MARCHING_CUBES) and ok
    ok = set_prop(voxel_world, ["material_config"], unreal.VoxelMaterialConfig.RGB) and ok
    if material is not None:
        ok = set_prop(voxel_world, ["voxel_material"], material) and ok
    if not ok:
        return False

    try:
        voxel_world.set_generator_class(generator_class)
    except Exception:
        picker = unreal.VoxelGeneratorPicker()
        picker.set_editor_property("type", unreal.VoxelGeneratorPickerType.CLASS)
        picker.set_editor_property("class", generator_class)
        voxel_world.set_editor_property("generator", picker)

    return True


def configure_world_settings():
    world = unreal.EditorLevelLibrary.get_editor_world()
    if world is None:
        log_failure(
            "MoonWorld editor world",
            "create_moonworld.configure_world_settings",
            "Editor world was null",
        )
        return
    settings = world.get_world_settings()
    game_mode = unreal.load_class(None, "/Script/Astrosol.AstrosolGameMode")
    if settings is None or game_mode is None:
        log_failure(
            "MoonWorld game mode",
            "create_moonworld.configure_world_settings",
            "World settings or AstrosolGameMode class was missing",
        )
        return
    settings.set_editor_property("default_game_mode", game_mode)


def main():
    try:
        voxel_world_class = unreal.load_class(None, "/Script/Voxel.VoxelWorld")
        if voxel_world_class is None:
            log_failure(
                "MoonWorld VoxelFree load",
                "create_moonworld.main",
                "VoxelWorld class was not available; VoxelFree did not load",
            )
            write_result("FAIL VoxelFree did not load\n")
            return

        if not create_blank_map():
            write_result("FAIL could not create map\n")
            return

        sun = spawn(
            unreal.DirectionalLight,
            unreal.Vector(0.0, 0.0, 800.0),
            unreal.Rotator(-46.0, 35.0, 0.0),
            "MoonSun",
        )
        set_movable(sun)
        if sun:
            light = sun.get_component_by_class(unreal.DirectionalLightComponent)
            if light:
                light.set_editor_property("intensity", 8.0)
                light.set_editor_property("atmosphere_sun_light", True)
                light.set_mobility(unreal.ComponentMobility.MOVABLE)

        sky_light = spawn(unreal.SkyLight, unreal.Vector(0.0, 0.0, 600.0), label="MoonSkyLight")
        set_movable(sky_light)
        if sky_light:
            component = sky_light.get_component_by_class(unreal.SkyLightComponent)
            if component:
                component.set_mobility(unreal.ComponentMobility.MOVABLE)
                component.set_editor_property("real_time_capture", True)
                component.set_editor_property("intensity", 1.0)

        atmosphere = spawn(unreal.SkyAtmosphere, unreal.Vector(0.0, 0.0, 0.0), label="MoonSkyAtmosphere")
        set_movable(atmosphere)

        player_start = spawn(
            unreal.PlayerStart,
            unreal.Vector(0.0, 0.0, 400.0),
            unreal.Rotator(0.0, 0.0, 0.0),
            "MoonPlayerStart",
        )

        voxel_world = spawn(
            voxel_world_class,
            unreal.Vector(0.0, 0.0, 0.0),
            label="MoonVoxelWorld",
        )
        if voxel_world is None or not configure_voxel_world(voxel_world):
            write_result("FAIL voxel world setup\n")
            return

        configure_world_settings()

        saved = unreal.EditorLevelLibrary.save_current_level()
        if not saved:
            saved = unreal.EditorLoadingAndSavingUtils.save_map(
                unreal.EditorLevelLibrary.get_editor_world(),
                MAP_PATH,
            )
        if not saved:
            log_failure(
                "MoonWorld save",
                "create_moonworld.main",
                "Failed to save {}".format(MAP_PATH),
            )
            write_result("FAIL save map\n")
            return

        actors = unreal.EditorLevelLibrary.get_all_level_actors()
        labels = [actor.get_actor_label() for actor in actors if actor]
        write_result(
            "OK\nmap={}\nvoxel_world={}\nplayer_start={}\nactors={}\n".format(
                MAP_PATH,
                voxel_world.get_actor_label() if voxel_world else "missing",
                player_start.get_actor_label() if player_start else "missing",
                ",".join(labels),
            )
        )
    except Exception:
        log_failure(
            "MoonWorld create exception",
            "create_moonworld.main",
            traceback.format_exc(),
        )
        write_result("FAIL exception\n")
    finally:
        try:
            unreal.SystemLibrary.quit_editor()
        except Exception:
            pass


main()
