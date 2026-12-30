"""Import tiled rock maps and build M_MoonRock plus material instances."""
import os
import traceback
from datetime import datetime

import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
LOG_PATH = os.path.join(PROJECT, "temp", "game.log")
RESULT = os.path.join(PROJECT, "temp", "_asset-dump", "rocks", "material", "build_moon_rock.txt")
TEX_DIR = os.path.join(PROJECT, "assets", "art", "terrain", "surface_rocks", "textures")
DEST_TEX = "/Game/Astrosol/Terrain/SurfaceRocks/Textures"
DEST_MAT = "/Game/Astrosol/Terrain/SurfaceRocks/Materials"
MASTER_PATH = "/Game/Astrosol/Materials/Masters/M_MoonRock"
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
lines = []


def add(msg):
    text = str(msg)
    lines.append(text)
    unreal.log(text)


def log_failure(record_name, where, why):
    line = "{} | {} | where={} | why={}".format(
        datetime.now().strftime("%Y.%m.%d-%H.%M.%S"),
        record_name,
        where,
        why,
    )
    os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(line + "\n")
    add(line)


def fail(msg):
    log_failure("Moon rock material build failed", "build_moon_rock", msg)
    raise RuntimeError(msg)


def write_result():
    os.makedirs(os.path.dirname(RESULT), exist_ok=True)
    with open(RESULT, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")


def load(path):
    asset = EAL.load_asset(path)
    if not asset:
        fail("Could not load " + path)
    return asset


def save(path):
    if not EAL.save_asset(path, only_if_is_dirty=False):
        fail("Could not save " + path)


def expr(mat, cls, x, y):
    node = MEL.create_material_expression(mat, cls, x, y)
    if not node:
        fail("Could not create expression " + str(cls))
    return node


def connect(src, src_out, dst, dst_in):
    if not MEL.connect_material_expressions(src, src_out, dst, dst_in):
        fail("Connect failed %s.%s -> %s.%s" % (src.get_name(), src_out, dst.get_name(), dst_in))


def set_prop(obj, names, value):
    last = None
    for name in names:
        try:
            obj.set_editor_property(name, value)
            return name
        except Exception as exc:
            last = exc
    fail("Could not set {} on {}: {}".format(names, obj.get_name() if hasattr(obj, "get_name") else obj, last))


def enum_value(enum_cls, names):
    for name in names:
        if hasattr(enum_cls, name):
            return getattr(enum_cls, name)
    fail("Missing enum {} on {}".format(names, enum_cls))


def mask(mat, src, x, y, r=False, g=False, b=False, a=False):
    node = expr(mat, unreal.MaterialExpressionComponentMask, x, y)
    node.set_editor_property("r", r)
    node.set_editor_property("g", g)
    node.set_editor_property("b", b)
    node.set_editor_property("a", a)
    connect(src, "", node, "")
    return node


def scalar_param(mat, name, value, x, y):
    node = expr(mat, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", float(value))
    return node


def import_texture(src, dest_name, kind):
    if not os.path.isfile(src):
        fail("Missing texture " + src)
    task = unreal.AssetImportTask()
    task.filename = src.replace("\\", "/")
    task.destination_path = DEST_TEX
    task.destination_name = dest_name
    task.automated = True
    task.save = True
    task.replace_existing = True
    TOOLS.import_asset_tasks([task])
    asset = EAL.load_asset(DEST_TEX + "/" + dest_name)
    if asset is None:
        fail("Import produced nothing for " + dest_name)
    if kind == "normal":
        asset.set_editor_property("srgb", False)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    elif kind == "linear":
        asset.set_editor_property("srgb", False)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    else:
        asset.set_editor_property("srgb", True)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    wrap = enum_value(unreal.TextureAddress, ("TA_WRAP", "WRAP"))
    set_prop(asset, ("address_x", "AddressX"), wrap)
    set_prop(asset, ("address_y", "AddressY"), wrap)
    save(DEST_TEX + "/" + dest_name)
    add(
        "texture {} srgb={} comp={} wrap={},{}".format(
            dest_name,
            asset.get_editor_property("srgb"),
            asset.get_editor_property("compression_settings"),
            asset.get_editor_property("address_x"),
            asset.get_editor_property("address_y"),
        )
    )
    return asset


def sample_param(mat, name, texture, sampler, uv, x, y):
    node = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("texture", texture)
    node.set_editor_property("sampler_type", sampler)
    connect(uv, "", node, "UVs")
    return node


def weighted_blend(mat, samples, weights, x, y, output_pin="RGB"):
    muls = []
    for i, sample in enumerate(samples):
        mul = expr(mat, unreal.MaterialExpressionMultiply, x, y + i * 140)
        connect(sample, output_pin, mul, "A")
        connect(weights[i], "", mul, "B")
        muls.append(mul)
    add0 = expr(mat, unreal.MaterialExpressionAdd, x + 180, y)
    connect(muls[0], "", add0, "A")
    connect(muls[1], "", add0, "B")
    add1 = expr(mat, unreal.MaterialExpressionAdd, x + 340, y)
    connect(add0, "", add1, "A")
    connect(muls[2], "", add1, "B")
    return add1


WHITEOUT = r"""
float3 n = normalize(InstN);
float str = saturate(NormalStrength);
float3 tx = NX;
float3 ty = NY;
float3 tz = NZ;
tx.xy *= str;
ty.xy *= str;
tz.xy *= str;
tx.z = sqrt(saturate(1.0 - dot(tx.xy, tx.xy)));
ty.z = sqrt(saturate(1.0 - dot(ty.xy, ty.xy)));
tz.z = sqrt(saturate(1.0 - dot(tz.xy, tz.xy)));
tx = float3(tx.xy + n.zy, abs(tx.z) * n.x);
ty = float3(ty.xy + n.xz, abs(ty.z) * n.y);
tz = float3(tz.xy + n.xy, abs(tz.z) * n.z);
float3 wx = tx.zyx;
float3 wy = ty.xzy;
float3 wz = tz.xyz;
return normalize(wx * Weights.x + wy * Weights.y + wz * Weights.z);
"""


def build_master(defaults):
    folder = "/Game/Astrosol/Materials/Masters"
    if EAL.does_asset_exist(MASTER_PATH):
        mat = load(MASTER_PATH)
        MEL.delete_all_material_expressions(mat)
    else:
        mat = TOOLS.create_asset("M_MoonRock", folder, unreal.Material, unreal.MaterialFactoryNew())
        if not mat:
            fail("Could not create " + MASTER_PATH)

    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("two_sided", False)
    set_prop(mat, ("tangent_space_normal", "bTangentSpaceNormal"), False)
    set_prop(mat, ("used_with_instanced_static_meshes", "bUsedWithInstancedStaticMeshes"), True)
    set_prop(mat, ("used_with_nanite", "bUsedWithNanite"), True)

    local_pos = expr(mat, unreal.MaterialExpressionLocalPosition, -1800, 0)
    origin = enum_value(unreal.LocalPositionOrigin, ("INSTANCE", "Instance"))
    offsets = enum_value(unreal.PositionIncludedOffsets, ("INCLUDE_OFFSETS", "IncludeOffsets"))
    set_prop(local_pos, ("local_origin", "LocalOrigin"), origin)
    set_prop(local_pos, ("included_offsets", "IncludedOffsets"), offsets)

    tile = scalar_param(mat, "TileSize", 130.0, -1800, 160)
    blend_power = scalar_param(mat, "BlendPower", 6.0, -1800, 280)
    nrm_str = scalar_param(mat, "NormalStrength", 1.0, -1800, 400)

    div = expr(mat, unreal.MaterialExpressionDivide, -1560, 40)
    connect(local_pos, "", div, "A")
    connect(tile, "", div, "B")

    # Flip the projection U on negative axes so lighting stays consistent.
    inst_n_ws = expr(mat, unreal.MaterialExpressionVertexNormalWS, -1800, 560)
    to_inst = expr(mat, unreal.MaterialExpressionTransform, -1560, 560)
    src_world = enum_value(
        unreal.MaterialVectorCoordTransformSource,
        ("TRANSFORMSOURCE_WORLD", "WORLD", "World"),
    )
    dst_inst = enum_value(
        unreal.MaterialVectorCoordTransform,
        ("TRANSFORM_INSTANCE", "INSTANCE", "Instance"),
    )
    set_prop(to_inst, ("transform_source_type", "TransformSourceType"), src_world)
    set_prop(to_inst, ("transform_type", "TransformType"), dst_inst)
    connect(inst_n_ws, "", to_inst, "")

    uv_custom = expr(mat, unreal.MaterialExpressionCustom, -1280, 0)
    uv_custom.set_editor_property("description", "MoonRockTriplanarUV")
    uv_custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    uv_custom.set_editor_property(
        "code",
        "float3 s = sign(N);\n"
        "s = float3(s.x == 0 ? 1 : s.x, s.y == 0 ? 1 : s.y, s.z == 0 ? 1 : s.z);\n"
        "return float2(P.y * s.x, P.z);",
    )
    MEL.add_custom_input(uv_custom, "P")
    MEL.add_custom_input(uv_custom, "N")
    connect(div, "", uv_custom, "P")
    connect(to_inst, "", uv_custom, "N")
    # Extra UV outputs.
    extra = []
    try:
        extra = list(uv_custom.get_editor_property("additional_outputs"))
    except Exception:
        extra = []
    add("uv custom additional_outputs before={}".format(len(extra)))
    out_xz = unreal.CustomOutput()
    out_xz.set_editor_property("output_name", "UVXZ")
    out_xz.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    out_xy = unreal.CustomOutput()
    out_xy.set_editor_property("output_name", "UVXY")
    out_xy.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    uv_custom.set_editor_property("additional_outputs", [out_xz, out_xy])
    uv_custom.set_editor_property(
        "code",
        "float3 s = sign(N);\n"
        "s = float3(s.x == 0 ? 1 : s.x, s.y == 0 ? 1 : s.y, s.z == 0 ? 1 : s.z);\n"
        "UVXZ = float2(P.x * s.y, P.z);\n"
        "UVXY = float2(P.x * s.z, P.y);\n"
        "return float2(P.y * s.x, P.z);",
    )

    uv_yz = uv_custom
    uv_xz_mask_name = "UVXZ"
    uv_xy_mask_name = "UVXY"

    absn = expr(mat, unreal.MaterialExpressionAbs, -1280, 420)
    connect(to_inst, "", absn, "")
    powered = expr(mat, unreal.MaterialExpressionPower, -1080, 420)
    connect(absn, "", powered, "Base")
    connect(blend_power, "", powered, "Exp")
    wx = mask(mat, powered, -860, 360, r=True)
    wy = mask(mat, powered, -860, 440, g=True)
    wz = mask(mat, powered, -860, 520, b=True)
    add_xy = expr(mat, unreal.MaterialExpressionAdd, -680, 400)
    connect(wx, "", add_xy, "A")
    connect(wy, "", add_xy, "B")
    add_xyz = expr(mat, unreal.MaterialExpressionAdd, -520, 440)
    connect(add_xy, "", add_xyz, "A")
    connect(wz, "", add_xyz, "B")
    w_x = expr(mat, unreal.MaterialExpressionDivide, -340, 360)
    connect(wx, "", w_x, "A")
    connect(add_xyz, "", w_x, "B")
    w_y = expr(mat, unreal.MaterialExpressionDivide, -340, 440)
    connect(wy, "", w_y, "A")
    connect(add_xyz, "", w_y, "B")
    w_z = expr(mat, unreal.MaterialExpressionDivide, -340, 520)
    connect(wz, "", w_z, "A")
    connect(add_xyz, "", w_z, "B")
    append_xy = expr(mat, unreal.MaterialExpressionAppendVector, -160, 400)
    connect(w_x, "", append_xy, "A")
    connect(w_y, "", append_xy, "B")
    weights = expr(mat, unreal.MaterialExpressionAppendVector, 20, 440)
    connect(append_xy, "", weights, "A")
    connect(w_z, "", weights, "B")

    color_s = []
    nrm_s = []
    rg_s = []
    uv_pins = (
        (uv_yz, ""),
        (uv_custom, uv_xz_mask_name),
        (uv_custom, uv_xy_mask_name),
    )
    for i, (uv_node, uv_out) in enumerate(uv_pins):
        cs = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -80, -40 + i * 180)
        cs.set_editor_property("parameter_name", "BaseColor")
        cs.set_editor_property("texture", defaults["BaseColor"])
        cs.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        if not MEL.connect_material_expressions(uv_node, uv_out, cs, "UVs"):
            fail("UV connect color {}".format(i))
        color_s.append(cs)

        ns = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -80, 560 + i * 180)
        ns.set_editor_property("parameter_name", "Normal")
        ns.set_editor_property("texture", defaults["Normal"])
        ns.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        if not MEL.connect_material_expressions(uv_node, uv_out, ns, "UVs"):
            fail("UV connect normal {}".format(i))
        nrm_s.append(ns)

        rs = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, -80, 1160 + i * 180)
        rs.set_editor_property("parameter_name", "Roughness")
        rs.set_editor_property("texture", defaults["Roughness"])
        rs.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        if not MEL.connect_material_expressions(uv_node, uv_out, rs, "UVs"):
            fail("UV connect rough {}".format(i))
        rg_s.append(rs)

    color = weighted_blend(mat, color_s, (w_x, w_y, w_z), 280, -40, "RGB")
    rough = weighted_blend(mat, rg_s, (w_x, w_y, w_z), 280, 1160, "R")

    whiteout = expr(mat, unreal.MaterialExpressionCustom, 280, 620)
    whiteout.set_editor_property("description", "MoonRockWhiteout")
    whiteout.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    whiteout.set_editor_property("code", WHITEOUT)
    for name in ("NX", "NY", "NZ", "InstN", "Weights", "NormalStrength"):
        MEL.add_custom_input(whiteout, name)
    connect(nrm_s[0], "RGB", whiteout, "NX")
    connect(nrm_s[1], "RGB", whiteout, "NY")
    connect(nrm_s[2], "RGB", whiteout, "NZ")
    connect(to_inst, "", whiteout, "InstN")
    connect(weights, "", whiteout, "Weights")
    connect(nrm_str, "", whiteout, "NormalStrength")

    to_world = expr(mat, unreal.MaterialExpressionTransform, 620, 620)
    src_inst = enum_value(
        unreal.MaterialVectorCoordTransformSource,
        ("TRANSFORMSOURCE_INSTANCE", "INSTANCE", "Instance"),
    )
    dst_world = enum_value(
        unreal.MaterialVectorCoordTransform,
        ("TRANSFORM_WORLD", "WORLD", "World"),
    )
    set_prop(to_world, ("transform_source_type", "TransformSourceType"), src_inst)
    set_prop(to_world, ("transform_type", "TransformType"), dst_world)
    connect(whiteout, "", to_world, "")

    metal = expr(mat, unreal.MaterialExpressionConstant, 620, 820)
    metal.set_editor_property("r", 0.0)

    MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(to_world, "", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)

    MEL.recompile_material(mat)
    errors = []
    if hasattr(MEL, "get_material_error_expressions"):
        try:
            errors = list(MEL.get_material_error_expressions(mat) or [])
        except Exception as exc:
            add("get_material_error_expressions: {}".format(exc))
    if errors:
        fail("Material compile errors: {}".format(errors))
    save(MASTER_PATH)
    add(
        "master opaque={} lit={} two_sided={} tangent={} ism={} nanite={}".format(
            mat.get_editor_property("blend_mode"),
            mat.get_editor_property("shading_model"),
            mat.get_editor_property("two_sided"),
            mat.get_editor_property("tangent_space_normal"),
            mat.get_editor_property("used_with_instanced_static_meshes"),
            mat.get_editor_property("used_with_nanite"),
        )
    )
    return mat


def make_instance(name, parent, textures, tile):
    path = DEST_MAT + "/" + name
    existing = EAL.load_asset(path) if EAL.does_asset_exist(path) else None
    if existing:
        inst = existing
    else:
        factory = unreal.MaterialInstanceConstantFactoryNew()
        inst = TOOLS.create_asset(name, DEST_MAT, unreal.MaterialInstanceConstant, factory)
    if inst is None:
        fail("Could not create " + name)
    MEL.set_material_instance_parent(inst, parent)
    MEL.set_material_instance_texture_parameter_value(inst, "BaseColor", textures["A"])
    MEL.set_material_instance_texture_parameter_value(inst, "Normal", textures["N"])
    MEL.set_material_instance_texture_parameter_value(inst, "Roughness", textures["R"])
    MEL.set_material_instance_scalar_parameter_value(inst, "TileSize", float(tile))
    MEL.set_material_instance_scalar_parameter_value(inst, "BlendPower", 6.0)
    MEL.set_material_instance_scalar_parameter_value(inst, "NormalStrength", 1.0)
    MEL.update_material_instance(inst)
    save(path)
    add(
        "{} parent={} tile={} BaseColor={} Normal={} Roughness={}".format(
            name,
            inst.get_editor_property("parent").get_name(),
            MEL.get_material_instance_scalar_parameter_value(inst, "TileSize"),
            MEL.get_material_instance_texture_parameter_value(inst, "BaseColor").get_name(),
            MEL.get_material_instance_texture_parameter_value(inst, "Normal").get_name(),
            MEL.get_material_instance_texture_parameter_value(inst, "Roughness").get_name(),
        )
    )
    return inst


def main():
    add("enum LocalPositionOrigin {}".format([n for n in dir(unreal.LocalPositionOrigin) if n[0] != "_"]))
    add("enum TransformSource {}".format([n for n in dir(unreal.MaterialVectorCoordTransformSource) if n[0] != "_"]))
    add("enum TransformDest {}".format([n for n in dir(unreal.MaterialVectorCoordTransform) if n[0] != "_"]))
    textures = {"basalt": {}, "breccia": {}}
    for kind in ("basalt", "breccia"):
        textures[kind]["A"] = import_texture(os.path.join(TEX_DIR, "T_MoonRock_{}_A.png".format(kind)), "T_MoonRock_{}_A".format(kind), "color")
        textures[kind]["N"] = import_texture(os.path.join(TEX_DIR, "T_MoonRock_{}_N.png".format(kind)), "T_MoonRock_{}_N".format(kind), "normal")
        textures[kind]["R"] = import_texture(os.path.join(TEX_DIR, "T_MoonRock_{}_R.png".format(kind)), "T_MoonRock_{}_R".format(kind), "linear")
    defaults = {
        "BaseColor": textures["basalt"]["A"],
        "Normal": textures["basalt"]["N"],
        "Roughness": textures["basalt"]["R"],
    }
    master = build_master(defaults)
    make_instance("MI_MoonRockBasalt", master, textures["basalt"], 130.0)
    make_instance("MI_MoonRockBreccia", master, textures["breccia"], 130.0)
    make_instance("MI_MoonRockBasaltBoulder", master, textures["basalt"], 500.0)
    make_instance("MI_MoonRockBrecciaBoulder", master, textures["breccia"], 500.0)
    add("build moon rock done")


if __name__ == "__main__":
    try:
        main()
    except Exception:
        add(traceback.format_exc())
        log_failure("Moon rock material build failed", "build_moon_rock.main", traceback.format_exc().splitlines()[-1])
        write_result()
        raise
    write_result()
