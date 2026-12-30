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


# UVs: X face uses (y, z), Y face uses (x, z), Z face uses (x, y).
WHITEOUT = r"""
float3 n = normalize(InstN);
float2 ax = NX.xy * NormalStrength;
float2 ay = NY.xy * NormalStrength;
float2 az = NZ.xy * NormalStrength;
float3 wx = float3(n.x, ax + n.yz);
float3 wy = float3(ay.x + n.x, n.y, ay.y + n.z);
float3 wz = float3(az + n.xy, n.z);
return normalize(wx * Weights.x + wy * Weights.y + wz * Weights.z);
"""

WEIGHTS = r"""
float3 w = pow(abs(normalize(InstN)), BlendPower);
return w / max(w.x + w.y + w.z, 1e-5);
"""


def custom(mat, desc, code, inputs, x, y):
    node = expr(mat, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("description", desc)
    node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    node.set_editor_property("code", code)
    for name, _ in inputs:
        MEL.add_custom_input(node, name)
    for name, src in inputs:
        connect(src, "", node, name)
    return node


def xform(mat, src, a, b, x, y):
    node = expr(mat, unreal.MaterialExpressionTransform, x, y)
    node.set_editor_property("transform_source_type", getattr(unreal.MaterialVectorCoordTransformSource, "TRANSFORMSOURCE_" + a))
    node.set_editor_property("transform_type", getattr(unreal.MaterialVectorCoordTransform, "TRANSFORM_" + b))
    connect(src, "", node, "")
    return node


def build_master(defaults):
    mat = load(MASTER_PATH)
    for _ in range(5):
        MEL.delete_all_material_expressions(mat)
        if not MEL.get_material_expressions(mat):
            break
    mat.set_editor_property("tangent_space_normal", False)
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("used_with_nanite", True)

    pos = expr(mat, unreal.MaterialExpressionLocalPosition, -1800, 0)
    pos.set_editor_property("local_origin", unreal.LocalPositionOrigin.INSTANCE)
    tile = scalar_param(mat, "TileSize", 130.0, -1800, 160)
    power = scalar_param(mat, "BlendPower", 6.0, -1800, 280)
    strength = scalar_param(mat, "NormalStrength", 1.0, -1800, 400)
    div = expr(mat, unreal.MaterialExpressionDivide, -1560, 40)
    connect(pos, "", div, "A")
    connect(tile, "", div, "B")
    uvs = [mask(mat, div, -1300, 0, g=True, b=True), mask(mat, div, -1300, 100, r=True, b=True), mask(mat, div, -1300, 200, r=True, g=True)]

    nws = expr(mat, unreal.MaterialExpressionVertexNormalWS, -1800, 560)
    ninst = xform(mat, nws, "WORLD", "INSTANCE", -1560, 560)
    w = custom(mat, "MoonRockWeights", WEIGHTS, [("InstN", ninst), ("BlendPower", power)], -1300, 560)
    ws = [mask(mat, w, -1050, 500, r=True), mask(mat, w, -1050, 580, g=True), mask(mat, w, -1050, 660, b=True)]

    S = unreal.MaterialSamplerType
    col = [sample_param(mat, "BaseColor", defaults["BaseColor"], S.SAMPLERTYPE_COLOR, uvs[i], -800, i * 200) for i in range(3)]
    nrm = [sample_param(mat, "Normal", defaults["Normal"], S.SAMPLERTYPE_NORMAL, uvs[i], -800, 700 + i * 200) for i in range(3)]
    rgh = [sample_param(mat, "Roughness", defaults["Roughness"], S.SAMPLERTYPE_MASKS, uvs[i], -800, 1400 + i * 200) for i in range(3)]
    color = weighted_blend(mat, col, ws, -400, 0, "RGB")
    rough = weighted_blend(mat, rgh, ws, -400, 1400, "R")
    blend = custom(mat, "MoonRockNormals", WHITEOUT, [("NX", nrm[0]), ("NY", nrm[1]), ("NZ", nrm[2]), ("InstN", ninst), ("Weights", w), ("NormalStrength", strength)], -300, 800)
    world = xform(mat, blend, "INSTANCE", "WORLD", 0, 800)
    metal = expr(mat, unreal.MaterialExpressionConstant, 0, 1000)
    metal.set_editor_property("r", 0.0)
    for node, prop in ((color, "MP_BASE_COLOR"), (world, "MP_NORMAL"), (rough, "MP_ROUGHNESS"), (metal, "MP_METALLIC")):
        if not MEL.connect_material_property(node, "", getattr(unreal.MaterialProperty, prop)):
            fail("connect " + prop)
    res = MEL.recompile_material(mat)
    add("recompile result {}".format(res))
    add("stats {}".format(MEL.get_statistics(mat)))
    save(MASTER_PATH)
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
        textures[kind]["A"] = load(DEST_TEX + "/T_MoonRock_{}_A".format(kind))
        textures[kind]["N"] = load(DEST_TEX + "/T_MoonRock_{}_N".format(kind))
        textures[kind]["R"] = load(DEST_TEX + "/T_MoonRock_{}_R".format(kind))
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

exec(open(os.path.join(PROJECT, 'temp', '_asset-dump', 'unreal', 'import_clean_boulders.py')).read())

