# Build M_TerrainGlow and apply the dust glow edits. Safe to run more than once.
import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
HLSL_PATH = os.path.join(SCRIPT_DIR, "terrain_glow.hlsl")
MEL = unreal.MaterialEditingLibrary
ASSET = unreal.EditorAssetLibrary
lines = []
failed = False

GLOW_DIR = "/Game/Astrosol/Sky/Materials"
GLOW_NAME = "M_TerrainGlow"
GLOW_PATH = GLOW_DIR + "/" + GLOW_NAME
FOG_PATH = GLOW_DIR + "/M_DustFog"
MOTE_PATH = GLOW_DIR + "/M_DustMote"

GLOW_PREAMBLE = r'''
float2 GlowBufferUV(float2 ViewportUV, int SceneTextureId)
{
	return ClampSceneTextureUV(ViewportUVToSceneTextureUV(ViewportUV, SceneTextureId), SceneTextureId);
}
'''

FOG_BODY_TAIL_OLD = "Color *= (1.0 + Glow) * DustSceneScale * max(DustColor.a, 0.0);\nreturn float4(Color, Alpha);"
FOG_BODY_TAIL_NEW = """Color *= (1.0 + Glow) * DustSceneScale * max(DustColor.a, 0.0);
float HazeGlow = max(FogGlow.x, 0.0) * SunLook * saturate(FogGlow.y);
Color *= (1.0 + HazeGlow);
return float4(Color, Alpha);"""

MOTE_PLACE_OLD = "float4 Base, float4 Tint, out float4 OutColor, out float OutHalfM)"
MOTE_PLACE_NEW = "float4 Base, float4 Tint, out float4 OutColor, out float OutHalfM, out float OutSunShare)"
MOTE_INIT_OLD = "\tOutColor = float4(0.0, 0.0, 0.0, 0.0);\n\tOutHalfM = 0.0;"
MOTE_INIT_NEW = "\tOutColor = float4(0.0, 0.0, 0.0, 0.0);\n\tOutHalfM = 0.0;\n\tOutSunShare = 0.0;"
MOTE_SUN_OLD = "\tOutColor = float4(Color, saturate(Opacity));\n\treturn Center;"
MOTE_SUN_NEW = "\tOutColor = float4(Color, saturate(Opacity));\n\tOutSunShare = SunLook;\n\treturn Center;"

MOTE_WPO = r'''
float3 CamM = (CameraPos - DustRef.xyz) * 0.01;
float4 Color;
float HalfM;
float SunShare;
float3 Center = DustMotePlace(NearMap, NearMapSampler, LocalPos, CamM, NearRect, DustStrength, SunDir.w,
	MoteParams, MoteSpawn, MoteLook, float4(1, 1, 1, 1), float4(1, 1, 1, 1), Color, HalfM, SunShare);
float HaloAmt = max(MoteGlow.x, 0.0) * saturate(MoteGlow.y) * saturate(SunShare);
float Expand = 1.0 + HaloAmt * 2.4;
float2 Corner = (UV0 * 2.0 - 1.0) * HalfM * 100.0 * Expand;
return (Center - CamM) * 100.0 + (CameraPos - WorldPos)
	+ ResolvedView.ViewRight * Corner.x + ResolvedView.ViewUp * Corner.y;
'''

MOTE_DATA = r'''
float3 CamM = (CameraPos - DustRef.xyz) * 0.01;
float4 Color;
float HalfM;
float SunShare;
DustMotePlace(NearMap, NearMapSampler, LocalPos, CamM, NearRect, DustStrength, SunDir.w,
	MoteParams, MoteSpawn, MoteLook, DustColor, GiantTint, Color, HalfM, SunShare);
MoteSun = SunShare;
return Color;
'''

MOTE_PS = r'''
float HaloAmt = max(MoteGlow.x, 0.0) * saturate(MoteGlow.y) * saturate(MoteSun);
float Expand = 1.0 + HaloAmt * 2.4;
float2 P = UV0 * 2.0 - 1.0;
float R = length(P) * Expand;
float Disc = (R <= 1.0) ? (1.0 - smoothstep(0.2, 1.0, R)) : 0.0;
float Halo = (1.0 - smoothstep(0.85, max(Expand, 1.001), R)) * HaloAmt * 0.42;
float Alpha = saturate(MoteData.a) * saturate(max(Disc, Halo));
float3 Color = MoteData.rgb * (1.0 + Disc * HaloAmt * 0.12);
return float4(Color, Alpha);
'''


def log_failure(record_name, where, why):
    global failed
    failed = True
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
    lines.append(str(text))
    unreal.log(str(text))


def expressions(material):
    try:
        return list(MEL.get_material_expressions(material))
    except Exception as exc:
        log_failure("Terrain glow expressions", "build_terrain_glow.expressions", str(exc))
        return []


def find_class(material, class_name):
    for expr in expressions(material):
        if expr is not None and expr.get_class().get_name() == class_name:
            return expr
    return None


def find_named(material, class_name, parameter_name):
    for expr in expressions(material):
        if expr is None or expr.get_class().get_name() != class_name:
            continue
        try:
            if str(expr.get_editor_property("parameter_name")) == parameter_name:
                return expr
        except Exception:
            continue
    return None


def find_custom(material, description):
    for expr in expressions(material):
        if expr is None or expr.get_class().get_name() != "MaterialExpressionCustom":
            continue
        try:
            if str(expr.get_editor_property("description")) == description:
                return expr
        except Exception:
            continue
    return None


def find_scene_texture(material, scene_id):
    for expr in expressions(material):
        if expr is None or expr.get_class().get_name() != "MaterialExpressionSceneTexture":
            continue
        try:
            if expr.get_editor_property("scene_texture_id") == scene_id:
                return expr
        except Exception:
            continue
    return None


def save(path):
    if not ASSET.save_asset(path, False):
        log_failure("Terrain glow save", "build_terrain_glow.save", "Failed to save {}".format(path))
        return False
    return True


def ensure_scalar(material, name, default, x, y):
    node = find_named(material, "MaterialExpressionScalarParameter", name)
    if node is None:
        node = MEL.create_material_expression(material, unreal.MaterialExpressionScalarParameter, x, y)
        node.set_editor_property("parameter_name", name)
        add("created scalar {}".format(name))
    node.set_editor_property("default_value", float(default))
    return node


def ensure_vector(material, name, default, x, y):
    node = find_named(material, "MaterialExpressionVectorParameter", name)
    if node is None:
        node = MEL.create_material_expression(material, unreal.MaterialExpressionVectorParameter, x, y)
        node.set_editor_property("parameter_name", name)
        add("created vector {}".format(name))
    node.set_editor_property("default_value", default)
    return node


def ensure_scene_texture(material, scene_id, x, y):
    node = find_scene_texture(material, scene_id)
    if node is None:
        node = MEL.create_material_expression(material, unreal.MaterialExpressionSceneTexture, x, y)
        node.set_editor_property("scene_texture_id", scene_id)
        add("created SceneTexture {}".format(scene_id))
    return node


def connect(src, src_pin, dst, dst_pin):
    if not MEL.connect_material_expressions(src, src_pin, dst, dst_pin):
        log_failure(
            "Terrain glow connect",
            "build_terrain_glow.connect",
            "Failed to connect {} -> {} pin {}".format(src.get_name() if src else None, dst.get_name() if dst else None, dst_pin),
        )
        return False
    return True


def snapshot_custom(material, custom):
    names = [str(n) for n in MEL.get_material_expression_input_names(custom)]
    sources = list(MEL.get_inputs_for_material_expression(material, custom))
    outputs = [str(n) for n in MEL.get_input_node_output_names_for_material_expression(custom)]
    snap = []
    for index, name in enumerate(names):
        src = sources[index] if index < len(sources) else None
        out_name = outputs[index] if index < len(outputs) else ""
        snap.append((name, src, out_name))
    return snap


def custom_input_names(custom):
    names = []
    for item in custom.get_editor_property("inputs"):
        names.append(str(item.get_editor_property("input_name")))
    return names


def append_custom_input(custom, name):
    names = custom_input_names(custom)
    if name in names:
        return False
    inputs = list(custom.get_editor_property("inputs"))
    item = unreal.CustomInput()
    item.set_editor_property("input_name", name)
    inputs.append(item)
    custom.set_editor_property("inputs", inputs)
    add("appended custom input {}".format(name))
    return True


def restore_snapshot(custom, snap):
    ok = True
    for name, src, out_name in snap:
        if src is None:
            log_failure(
                "Terrain glow reconnect",
                "build_terrain_glow.restore_snapshot",
                "Original pin {} had no source".format(name),
            )
            ok = False
            continue
        if not connect(src, out_name, custom, name):
            ok = False
    return ok


def verify_snapshot(material, custom, snap, extra_pins):
    now = snapshot_custom(material, custom)
    by_name = {name: (src, out_name) for name, src, out_name in now}
    ok = True
    for name, src, out_name in snap:
        if name not in by_name:
            log_failure(
                "Terrain glow verify",
                "build_terrain_glow.verify_snapshot",
                "Original pin {} is missing after the edit".format(name),
            )
            ok = False
            continue
        new_src, new_out = by_name[name]
        if new_src is None:
            log_failure(
                "Terrain glow verify",
                "build_terrain_glow.verify_snapshot",
                "Pin {} is unconnected".format(name),
            )
            ok = False
            continue
        if src is not None and new_src != src:
            log_failure(
                "Terrain glow verify",
                "build_terrain_glow.verify_snapshot",
                "Pin {} source changed from {} to {}".format(name, src.get_name(), new_src.get_name()),
            )
            ok = False
        if str(new_out) != str(out_name):
            log_failure(
                "Terrain glow verify",
                "build_terrain_glow.verify_snapshot",
                "Pin {} output changed from '{}' to '{}'".format(name, out_name, new_out),
            )
            ok = False
    for name in extra_pins:
        if name not in by_name or by_name[name][0] is None:
            log_failure(
                "Terrain glow verify",
                "build_terrain_glow.verify_snapshot",
                "New pin {} is unconnected".format(name),
            )
            ok = False
    for name, src, out_name in now:
        if src is None:
            log_failure(
                "Terrain glow verify",
                "build_terrain_glow.verify_snapshot",
                "Pin {} is unconnected".format(name),
            )
            ok = False
        add("  pin {} src={} out={}".format(name, src.get_name() if src else None, out_name))
    return ok


def ensure_additional_output(custom, name, output_type):
    extras = list(custom.get_editor_property("additional_outputs"))
    for item in extras:
        if str(item.get_editor_property("output_name")) == name:
            item.set_editor_property("output_type", output_type)
            custom.set_editor_property("additional_outputs", extras)
            return
    item = unreal.CustomOutput()
    item.set_editor_property("output_name", name)
    item.set_editor_property("output_type", output_type)
    extras.append(item)
    custom.set_editor_property("additional_outputs", extras)
    add("added additional output {}".format(name))


def find_interpolator_from(material, source_expr, source_out):
    for expr in expressions(material):
        if expr is None or expr.get_class().get_name() != "MaterialExpressionVertexInterpolator":
            continue
        sources = list(MEL.get_inputs_for_material_expression(material, expr))
        outs = [str(n) for n in MEL.get_input_node_output_names_for_material_expression(expr)]
        if sources and sources[0] == source_expr:
            if not source_out or (outs and outs[0] == source_out) or (not outs):
                return expr
    return None


def compile_material(material, path):
    try:
        errors = list(MEL.recompile_material(material))
    except Exception as exc:
        log_failure("Terrain glow compile", "build_terrain_glow.compile_material", "{}: {}".format(path, exc))
        return False
    if errors:
        for err in errors:
            log_failure("Terrain glow compile", "build_terrain_glow.compile_material", "{}: {}".format(path, err))
        return False
    try:
        stats = MEL.get_statistics(material)
        add("{} stats vs={} ps={} samplers={} interp={}".format(
            path,
            stats.get_editor_property("num_vertex_shader_instructions"),
            stats.get_editor_property("num_pixel_shader_instructions"),
            stats.get_editor_property("num_samplers"),
            stats.get_editor_property("num_interpolator_scalars"),
        ))
        if int(stats.get_editor_property("num_pixel_shader_instructions")) <= 0:
            log_failure(
                "Terrain glow compile",
                "build_terrain_glow.compile_material",
                "{} compiled with 0 pixel instructions".format(path),
            )
            return False
    except Exception as exc:
        log_failure("Terrain glow stats", "build_terrain_glow.compile_material", "{}: {}".format(path, exc))
        return False
    return True


def build_glow_material():
    if ASSET.does_asset_exist(GLOW_PATH):
        material = ASSET.load_asset(GLOW_PATH)
        add("loaded existing M_TerrainGlow")
    else:
        factory = unreal.MaterialFactoryNew()
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            GLOW_NAME, GLOW_DIR, unreal.Material, factory
        )
        add("created M_TerrainGlow")
    if material is None:
        log_failure("Terrain glow material", "build_terrain_glow.build_glow_material", "M_TerrainGlow could not be created")
        return False

    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    material.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_BEFORE_DOF)
    try:
        material.set_editor_property("disable_pre_exposure_scale", False)
    except Exception:
        pass

    with open(HLSL_PATH, "r", encoding="utf-8") as handle:
        code = handle.read()

    custom = find_custom(material, "AstrosolTerrainGlow")
    if custom is None:
        custom = MEL.create_material_expression(material, unreal.MaterialExpressionCustom, -200, 0)
        add("created M_TerrainGlow custom")
    custom.set_editor_property("code", code)
    custom.set_editor_property("description", "AstrosolTerrainGlow")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("preamble", GLOW_PREAMBLE)

    uv = find_class(material, "MaterialExpressionScreenPosition")
    if uv is None:
        uv = MEL.create_material_expression(material, unreal.MaterialExpressionScreenPosition, -720, -80)
        add("created ScreenPosition")

    glow_amount = ensure_scalar(material, "GlowAmount", 0.0, -720, 40)
    spread = ensure_scalar(material, "Spread", 0.008, -720, 120)
    threshold = ensure_scalar(material, "Threshold", 1.15, -720, 200)
    aspect = ensure_scalar(material, "Aspect", 1.777, -720, 280)
    flashlight = ensure_scalar(material, "FlashlightOn", 0.0, -720, 360)
    skip = ensure_scalar(material, "FlashlightSkipCm", 4000.0, -720, 440)
    sun = ensure_vector(material, "SunDirection", unreal.LinearColor(0.0, 0.0, 1.0, 0.0), -720, 520)

    scene_color = ensure_scene_texture(material, unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0, -720, 640)
    scene_depth = ensure_scene_texture(material, unreal.SceneTextureId.PPI_SCENE_DEPTH, -720, 720)
    custom_stencil = ensure_scene_texture(material, unreal.SceneTextureId.PPI_CUSTOM_STENCIL, -720, 800)
    world_normal = ensure_scene_texture(material, unreal.SceneTextureId.PPI_WORLD_NORMAL, -720, 880)
    custom_depth = ensure_scene_texture(material, unreal.SceneTextureId.PPI_CUSTOM_DEPTH, -720, 960)

    wanted = [
        ("ViewportUV", uv, "ViewportUV"),
        ("GlowAmount", glow_amount, ""),
        ("Spread", spread, ""),
        ("Threshold", threshold, ""),
        ("Aspect", aspect, ""),
        ("FlashlightOn", flashlight, ""),
        ("FlashlightSkipCm", skip, ""),
        ("SunDirection", sun, "RGB"),
        ("SceneColor", scene_color, "Color"),
        ("SceneDepth", scene_depth, "Color"),
        ("CustomStencil", custom_stencil, "Color"),
        ("WorldNormal", world_normal, "Color"),
        ("CustomDepth", custom_depth, "Color"),
    ]

    before = snapshot_custom(material, custom) if custom_input_names(custom) else []
    for name, _src, _out in wanted:
        append_custom_input(custom, name)

    ok = True
    for name, src, out_name in wanted:
        if src is None:
            log_failure("Terrain glow pin", "build_terrain_glow.build_glow_material", "Missing source for {}".format(name))
            ok = False
            continue
        if not connect(src, out_name, custom, name):
            ok = False

    MEL.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if not save(GLOW_PATH):
        return False

    add("M_TerrainGlow pins after wire:")
    extra = [name for name, _src, _out in wanted]
    # Glow is rebuilt from a known pin list, so verify every wanted pin is connected.
    if not verify_snapshot(material, custom, [], extra):
        ok = False
    add("wired M_TerrainGlow")
    return ok and compile_material(material, GLOW_PATH)


def patch_mote_preamble(preamble):
    text = preamble
    if MOTE_PLACE_NEW not in text:
        if MOTE_PLACE_OLD not in text:
            return None
        text = text.replace(MOTE_PLACE_OLD, MOTE_PLACE_NEW)
    if "OutSunShare = 0.0;" not in text:
        if MOTE_INIT_OLD not in text:
            return None
        text = text.replace(MOTE_INIT_OLD, MOTE_INIT_NEW)
    if "OutSunShare = SunLook;" not in text:
        if MOTE_SUN_OLD not in text:
            return None
        text = text.replace(MOTE_SUN_OLD, MOTE_SUN_NEW)
    return text


def update_fog():
    material = ASSET.load_asset(FOG_PATH)
    if material is None:
        log_failure("Terrain glow fog load", "build_terrain_glow.update_fog", "M_DustFog failed to load")
        return False
    custom = find_custom(material, "AstrosolDustFog")
    if custom is None:
        log_failure("Terrain glow fog custom", "build_terrain_glow.update_fog", "M_DustFog custom node is missing")
        return False

    preamble = str(custom.get_editor_property("preamble") or "")
    if "float3 DustToLinear" not in preamble:
        log_failure("Terrain glow fog preamble", "build_terrain_glow.update_fog", "M_DustFog preamble helpers are missing")
        return False

    code = str(custom.get_editor_property("code") or "")
    if "float3 DustToLinear" in code:
        log_failure(
            "Terrain glow fog code",
            "build_terrain_glow.update_fog",
            "M_DustFog helpers are in code instead of preamble",
        )
        return False
    if FOG_BODY_TAIL_NEW.strip() not in code:
        if FOG_BODY_TAIL_OLD not in code:
            log_failure("Terrain glow fog body", "build_terrain_glow.update_fog", "M_DustFog haze tail was not found")
            return False
        code = code.replace(FOG_BODY_TAIL_OLD, FOG_BODY_TAIL_NEW)
        add("added sunlit haze glow to M_DustFog")
    custom.set_editor_property("code", code)

    fog_glow = ensure_vector(material, "FogGlow", unreal.LinearColor(0.10, 1.0, 0.0, 0.0), -900, 520)
    before = snapshot_custom(material, custom)
    append_custom_input(custom, "FogGlow")
    after_append = snapshot_custom(material, custom)
    lost = False
    before_map = {name: (src, out_name) for name, src, out_name in before}
    for name, src, out_name in after_append:
        if name == "FogGlow":
            continue
        old = before_map.get(name)
        if old is None:
            continue
        if src is None or src != old[0] or str(out_name) != str(old[1]):
            lost = True
            break
    if lost:
        add("FogGlow append lost connections; reconnecting recorded pins")
        if not restore_snapshot(custom, before):
            return False
    if not connect(fog_glow, "RGBA", custom, "FogGlow"):
        return False
    add("M_DustFog pins after edit:")
    if not verify_snapshot(material, custom, before, ["FogGlow"]):
        return False
    if not save(FOG_PATH):
        return False
    return compile_material(material, FOG_PATH)


def update_mote():
    material = ASSET.load_asset(MOTE_PATH)
    if material is None:
        log_failure("Terrain glow mote load", "build_terrain_glow.update_mote", "M_DustMote failed to load")
        return False
    wpo = find_custom(material, "AstrosolDustMoteWPO")
    data = find_custom(material, "AstrosolDustMoteData")
    ps = find_custom(material, "AstrosolDustMotePS")
    if wpo is None or data is None or ps is None:
        log_failure("Terrain glow mote custom", "build_terrain_glow.update_mote", "M_DustMote custom nodes are missing")
        return False

    for custom, label in ((wpo, "WPO"), (data, "Data")):
        preamble = str(custom.get_editor_property("preamble") or "")
        patched = patch_mote_preamble(preamble)
        if patched is None:
            log_failure(
                "Terrain glow mote preamble",
                "build_terrain_glow.update_mote",
                "M_DustMote {} preamble could not keep DustMotePlace".format(label),
            )
            return False
        custom.set_editor_property("preamble", patched)

    wpo.set_editor_property("code", MOTE_WPO)
    data.set_editor_property("code", MOTE_DATA)
    ps.set_editor_property("code", MOTE_PS)
    data.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ensure_additional_output(data, "MoteSun", unreal.CustomMaterialOutputType.CMOT_FLOAT1)

    mote_glow = ensure_vector(material, "MoteGlow", unreal.LinearColor(0.22, 1.0, 0.0, 0.0), -900, 640)

    snaps = {
        "wpo": snapshot_custom(material, wpo),
        "data": snapshot_custom(material, data),
        "ps": snapshot_custom(material, ps),
    }
    append_custom_input(wpo, "MoteGlow")
    append_custom_input(ps, "MoteGlow")
    append_custom_input(ps, "MoteSun")

    def repair_if_lost(custom, before, label):
        after = snapshot_custom(material, custom)
        before_map = {name: (src, out_name) for name, src, out_name in before}
        lost = False
        for name, src, out_name in after:
            old = before_map.get(name)
            if old is None:
                continue
            if src is None or src != old[0] or str(out_name) != str(old[1]):
                lost = True
                break
        if lost:
            add("{} append lost connections; reconnecting recorded pins".format(label))
            return restore_snapshot(custom, before)
        return True

    if not repair_if_lost(wpo, snaps["wpo"], "WPO"):
        return False
    if not repair_if_lost(data, snaps["data"], "Data"):
        return False
    if not repair_if_lost(ps, snaps["ps"], "PS"):
        return False

    if not connect(mote_glow, "RGBA", wpo, "MoteGlow"):
        return False
    if not connect(mote_glow, "RGBA", ps, "MoteGlow"):
        return False

    color_interp = find_interpolator_from(material, data, "")
    if color_interp is None:
        # Original graph uses the unnamed data output.
        for expr in expressions(material):
            if expr is None or expr.get_class().get_name() != "MaterialExpressionVertexInterpolator":
                continue
            sources = list(MEL.get_inputs_for_material_expression(material, expr))
            if sources and sources[0] == data:
                color_interp = expr
                break
    if color_interp is None:
        log_failure("Terrain glow mote interpolator", "build_terrain_glow.update_mote", "MoteData interpolator is missing")
        return False

    sun_interp = None
    for expr in expressions(material):
        if expr is None or expr.get_class().get_name() != "MaterialExpressionVertexInterpolator":
            continue
        if expr == color_interp:
            continue
        sources = list(MEL.get_inputs_for_material_expression(material, expr))
        outs = [str(n) for n in MEL.get_input_node_output_names_for_material_expression(expr)]
        if sources and sources[0] == data and outs and outs[0] == "MoteSun":
            sun_interp = expr
            break
    if sun_interp is None:
        sun_interp = MEL.create_material_expression(material, unreal.MaterialExpressionVertexInterpolator, -200, 240)
        add("created MoteSun interpolator")
    if not connect(data, "MoteSun", sun_interp, "VS"):
        return False
    if not connect(sun_interp, "PS", ps, "MoteSun"):
        return False

    add("M_DustMote WPO pins:")
    if not verify_snapshot(material, wpo, snaps["wpo"], ["MoteGlow"]):
        return False
    add("M_DustMote Data pins:")
    if not verify_snapshot(material, data, snaps["data"], []):
        return False
    add("M_DustMote PS pins:")
    ps_before = [(n, s, o) for n, s, o in snaps["ps"] if n in ("UV0", "MoteData")]
    if not verify_snapshot(material, ps, ps_before, ["MoteGlow", "MoteSun"]):
        return False

    # Original MoteData must still come from the color interpolator PS pin.
    ps_now = {name: (src, out_name) for name, src, out_name in snapshot_custom(material, ps)}
    mote_src, mote_out = ps_now.get("MoteData", (None, ""))
    if mote_src != color_interp or str(mote_out) != "PS":
        log_failure(
            "Terrain glow mote data",
            "build_terrain_glow.update_mote",
            "MoteData is not the original interpolator PS output",
        )
        return False

    if not save(MOTE_PATH):
        return False
    return compile_material(material, MOTE_PATH)


def main():
    ok = False
    try:
        ok = build_glow_material()
        ok = update_fog() and ok
        ok = update_mote() and ok
        add("OK" if ok and not failed else "FAIL")
    except Exception:
        log_failure("Terrain glow build exception", "build_terrain_glow.main", traceback.format_exc())
        add("FAIL exception")
    if failed or not ok:
        raise RuntimeError("terrain glow build failed")


main()
