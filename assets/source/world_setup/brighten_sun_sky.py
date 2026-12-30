import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "brighten_sun_sky.txt")
MATERIAL_PATH = "/Game/Astrosol/Materials/Masters/M_UnlitSky"
MEL = unreal.MaterialEditingLibrary

INSTANCE_BRIGHTNESS = {
    "/Game/Astrosol/Sky/Materials/MI_Starfield": 1.0,
    "/Game/Astrosol/Sky/Materials/MI_SunSurface": 8.0,
    "/Game/Astrosol/Sky/Materials/MI_SunCorona": 2.2,
}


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


def expressions(material):
    try:
        return list(MEL.get_material_expressions(material))
    except Exception:
        try:
            return list(material.get_editor_property("expressions"))
        except Exception as exc:
            log_failure("Sun glow material expressions", "brighten_sun_sky.expressions", str(exc))
            return []


def find_named(material, class_name, parameter_name):
    for expr in expressions(material):
        if expr is None:
            continue
        if expr.get_class().get_name() != class_name:
            continue
        try:
            if str(expr.get_editor_property("parameter_name")) == parameter_name:
                return expr
        except Exception:
            continue
    return None


def find_class(material, class_name):
    for expr in expressions(material):
        if expr is not None and expr.get_class().get_name() == class_name:
            return expr
    return None


def read_is_sky(material):
    for name in ("is_sky", "b_is_sky"):
        try:
            return name, bool(material.get_editor_property(name))
        except Exception:
            continue
    return None, None


def write_is_sky(material, name, value):
    if name is None or value is None:
        return
    try:
        material.set_editor_property(name, value)
    except Exception as exc:
        log_failure("Sun glow is_sky restore", "brighten_sun_sky.write_is_sky", str(exc))


def ensure_brightness(material, lines):
    sky_tex = find_named(material, "MaterialExpressionTextureSampleParameter2D", "SkyTexture")
    if sky_tex is None:
        log_failure("Sun glow sky texture", "brighten_sun_sky.ensure_brightness", "M_UnlitSky has no SkyTexture sample")
        lines.append("FAIL no SkyTexture")
        return False

    brightness = find_named(material, "MaterialExpressionScalarParameter", "SkyBrightness")
    multiply = find_class(material, "MaterialExpressionMultiply")
    if brightness is None:
        brightness = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -420, 180)
        brightness.set_editor_property("parameter_name", "SkyBrightness")
        brightness.set_editor_property("default_value", 1.0)
        lines.append("created SkyBrightness")
    if multiply is None:
        multiply = MEL.create_material_expression(material, unreal.MaterialExpressionMultiply, -180, 40)
        lines.append("created multiply")

    MEL.connect_material_expressions(sky_tex, "RGB", multiply, "A")
    MEL.connect_material_expressions(brightness, "", multiply, "B")
    MEL.connect_material_property(multiply, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(sky_tex, "A", unreal.MaterialProperty.MP_OPACITY)
    lines.append("wired SkyTexture * SkyBrightness")
    return True


def set_instance_brightness(path, value, lines):
    instance = unreal.EditorAssetLibrary.load_asset(path)
    if instance is None:
        log_failure("Sun glow instance load", "brighten_sun_sky.set_instance_brightness", "Could not load {}".format(path))
        lines.append("FAIL load {}".format(path))
        return False
    MEL.set_material_instance_scalar_parameter_value(instance, "SkyBrightness", float(value))
    if not unreal.EditorAssetLibrary.save_asset(path, False):
        log_failure("Sun glow instance save", "brighten_sun_sky.set_instance_brightness", "Failed to save {}".format(path))
        lines.append("FAIL save {}".format(path))
        return False
    lines.append("{} SkyBrightness={}".format(path, value))
    return True


def main():
    lines = []
    try:
        material = unreal.EditorAssetLibrary.load_asset(MATERIAL_PATH)
        if material is None:
            log_failure("Sun glow material load", "brighten_sun_sky.main", "Could not load {}".format(MATERIAL_PATH))
            lines.append("FAIL material")
            return

        sky_name, sky_value = read_is_sky(material)
        lines.append("is_sky_before={} {}".format(sky_name, sky_value))

        if not ensure_brightness(material, lines):
            return

        write_is_sky(material, sky_name, sky_value)
        MEL.recompile_material(material)
        write_is_sky(material, sky_name, sky_value)

        if not unreal.EditorAssetLibrary.save_asset(MATERIAL_PATH, False):
            log_failure("Sun glow material save", "brighten_sun_sky.main", "Failed to save {}".format(MATERIAL_PATH))
            lines.append("FAIL material save")
            return

        ok = True
        for path, value in INSTANCE_BRIGHTNESS.items():
            if not set_instance_brightness(path, value, lines):
                ok = False
        lines.append("OK" if ok else "FAIL instances")
    except Exception:
        log_failure("Sun glow exception", "brighten_sun_sky.main", traceback.format_exc())
        lines.append("FAIL exception")
    finally:
        with open(RESULT_PATH, "w", encoding="utf-8") as handle:
            handle.write("\n".join(lines) + "\n")
        try:
            unreal.SystemLibrary.quit_editor()
        except Exception:
            pass


main()
