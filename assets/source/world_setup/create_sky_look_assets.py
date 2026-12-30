import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "create_sky_look_assets.txt")
MEL = unreal.MaterialEditingLibrary
ASSET = unreal.EditorAssetLibrary
lines = []

UNLIT_PATH = "/Game/Astrosol/Materials/Masters/M_UnlitSky"
GIANT_PATH = "/Game/Astrosol/Materials/Masters/M_GasGiant"
GLARE_DIR = "/Game/Astrosol/Sky/Materials"
GLARE_NAME = "M_SunGlare"
GLARE_PATH = GLARE_DIR + "/" + GLARE_NAME

INSTANCE_BRIGHTNESS = {
    "/Game/Astrosol/Sky/Materials/MI_Starfield": 1.0,
    "/Game/Astrosol/Sky/Materials/MI_SunSurface": 8.0,
    "/Game/Astrosol/Sky/Materials/MI_SunCorona": 2.2,
}

GLARE_CODE = """
float2 delta = UV - SunUV;
delta.x *= Aspect;
float radius = length(delta);
float core = exp(-radius * radius * 28.0);
float halo = exp(-radius * 8.0);
float alpha = saturate(Strength * (core * 1.15 + halo * 0.62) * (2.0 / 3.0));
alpha = min(alpha, 0.94 * (2.0 / 3.0));
return float4(1.0, 0.97, 0.90, alpha);
"""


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


def expressions(material):
    try:
        return list(MEL.get_material_expressions(material))
    except Exception as exc:
        log_failure("Sky look material expressions", "create_sky_look_assets.expressions", str(exc))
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


def save(path):
    if not ASSET.save_asset(path, False):
        log_failure("Sky look asset save", "create_sky_look_assets.save", "Failed to save {}".format(path))
        return False
    return True


def ensure_unlit_brightness(material):
    sky_tex = find_named(material, "MaterialExpressionTextureSampleParameter2D", "SkyTexture")
    if sky_tex is None:
        log_failure("Sky look unlit texture", "create_sky_look_assets.ensure_unlit_brightness", "M_UnlitSky has no SkyTexture sample")
        return False
    brightness = find_named(material, "MaterialExpressionScalarParameter", "SkyBrightness")
    multiply = find_class(material, "MaterialExpressionMultiply")
    if brightness is None:
        brightness = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -420, 180)
        brightness.set_editor_property("parameter_name", "SkyBrightness")
        brightness.set_editor_property("default_value", 1.0)
        add("created M_UnlitSky SkyBrightness")
    if multiply is None:
        multiply = MEL.create_material_expression(material, unreal.MaterialExpressionMultiply, -180, 40)
        add("created M_UnlitSky multiply")
    MEL.connect_material_expressions(sky_tex, "RGB", multiply, "A")
    MEL.connect_material_expressions(brightness, "", multiply, "B")
    MEL.connect_material_property(multiply, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(sky_tex, "A", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(material)
    add("wired M_UnlitSky SkyTexture * SkyBrightness")
    return True


def ensure_giant_brightness(material):
    sky_tex = find_named(material, "MaterialExpressionTextureSampleParameter2D", "SkyTexture")
    if sky_tex is None:
        log_failure("Sky look giant texture", "create_sky_look_assets.ensure_giant_brightness", "M_GasGiant has no SkyTexture sample")
        return False
    brightness = find_named(material, "MaterialExpressionScalarParameter", "SkyBrightness")
    multiply = find_class(material, "MaterialExpressionMultiply")
    if brightness is None:
        brightness = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -420, 180)
        brightness.set_editor_property("parameter_name", "SkyBrightness")
        brightness.set_editor_property("default_value", 1.0)
        add("created M_GasGiant SkyBrightness")
    if multiply is None:
        multiply = MEL.create_material_expression(material, unreal.MaterialExpressionMultiply, -180, 40)
        add("created M_GasGiant multiply")
    MEL.connect_material_expressions(sky_tex, "RGB", multiply, "A")
    MEL.connect_material_expressions(brightness, "", multiply, "B")
    MEL.connect_material_property(multiply, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.recompile_material(material)
    add("wired M_GasGiant SkyTexture * SkyBrightness")
    return True


def set_instance_brightness(path, value):
    instance = ASSET.load_asset(path)
    if instance is None:
        log_failure("Sky look instance load", "create_sky_look_assets.set_instance_brightness", "Could not load {}".format(path))
        return False
    MEL.set_material_instance_scalar_parameter_value(instance, "SkyBrightness", float(value))
    if not save(path):
        return False
    add("{} SkyBrightness={}".format(path, value))
    return True


def ensure_glare_material():
    if ASSET.does_asset_exist(GLARE_PATH):
        material = ASSET.load_asset(GLARE_PATH)
        add("loaded existing M_SunGlare")
    else:
        factory = unreal.MaterialFactoryNew()
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            GLARE_NAME, GLARE_DIR, unreal.Material, factory
        )
        add("created M_SunGlare")
    if material is None:
        log_failure("Sky look glare material", "create_sky_look_assets.ensure_glare_material", "M_SunGlare could not be created")
        return False

    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    custom = find_class(material, "MaterialExpressionCustom")
    if custom is None:
        custom = MEL.create_material_expression(material, unreal.MaterialExpressionCustom, -200, 0)
        add("created M_SunGlare custom")
    custom.set_editor_property("code", GLARE_CODE)
    custom.set_editor_property("description", "GodotSunGlare")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)

    uv = find_class(material, "MaterialExpressionTextureCoordinate")
    if uv is None:
        uv = MEL.create_material_expression(material, unreal.MaterialExpressionTextureCoordinate, -620, -40)
    sun_uv = find_named(material, "MaterialExpressionVectorParameter", "SunUV")
    if sun_uv is None:
        sun_uv = MEL.create_material_expression(material, unreal.MaterialExpressionVectorParameter, -620, 80)
        sun_uv.set_editor_property("parameter_name", "SunUV")
        sun_uv.set_editor_property("default_value", unreal.LinearColor(0.5, 0.5, 0.0, 0.0))
    strength = find_named(material, "MaterialExpressionScalarParameter", "Strength")
    if strength is None:
        strength = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -620, 200)
        strength.set_editor_property("parameter_name", "Strength")
        strength.set_editor_property("default_value", 0.0)
    aspect = find_named(material, "MaterialExpressionScalarParameter", "Aspect")
    if aspect is None:
        aspect = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, -620, 300)
        aspect.set_editor_property("parameter_name", "Aspect")
        aspect.set_editor_property("default_value", 1.777)

    inputs = []
    for name in ("UV", "SunUV", "Strength", "Aspect"):
        item = unreal.CustomInput()
        item.set_editor_property("input_name", name)
        inputs.append(item)
    custom.set_editor_property("inputs", inputs)
    MEL.connect_material_expressions(uv, "", custom, "UV")
    MEL.connect_material_expressions(sun_uv, "", custom, "SunUV")
    MEL.connect_material_expressions(strength, "", custom, "Strength")
    MEL.connect_material_expressions(aspect, "", custom, "Aspect")

    rgb = find_class(material, "MaterialExpressionComponentMask")
    masks = [expr for expr in expressions(material) if expr is not None and expr.get_class().get_name() == "MaterialExpressionComponentMask"]
    rgb_mask = None
    alpha_mask = None
    for mask in masks:
        try:
            if bool(mask.get_editor_property("a")) and not bool(mask.get_editor_property("r")):
                alpha_mask = mask
            elif bool(mask.get_editor_property("r")) and not bool(mask.get_editor_property("a")):
                rgb_mask = mask
        except Exception:
            continue
    if rgb_mask is None:
        rgb_mask = MEL.create_material_expression(material, unreal.MaterialExpressionComponentMask, 80, -40)
        rgb_mask.set_editor_property("r", True)
        rgb_mask.set_editor_property("g", True)
        rgb_mask.set_editor_property("b", True)
        rgb_mask.set_editor_property("a", False)
    if alpha_mask is None:
        alpha_mask = MEL.create_material_expression(material, unreal.MaterialExpressionComponentMask, 80, 80)
        alpha_mask.set_editor_property("r", False)
        alpha_mask.set_editor_property("g", False)
        alpha_mask.set_editor_property("b", False)
        alpha_mask.set_editor_property("a", True)
    MEL.connect_material_expressions(custom, "", rgb_mask, "")
    MEL.connect_material_expressions(custom, "", alpha_mask, "")
    MEL.connect_material_property(rgb_mask, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(alpha_mask, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(material)
    if not save(GLARE_PATH):
        return False
    add("wired M_SunGlare")
    return True


def main():
    try:
        unlit = ASSET.load_asset(UNLIT_PATH)
        giant = ASSET.load_asset(GIANT_PATH)
        if unlit is None:
            log_failure("Sky look unlit load", "create_sky_look_assets.main", "M_UnlitSky failed to load")
            return
        if giant is None:
            log_failure("Sky look giant load", "create_sky_look_assets.main", "M_GasGiant failed to load")
            return
        ok = ensure_unlit_brightness(unlit) and save(UNLIT_PATH)
        ok = ensure_giant_brightness(giant) and save(GIANT_PATH) and ok
        for path, value in INSTANCE_BRIGHTNESS.items():
            if not set_instance_brightness(path, value):
                ok = False
        if not ensure_glare_material():
            ok = False
        add("OK" if ok else "FAIL")
    except Exception:
        log_failure("Sky look asset exception", "create_sky_look_assets.main", traceback.format_exc())
        add("FAIL exception")
    finally:
        os.makedirs(os.path.dirname(RESULT_PATH), exist_ok=True)
        with open(RESULT_PATH, "w", encoding="utf-8") as handle:
            handle.write("\n".join(lines) + "\n")


main()
