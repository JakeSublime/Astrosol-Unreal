"""Import Astrosol art into /Game/Astrosol and build the Unreal materials.

Content layout:
  /Game/Astrosol/Materials/Masters
  /Game/Astrosol/Equipment/Suit
  /Game/Astrosol/Equipment/MatterConverter
  /Game/Astrosol/Items/<Group>/<Item>
  /Game/Astrosol/Terrain/<Block>
  /Game/Astrosol/Sky
  /Game/Astrosol/UI/Icons
"""
import os
import traceback
from datetime import datetime

import unreal

PROJECT_DIR = unreal.Paths.project_dir()
LOG_PATH = os.path.join(PROJECT_DIR, "temp", "game.log")
RESULT_PATH = os.path.join(PROJECT_DIR, "temp", "art_import_result.txt")
ART = os.path.join(PROJECT_DIR, "assets", "art")
RAW = os.path.join(ART, "_raw")
HELMET_TEX = os.path.join(PROJECT_DIR, "temp", "_asset-dump", "helmet", "raw", "textures")

ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDITOR_ASSET = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary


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


def ensure_dir(path):
    if not EDITOR_ASSET.does_directory_exist(path):
        EDITOR_ASSET.make_directory(path)


def asset_path(folder, name):
    return "{}/{}".format(folder, name)


def load_asset(path):
    if EDITOR_ASSET.does_asset_exist(path):
        return EDITOR_ASSET.load_asset(path)
    return None


def import_file(src, dest_folder, dest_name):
    if not os.path.isfile(src):
        log_failure("Art import missing file", dest_name, src)
        return None
    ensure_dir(dest_folder)
    task = unreal.AssetImportTask()
    task.filename = src
    task.destination_path = dest_folder
    task.destination_name = dest_name
    task.automated = True
    task.save = True
    task.replace_existing = True
    ASSET_TOOLS.import_asset_tasks([task])
    imported = list(task.imported_object_paths)
    if not imported:
        log_failure("Art import produced nothing", dest_name, src)
        return None
    return imported[0]


def configure_texture(asset, kind):
    if asset is None:
        return
    if kind == "normal":
        asset.set_editor_property("srgb", False)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    elif kind == "linear":
        asset.set_editor_property("srgb", False)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    elif kind == "ui":
        asset.set_editor_property("srgb", True)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        asset.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
    elif kind == "sky":
        asset.set_editor_property("srgb", True)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    else:
        asset.set_editor_property("srgb", True)
        asset.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    EDITOR_ASSET.save_asset(asset.get_path_name())


def import_texture(src, dest_folder, dest_name, kind):
    path = import_file(src, dest_folder, dest_name)
    asset = load_asset(path) if path else None
    if asset is None:
        asset = load_asset(asset_path(dest_folder, dest_name))
    configure_texture(asset, kind)
    return asset


def create_material(folder, name):
    ensure_dir(folder)
    path = asset_path(folder, name)
    existing = load_asset(path)
    if existing:
        return existing
    factory = unreal.MaterialFactoryNew()
    material = ASSET_TOOLS.create_asset(name, folder, unreal.Material, factory)
    if material is None:
        log_failure("Art material create failed", name, folder)
    return material


def create_instance(folder, name, parent):
    ensure_dir(folder)
    path = asset_path(folder, name)
    existing = load_asset(path)
    if existing:
        instance = existing
    else:
        factory = unreal.MaterialInstanceConstantFactoryNew()
        instance = ASSET_TOOLS.create_asset(name, folder, unreal.MaterialInstanceConstant, factory)
    if instance is None:
        log_failure("Art material instance create failed", name, folder)
        return None
    MEL.set_material_instance_parent(instance, parent)
    return instance


def connect_property(expr, output, prop):
    MEL.connect_material_property(expr, output, prop)


def make_opaque_master():
    folder = "/Game/Astrosol/Materials/Masters"
    mat = create_material(folder, "M_OpaquePBR")
    if mat is None:
        return None
    MEL.delete_all_material_expressions(mat)
    base = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -480, -160)
    base.set_editor_property("parameter_name", "BaseColor")
    normal = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -480, 40)
    normal.set_editor_property("parameter_name", "Normal")
    normal.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    rough = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -480, 240)
    rough.set_editor_property("parameter_name", "Roughness")
    rough.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    metal = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -480, 420)
    metal.set_editor_property("parameter_name", "Metallic")
    metal.set_editor_property("default_value", 0.0)
    connect_property(base, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    connect_property(normal, "RGB", unreal.MaterialProperty.MP_NORMAL)
    connect_property(rough, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    connect_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    MEL.recompile_material(mat)
    EDITOR_ASSET.save_asset(mat.get_path_name())
    return mat


def make_glass_master():
    folder = "/Game/Astrosol/Materials/Masters"
    mat = create_material(folder, "M_Glass")
    if mat is None:
        return None
    MEL.delete_all_material_expressions(mat)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("two_sided", True)
    base = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -480, -160)
    base.set_editor_property("parameter_name", "BaseColor")
    normal = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -480, 40)
    normal.set_editor_property("parameter_name", "Normal")
    normal.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    rough = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -480, 240)
    rough.set_editor_property("parameter_name", "Roughness")
    rough.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    opacity = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -480, 420)
    opacity.set_editor_property("parameter_name", "Opacity")
    opacity.set_editor_property("default_value", 0.18)
    connect_property(base, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    connect_property(normal, "RGB", unreal.MaterialProperty.MP_NORMAL)
    connect_property(rough, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    connect_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    EDITOR_ASSET.save_asset(mat.get_path_name())
    return mat


def make_unlit_master():
    folder = "/Game/Astrosol/Materials/Masters"
    mat = create_material(folder, "M_UnlitSky")
    if mat is None:
        return None
    MEL.delete_all_material_expressions(mat)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    tex = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -420, 0)
    tex.set_editor_property("parameter_name", "SkyTexture")
    connect_property(tex, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    connect_property(tex, "A", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(mat)
    EDITOR_ASSET.save_asset(mat.get_path_name())
    return mat


def make_terrain_master():
    folder = "/Game/Astrosol/Materials/Masters"
    mat = create_material(folder, "M_MoonTerrain")
    if mat is None:
        return None
    MEL.delete_all_material_expressions(mat)

    def mask(r, g, b, x, y):
        node = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x, y)
        node.set_editor_property("r", r)
        node.set_editor_property("g", g)
        node.set_editor_property("b", b)
        node.set_editor_property("a", False)
        return node

    def sample(name, sampler_type, texture, x, y):
        node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, x, y)
        node.set_editor_property("parameter_name", name)
        if sampler_type is not None:
            node.set_editor_property("sampler_type", sampler_type)
        if texture is not None:
            node.set_editor_property("texture", texture)
        return node

    world = MEL.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1400, 0)
    tile = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -1400, 180)
    tile.set_editor_property("parameter_name", "TileSize")
    tile.set_editor_property("default_value", 400.0)
    scaled = MEL.create_material_expression(mat, unreal.MaterialExpressionDivide, -1180, 40)
    MEL.connect_material_expressions(world, "", scaled, "A")
    MEL.connect_material_expressions(tile, "", scaled, "B")
    uv_xy = mask(True, True, False, -980, -80)
    uv_xz = mask(True, False, True, -980, 40)
    uv_yz = mask(False, True, True, -980, 160)
    MEL.connect_material_expressions(scaled, "", uv_xy, "")
    MEL.connect_material_expressions(scaled, "", uv_xz, "")
    MEL.connect_material_expressions(scaled, "", uv_yz, "")

    normal_ws = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexNormalWS, -1400, 360)
    abs_n = MEL.create_material_expression(mat, unreal.MaterialExpressionAbs, -1180, 360)
    MEL.connect_material_expressions(normal_ws, "", abs_n, "")
    nx = mask(True, False, False, -980, 300)
    ny = mask(False, True, False, -980, 380)
    nz = mask(False, False, True, -980, 460)
    MEL.connect_material_expressions(abs_n, "", nx, "")
    MEL.connect_material_expressions(abs_n, "", ny, "")
    MEL.connect_material_expressions(abs_n, "", nz, "")
    nxy = MEL.create_material_expression(mat, unreal.MaterialExpressionAdd, -780, 320)
    nsum = MEL.create_material_expression(mat, unreal.MaterialExpressionAdd, -620, 360)
    MEL.connect_material_expressions(nx, "", nxy, "A")
    MEL.connect_material_expressions(ny, "", nxy, "B")
    MEL.connect_material_expressions(nxy, "", nsum, "A")
    MEL.connect_material_expressions(nz, "", nsum, "B")
    wx = MEL.create_material_expression(mat, unreal.MaterialExpressionDivide, -440, 300)
    wy = MEL.create_material_expression(mat, unreal.MaterialExpressionDivide, -440, 380)
    wz = MEL.create_material_expression(mat, unreal.MaterialExpressionDivide, -440, 460)
    MEL.connect_material_expressions(nx, "", wx, "A")
    MEL.connect_material_expressions(nsum, "", wx, "B")
    MEL.connect_material_expressions(ny, "", wy, "A")
    MEL.connect_material_expressions(nsum, "", wy, "B")
    MEL.connect_material_expressions(nz, "", wz, "A")
    MEL.connect_material_expressions(nsum, "", wz, "B")

    albedo = EDITOR_ASSET.load_asset("/Game/Astrosol/Terrain/Regolith/Textures/T_regolith_A")
    normal_tex = EDITOR_ASSET.load_asset("/Game/Astrosol/Terrain/Regolith/Textures/T_regolith_N")
    rough_tex = EDITOR_ASSET.load_asset("/Game/Astrosol/Terrain/Regolith/Textures/T_regolith_R")

    def triplanar(param_name, sampler_type, texture, y0, output_pin):
        sx = sample(param_name, sampler_type, texture, -240, y0)
        sy = sample(param_name, sampler_type, texture, -240, y0 + 140)
        sz = sample(param_name, sampler_type, texture, -240, y0 + 280)
        MEL.connect_material_expressions(uv_yz, "", sx, "UVs")
        MEL.connect_material_expressions(uv_xz, "", sy, "UVs")
        MEL.connect_material_expressions(uv_xy, "", sz, "UVs")
        mx = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, 40, y0)
        my = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, 40, y0 + 140)
        mz = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, 40, y0 + 280)
        MEL.connect_material_expressions(sx, output_pin, mx, "A")
        MEL.connect_material_expressions(wx, "", mx, "B")
        MEL.connect_material_expressions(sy, output_pin, my, "A")
        MEL.connect_material_expressions(wy, "", my, "B")
        MEL.connect_material_expressions(sz, output_pin, mz, "A")
        MEL.connect_material_expressions(wz, "", mz, "B")
        axy = MEL.create_material_expression(mat, unreal.MaterialExpressionAdd, 240, y0 + 70)
        asum = MEL.create_material_expression(mat, unreal.MaterialExpressionAdd, 400, y0 + 140)
        MEL.connect_material_expressions(mx, "", axy, "A")
        MEL.connect_material_expressions(my, "", axy, "B")
        MEL.connect_material_expressions(axy, "", asum, "A")
        MEL.connect_material_expressions(mz, "", asum, "B")
        return asum

    base = triplanar("BaseColor", None, albedo, -520, "RGB")
    normal = triplanar("Normal", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, normal_tex, 40, "RGB")
    rough = triplanar("Roughness", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, rough_tex, 600, "R")
    vertex = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexColor, 400, -80)
    tinted = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, 620, -200)
    MEL.connect_material_expressions(base, "", tinted, "A")
    MEL.connect_material_expressions(vertex, "", tinted, "B")
    connect_property(tinted, "", unreal.MaterialProperty.MP_BASE_COLOR)
    connect_property(normal, "", unreal.MaterialProperty.MP_NORMAL)
    connect_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    EDITOR_ASSET.save_asset(mat.get_path_name())
    return mat


def set_instance_texture(instance, name, texture):
    if instance is None or texture is None:
        return
    MEL.set_material_instance_texture_parameter_value(instance, name, texture)


def set_instance_scalar(instance, name, value):
    if instance is None:
        return
    MEL.set_material_instance_scalar_parameter_value(instance, name, value)


def save_instance(instance):
    if instance:
        EDITOR_ASSET.save_asset(instance.get_path_name())


def import_pbr_set(src_folder, dest_folder, stem, albedo, normal, rough):
    textures = {}
    if albedo:
        textures["albedo"] = import_texture(os.path.join(src_folder, albedo), dest_folder, "T_" + stem + "_A", "color")
    if normal:
        textures["normal"] = import_texture(os.path.join(src_folder, normal), dest_folder, "T_" + stem + "_N", "normal")
    if rough:
        textures["rough"] = import_texture(os.path.join(src_folder, rough), dest_folder, "T_" + stem + "_R", "linear")
    return textures


def make_opaque_instance(folder, name, parent, textures, metallic):
    instance = create_instance(folder, name, parent)
    set_instance_texture(instance, "BaseColor", textures.get("albedo"))
    set_instance_texture(instance, "Normal", textures.get("normal"))
    set_instance_texture(instance, "Roughness", textures.get("rough"))
    set_instance_scalar(instance, "Metallic", metallic)
    save_instance(instance)
    return instance


def import_mesh(src, dest_folder, dest_name):
    path = import_file(src, dest_folder, dest_name)
    asset = load_asset(path) if path else None
    if asset is None:
        asset = load_asset(asset_path(dest_folder, dest_name))
    return asset


def assign_mesh_materials(mesh, mapping):
    if mesh is None:
        return
    try:
        if isinstance(mesh, unreal.SkeletalMesh):
            materials = mesh.get_editor_property("materials")
            changed = False
            for slot in materials:
                slot_name = str(slot.get_editor_property("material_slot_name"))
                if slot_name in mapping and mapping[slot_name] is not None:
                    slot.set_editor_property("material_interface", mapping[slot_name])
                    changed = True
            if changed:
                mesh.set_editor_property("materials", materials)
                EDITOR_ASSET.save_asset(mesh.get_path_name())
        elif isinstance(mesh, unreal.StaticMesh):
            count = mesh.get_num_sections(0) if hasattr(mesh, "get_num_sections") else 0
            static_mats = mesh.get_editor_property("static_materials")
            for index, slot in enumerate(static_mats):
                slot_name = str(slot.get_editor_property("material_slot_name"))
                chosen = mapping.get(slot_name)
                if chosen is None and index < len(mapping):
                    chosen = list(mapping.values())[min(index, len(mapping) - 1)]
                if chosen is not None:
                    mesh.set_material(index, chosen)
            EDITOR_ASSET.save_asset(mesh.get_path_name())
    except Exception as exc:
        log_failure("Art mesh material assign failed", mesh.get_name(), str(exc))


ITEMS = (
    ("Supplies", "Water", "water", os.path.join(ART, "items", "supplies", "water", "water.glb"), os.path.join(ART, "items", "supplies", "water", "water_item.png"), os.path.join(RAW, "items", "water", "textures"), (
        ("WaterShell", "water_shell_albedo.png", "water_shell_normal.png", "water_shell_rough.png", 0.35),
    )),
    ("Supplies", "MedKit", "med_kit", os.path.join(ART, "items", "supplies", "med_kit", "med_kit.glb"), os.path.join(ART, "items", "supplies", "med_kit", "med_kit_item.png"), os.path.join(RAW, "items", "med_kit", "textures"), (
        ("MedCloth", "med_cloth_albedo.png", "med_cloth_normal.png", "med_cloth_rough.png", 0.0),
        ("MedTrim", "med_trim_albedo.png", "med_trim_normal.png", "med_trim_rough.png", 0.0),
        ("MedCross", "med_cross_albedo.png", "med_cross_normal.png", "med_cross_rough.png", 0.0),
    )),
    ("Supplies", "EmergencyRation", "emergency_ration", os.path.join(ART, "items", "supplies", "emergency_ration", "emergency_ration.glb"), os.path.join(ART, "items", "supplies", "emergency_ration", "emergency_ration_item.png"), os.path.join(RAW, "items", "emergency_ration", "textures"), (
        ("RationFoil", "ration_foil_albedo.png", "ration_foil_normal.png", "ration_foil_rough.png", 0.15),
        ("RationCrimp", "ration_crimp_albedo.png", "ration_crimp_normal.png", "ration_crimp_rough.png", 0.15),
    )),
    ("Supplies", "Electrolyte", "electrolyte", os.path.join(ART, "items", "supplies", "electrolyte", "electrolyte.glb"), os.path.join(ART, "items", "supplies", "electrolyte", "electrolyte_item.png"), os.path.join(RAW, "items", "electrolyte", "textures"), (
        ("ElectrolyteCap", "elec_cap_albedo.png", "elec_cap_normal.png", "elec_cap_rough.png", 0.2),
    )),
    ("Rechargers", "Oxygen", "oxygen", os.path.join(ART, "items", "rechargers", "oxygen", "oxygen.glb"), os.path.join(ART, "items", "rechargers", "oxygen", "oxygen_item.png"), os.path.join(RAW, "items", "oxygen", "textures"), (
        ("OxygenBody", "Oxygen_alu_albedo.png", "Oxygen_alu_normal.png", "Oxygen_alu_rough.png", 0.7),
        ("OxygenValve", "Oxygen_chrome_albedo.png", "Oxygen_chrome_normal.png", "Oxygen_chrome_rough.png", 0.9),
        ("OxygenShoulder", "Oxygen_shoulder_albedo.png", "Oxygen_shoulder_normal.png", "Oxygen_shoulder_rough.png", 0.2),
    )),
    ("Rechargers", "Hydrogen", "hydrogen", os.path.join(ART, "items", "rechargers", "hydrogen", "hydrogen.glb"), os.path.join(ART, "items", "rechargers", "hydrogen", "hydrogen_item.png"), os.path.join(RAW, "items", "hydrogen", "textures"), (
        ("HydrogenBody", "Hydrogen_alu_albedo.png", "Hydrogen_alu_normal.png", "Hydrogen_alu_rough.png", 0.7),
        ("HydrogenValve", "Hydrogen_chrome_albedo.png", "Hydrogen_chrome_normal.png", "Hydrogen_chrome_rough.png", 0.9),
        ("HydrogenShoulder", "Hydrogen_shoulder_albedo.png", "Hydrogen_shoulder_normal.png", "Hydrogen_shoulder_rough.png", 0.2),
    )),
    ("Rechargers", "BasicSuitRecharger", "basic_suit_recharger", os.path.join(ART, "items", "rechargers", "basic_suit_recharger", "basic_suit_recharger.glb"), os.path.join(ART, "items", "rechargers", "basic_suit_recharger", "basic_suit_recharger_item.png"), os.path.join(RAW, "items", "basic_suit_recharger", "textures"), (
        ("RechargeShell", "recharge_shell_albedo.png", "recharge_shell_normal.png", "recharge_shell_rough.png", 0.2),
        ("RechargePanel", "recharge_panel_albedo.png", "recharge_panel_normal.png", "recharge_panel_rough.png", 0.1),
        ("RechargeMetal", "recharge_metal_albedo.png", "recharge_metal_normal.png", "recharge_metal_rough.png", 0.8),
    )),
    ("Rechargers", "SuitRepairKit", "suit_repair_kit", os.path.join(ART, "items", "rechargers", "suit_repair_kit", "suit_repair_kit.glb"), os.path.join(ART, "items", "rechargers", "suit_repair_kit", "suit_repair_kit_item.png"), os.path.join(RAW, "items", "suit_repair_kit", "textures"), (
        ("KitRed", "kit_red_albedo.png", "kit_red_normal.png", "kit_red_rough.png", 0.04),
        ("KitBlack", "kit_black_albedo.png", "kit_black_normal.png", "kit_black_rough.png", 0.06),
        ("KitMetal", "kit_metal_albedo.png", "kit_metal_normal.png", "kit_metal_rough.png", 1.0),
    )),
    ("Sands", "RegolithSand", "regolith_sand", os.path.join(ART, "items", "sands", "regolith_sand", "regolith_sand.glb"), os.path.join(ART, "items", "sands", "regolith_sand", "regolith_sand_item.png"), os.path.join(RAW, "items", "regolith_sand", "textures"), (
        ("regolith_sandTin", "regolith_sand_tin_albedo.png", "regolith_sand_tin_normal.png", "regolith_sand_tin_rough.png", 0.6),
        ("regolith_sandLid", "regolith_sand_lid_albedo.png", "regolith_sand_lid_normal.png", "regolith_sand_lid_rough.png", 0.5),
        ("regolith_sandSand", "regolith_sand_sand_albedo.png", "regolith_sand_sand_normal.png", "regolith_sand_sand_rough.png", 0.0),
    )),
    ("Sands", "BasaltSand", "basalt_sand", os.path.join(ART, "items", "sands", "basalt_sand", "basalt_sand.glb"), os.path.join(ART, "items", "sands", "basalt_sand", "basalt_sand_item.png"), os.path.join(RAW, "items", "basalt_sand", "textures"), (
        ("basalt_sandTin", "basalt_sand_tin_albedo.png", "basalt_sand_tin_normal.png", "basalt_sand_tin_rough.png", 0.6),
        ("basalt_sandLid", "basalt_sand_lid_albedo.png", "basalt_sand_lid_normal.png", "basalt_sand_lid_rough.png", 0.5),
        ("basalt_sandSand", "basalt_sand_sand_albedo.png", "basalt_sand_sand_normal.png", "basalt_sand_sand_rough.png", 0.0),
    )),
    ("Ingots", "IronIngot", "iron_ingot", os.path.join(ART, "items", "ingots", "iron_ingot", "iron_ingot.glb"), os.path.join(ART, "items", "ingots", "iron_ingot", "iron_ingot_item.png"), os.path.join(RAW, "items", "iron_ingot", "textures"), (
        ("iron_ingot", "iron_ingot_albedo.png", "iron_ingot_normal.png", "iron_ingot_rough.png", 1.0),
    )),
    ("Ingots", "CopperIngot", "copper_ingot", os.path.join(ART, "items", "ingots", "copper_ingot", "copper_ingot.glb"), os.path.join(ART, "items", "ingots", "copper_ingot", "copper_ingot_item.png"), os.path.join(RAW, "items", "copper_ingot", "textures"), (
        ("copper_ingot", "copper_ingot_albedo.png", "copper_ingot_normal.png", "copper_ingot_rough.png", 1.0),
    )),
    ("Ingots", "AluminumIngot", "aluminum_ingot", os.path.join(ART, "items", "ingots", "aluminum_ingot", "aluminum_ingot.glb"), os.path.join(ART, "items", "ingots", "aluminum_ingot", "aluminum_ingot_item.png"), os.path.join(RAW, "items", "aluminum_ingot", "textures"), (
        ("aluminum_ingot", "aluminum_ingot_albedo.png", "aluminum_ingot_normal.png", "aluminum_ingot_rough.png", 1.0),
    )),
)


def tin_item(group, item_name, stem, folder, fill_metal=0.0):
    return (
        group,
        item_name,
        stem,
        os.path.join(ART, "items", folder, stem, stem + ".glb"),
        os.path.join(ART, "items", folder, stem, stem + "_item.png"),
        os.path.join(RAW, "items", stem, "textures"),
        (
            (stem + "Tin", stem + "_tin_albedo.png", stem + "_tin_normal.png", stem + "_tin_rough.png", 0.6),
            (stem + "Lid", stem + "_lid_albedo.png", stem + "_lid_normal.png", stem + "_lid_rough.png", 0.5),
            (stem + "Sand", stem + "_sand_albedo.png", stem + "_sand_normal.png", stem + "_sand_rough.png", fill_metal),
        ),
    )


def tray_item(item_name, stem, chunk_metal):
    return (
        "Metals",
        item_name,
        stem,
        os.path.join(ART, "items", "metals", stem, stem + ".glb"),
        os.path.join(ART, "items", "metals", stem, stem + "_item.png"),
        os.path.join(RAW, "items", stem, "textures"),
        (
            (stem + "Tin", stem + "_tin_albedo.png", stem + "_tin_normal.png", stem + "_tin_rough.png", 0.6),
            (stem + "Chunk", stem + "_chunk_albedo.png", stem + "_chunk_normal.png", stem + "_chunk_rough.png", chunk_metal),
        ),
    )


ITEMS = ITEMS + (
    tin_item("Sands", "SilicaSand", "silica_sand", "sands"),
    tin_item("Sands", "BrecciaSand", "breccia_sand", "sands"),
    tin_item("Sands", "NoriteSand", "norite_sand", "sands"),
    tin_item("Sands", "PyroxeniteSand", "pyroxenite_sand", "sands"),
    tin_item("Sands", "PeridotiteSand", "peridotite_sand", "sands"),
    tin_item("Sands", "GabbroSand", "gabbro_sand", "sands"),
    tin_item("Powders", "Sulfur", "sulfur", "powders"),
    tin_item("Powders", "NickelPowder", "nickel_powder", "powders", 0.85),
    tin_item("Powders", "ThoriumOxide", "thorium_oxide", "powders"),
    tin_item("Powders", "RareEarthConcentrate", "rare_earth_concentrate", "powders"),
    tin_item("Powders", "NeodymiumOxide", "neodymium_oxide", "powders"),
    tin_item("Powders", "MagnesiumPowder", "magnesium_powder", "powders", 0.7),
    tin_item("Powders", "DiamondGrit", "diamond_grit", "powders"),
    tin_item("Powders", "UraniumOxide", "uranium_oxide", "powders"),
    tin_item("Powders", "TungstenPowder", "tungsten_powder", "powders", 0.8),
    tin_item("Powders", "GraphitePowder", "graphite_powder", "powders"),
    tin_item("Powders", "LithiumCarbonate", "lithium_carbonate", "powders"),
    tray_item("TitaniumSponge", "titanium_sponge", 0.78),
    tray_item("Ferrochrome", "ferrochrome", 0.92),
    (
        "Metals",
        "Sodium",
        "sodium",
        os.path.join(ART, "items", "metals", "sodium", "sodium.glb"),
        os.path.join(ART, "items", "metals", "sodium", "sodium_item.png"),
        os.path.join(RAW, "items", "sodium", "textures"),
        (
            ("SodiumMetal", "sodium_metal_albedo.png", "sodium_metal_normal.png", "sodium_metal_rough.png", 1.0),
            ("SodiumCap", "sodium_cap_albedo.png", "sodium_cap_normal.png", "sodium_cap_rough.png", 0.55),
        ),
    ),
    (
        "Ingots",
        "GoldIngot",
        "gold_ingot",
        os.path.join(ART, "items", "ingots", "gold_ingot", "gold_ingot.glb"),
        os.path.join(ART, "items", "ingots", "gold_ingot", "gold_ingot_item.png"),
        os.path.join(RAW, "items", "gold_ingot", "textures"),
        (("gold_ingot", "gold_ingot_albedo.png", "gold_ingot_normal.png", "gold_ingot_rough.png", 1.0),),
    ),
)

TERRAIN = (
    "regolith", "basalt", "gabbro", "peridotite", "bedrock", "ice",
    "breccia", "dark_basalt", "norite", "pyroxenite", "hot_peridotite",
    "native_iron", "native_copper", "native_gold", "taenite", "cristobalite",
    "anorthite", "ilmenite", "zircon", "diamond", "troilite", "chromite",
    "thorite", "merrillite", "olivine", "wolframite", "graphite",
)


def import_suit(opaque, glass):
    folder = "/Game/Astrosol/Equipment/Suit"
    tex_folder = folder + "/Textures"
    mat_folder = folder + "/Materials"
    mesh_folder = folder + "/Meshes"
    suit_raw = os.path.join(RAW, "suit")
    mapping = {}
    sets = (
        ("SuitHard", "suit_shell", 0.04, opaque),
        ("SuitSoft", "suit_fabric", 0.0, opaque),
        ("SuitMetal", "suit_metal", 0.85, opaque),
        ("SuitRubber", "suit_rubber", 0.0, opaque),
    )
    for slot, stem, metallic, parent in sets:
        textures = import_pbr_set(
            suit_raw, tex_folder, stem,
            stem + "_albedo.png", stem + "_normal.png", stem + "_rough.png",
        )
        mapping[slot] = make_opaque_instance(mat_folder, "MI_" + stem, parent, textures, metallic)
    glass_tex = import_pbr_set(
        HELMET_TEX, tex_folder, "VisorGlass",
        "glass_albedo.png", "glass_normal.png", "glass_rough.png",
    )
    glass_mi = create_instance(mat_folder, "MI_VisorGlass", glass)
    set_instance_texture(glass_mi, "BaseColor", glass_tex.get("albedo"))
    set_instance_texture(glass_mi, "Normal", glass_tex.get("normal"))
    set_instance_texture(glass_mi, "Roughness", glass_tex.get("rough"))
    set_instance_scalar(glass_mi, "Opacity", 0.16)
    save_instance(glass_mi)
    mapping["VisorGlass"] = glass_mi
    shade = import_texture(os.path.join(HELMET_TEX, "shade_albedo.png"), tex_folder, "T_VisorShade_A", "color")
    shade_mi = create_instance(mat_folder, "MI_VisorShade", glass)
    set_instance_texture(shade_mi, "BaseColor", shade)
    set_instance_scalar(shade_mi, "Opacity", 0.58)
    save_instance(shade_mi)
    mapping["VisorShade"] = shade_mi
    ring = import_pbr_set(
        HELMET_TEX, tex_folder, "HelmetRing",
        "ring_flow_albedo.png", "ring_flow_normal.png", "ring_flow_rough.png",
    )
    mapping["HelmetRing"] = make_opaque_instance(mat_folder, "MI_HelmetRing", opaque, ring, 0.18)
    mesh = import_mesh(
        os.path.join(ART, "equipment", "suit", "suit_with_helmet_rig.glb"),
        mesh_folder,
        "SK_Suit",
    )
    assign_mesh_materials(mesh, mapping)
    import_texture(os.path.join(ART, "equipment", "suit", "suit_item.png"), "/Game/Astrosol/UI/Icons", "T_Icon_Suit", "ui")


def import_converter(opaque):
    folder = "/Game/Astrosol/Equipment/MatterConverter"
    tex_folder = folder + "/Textures"
    mat_folder = folder + "/Materials"
    mesh_folder = folder + "/Meshes"
    src = os.path.join(RAW, "matter converter", "textures")
    mapping = {}
    sets = (
        ("Housing", "housing", 0.18),
        ("BodyMetal", "body_metal", 0.78),
        ("DarkMetal", "dark_metal", 0.55),
        ("Grip", "grip", 0.0),
    )
    for slot, stem, metallic in sets:
        textures = import_pbr_set(
            src, tex_folder, stem,
            stem + "_albedo.png", stem + "_normal.png", stem + "_rough.png",
        )
        mapping[slot] = make_opaque_instance(mat_folder, "MI_" + stem, opaque, textures, metallic)
    mesh = import_mesh(
        os.path.join(ART, "equipment", "matter converter", "matter_converter.glb"),
        mesh_folder,
        "SM_MatterConverter",
    )
    assign_mesh_materials(mesh, mapping)
    import_texture(
        os.path.join(ART, "equipment", "matter converter", "matter_converter_item.png"),
        "/Game/Astrosol/UI/Icons",
        "T_Icon_MatterConverter",
        "ui",
    )


def list_static_meshes(folder):
    meshes = []
    if not EDITOR_ASSET.does_directory_exist(folder):
        return meshes
    for path in EDITOR_ASSET.list_assets(folder, True, False):
        asset = load_asset(path)
        if isinstance(asset, unreal.StaticMesh):
            meshes.append(asset)
    return meshes


def make_glass_instance(folder, name, glass, opacity):
    instance = create_instance(folder, name, glass)
    set_instance_scalar(instance, "Opacity", opacity)
    save_instance(instance)
    return instance


def make_plain_instance(folder, name, opaque, metallic):
    instance = create_instance(folder, name, opaque)
    set_instance_scalar(instance, "Metallic", metallic)
    save_instance(instance)
    return instance


def choose_item_material(slot_name, mapping, folder, opaque, glass):
    if slot_name in mapping and mapping[slot_name] is not None:
        return mapping[slot_name]
    lower = slot_name.lower()
    for key, value in mapping.items():
        if key.lower() == lower:
            return value
    if any(hint in lower for hint in ("glass", "liquid", "oil", "window")):
        opacity = 0.28 if ("oil" in lower or "liquid" in lower) else 0.16
        mapping[slot_name] = make_glass_instance(folder + "/Materials", "MI_" + slot_name, glass, opacity)
        return mapping[slot_name]
    if any(hint in lower for hint in ("gasket", "seal", "stamp")):
        metallic = 0.85 if "stamp" in lower else 0.08
        mapping[slot_name] = make_plain_instance(folder + "/Materials", "MI_" + slot_name, opaque, metallic)
        return mapping[slot_name]
    return None


def import_items(opaque, glass):
    for group, item_name, stem, glb, icon, tex_src, mats in ITEMS:
        folder = "/Game/Astrosol/Items/{}/{}".format(group, item_name)
        mapping = {}
        for slot, albedo, normal, rough, metallic in mats:
            textures = import_pbr_set(tex_src, folder + "/Textures", slot, albedo, normal, rough)
            mapping[slot] = make_opaque_instance(folder + "/Materials", "MI_" + slot, opaque, textures, metallic)
        import_mesh(glb, folder + "/Meshes", "SM_" + item_name)
        meshes = list_static_meshes(folder + "/Meshes")
        if not meshes:
            log_failure("Art item mesh missing after import", item_name, glb)
        for mesh in meshes:
            static_mats = mesh.get_editor_property("static_materials")
            for index, slot in enumerate(static_mats):
                slot_name = str(slot.get_editor_property("material_slot_name"))
                chosen = choose_item_material(slot_name, mapping, folder, opaque, glass)
                if chosen is not None:
                    mesh.set_material(index, chosen)
            EDITOR_ASSET.save_asset(mesh.get_path_name())
        import_texture(icon, "/Game/Astrosol/UI/Icons", "T_Icon_" + item_name, "ui")
        if stem == "emergency_ration":
            import_texture(os.path.join(tex_src, "ration_emblem.png"), folder + "/Textures", "T_RationEmblem_A", "color")


def import_terrain(terrain_master):
    for name in TERRAIN:
        folder = "/Game/Astrosol/Terrain/" + "".join(part.capitalize() for part in name.split("_"))
        src = os.path.join(ART, "voxels", name)
        textures = {
            "albedo": import_texture(os.path.join(src, name + ".png"), folder + "/Textures", "T_" + name + "_A", "color"),
            "normal": import_texture(os.path.join(src, name + "_normal.png"), folder + "/Textures", "T_" + name + "_N", "normal"),
            "rough": import_texture(os.path.join(src, name + "_roughness.png"), folder + "/Textures", "T_" + name + "_R", "linear"),
        }
        instance = create_instance(folder + "/Materials", "MI_" + name, terrain_master)
        set_instance_texture(instance, "BaseColor", textures["albedo"])
        set_instance_texture(instance, "Normal", textures["normal"])
        set_instance_texture(instance, "Roughness", textures["rough"])
        set_instance_scalar(instance, "TileSize", 400.0)
        save_instance(instance)


def import_sky(unlit):
    folder = "/Game/Astrosol/Sky"
    pairs = (
        ("T_Starfield", os.path.join(ART, "skybox", "starry sky", "starfield.png"), "MI_Starfield"),
        ("T_SunSurface", os.path.join(ART, "skybox", "sun", "sun_surface.png"), "MI_SunSurface"),
        ("T_SunCorona", os.path.join(ART, "skybox", "sun", "sun_corona.png"), "MI_SunCorona"),
        ("T_GasGiant", os.path.join(ART, "skybox", "gas giant", "gas_giant_2.png"), "MI_GasGiant"),
        ("T_GasGiantRings", os.path.join(ART, "skybox", "gas giant", "gas_giant_rings.png"), "MI_GasGiantRings"),
    )
    giant_master = load_asset("/Game/Astrosol/Materials/Masters/M_GasGiant")
    for tex_name, src, mi_name in pairs:
        texture = import_texture(src, folder + "/Textures", tex_name, "sky")
        parent = giant_master if mi_name == "MI_GasGiant" and giant_master is not None else unlit
        instance = create_instance(folder + "/Materials", mi_name, parent)
        set_instance_texture(instance, "SkyTexture", texture)
        save_instance(instance)


def main():
    notes = []
    try:
        for path in (
            "/Game/Astrosol",
            "/Game/Astrosol/Materials/Masters",
            "/Game/Astrosol/Equipment",
            "/Game/Astrosol/Items",
            "/Game/Astrosol/Terrain",
            "/Game/Astrosol/Sky",
            "/Game/Astrosol/UI/Icons",
        ):
            ensure_dir(path)
        opaque = make_opaque_master()
        glass = make_glass_master()
        unlit = make_unlit_master()
        terrain = make_terrain_master()
        if not all((opaque, glass, unlit, terrain)):
            raise RuntimeError("master material create failed")
        import_suit(opaque, glass)
        import_converter(opaque)
        import_items(opaque, glass)
        import_terrain(terrain)
        import_sky(unlit)
        EDITOR_ASSET.save_directory("/Game/Astrosol")
        notes.append("OK")
        notes.append("root=/Game/Astrosol")
        notes.append("masters=M_OpaquePBR,M_Glass,M_UnlitSky,M_MoonTerrain")
    except Exception:
        why = traceback.format_exc()
        log_failure("Art import exception", "import_astrosol_art.main", why)
        notes.append("FAIL")
        notes.append(why)
    write_result("\n".join(notes) + "\n")


if __name__ == "__main__":
    main()
