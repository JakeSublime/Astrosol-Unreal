import unreal

LOG_PATH = r"L:\GitHub Projects\Astrosol Unreal Main\temp\build_moon_blend.log"
MEL = unreal.MaterialEditingLibrary
ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()

BLEND_MAT_PATH = "/Game/Astrosol/Materials/Masters/M_MoonLayersBlend"
TEMPLATES_PATH = "/Game/Astrosol/Terrain/MCT_MoonLayers"
COLLECTION_PATH = "/Game/Astrosol/Terrain/MC_MoonLayers"
OLD_COLLECTION_PATH = "/Game/Astrosol/Terrain/MC_MoonLayers_Basic"
MAP_PATH = "/Game/Maps/MoonWorld"
MAX_BLENDS = 4

LAYER_PATHS = [
    "/Game/Astrosol/Terrain/Regolith/Materials/MI_regolith",
    "/Game/Astrosol/Terrain/Ice/Materials/MI_ice",
    "/Game/Astrosol/Terrain/Bedrock/Materials/MI_bedrock",
    "/Game/Astrosol/Terrain/Breccia/Materials/MI_breccia",
    "/Game/Astrosol/Terrain/Basalt/Materials/MI_basalt",
    "/Game/Astrosol/Terrain/DarkBasalt/Materials/MI_dark_basalt",
    "/Game/Astrosol/Terrain/Gabbro/Materials/MI_gabbro",
    "/Game/Astrosol/Terrain/Norite/Materials/MI_norite",
    "/Game/Astrosol/Terrain/Pyroxenite/Materials/MI_pyroxenite",
    "/Game/Astrosol/Terrain/Peridotite/Materials/MI_peridotite",
    "/Game/Astrosol/Terrain/HotPeridotite/Materials/MI_hot_peridotite",
    "/Game/Astrosol/Terrain/Cristobalite/Materials/MI_cristobalite",
    "/Game/Astrosol/Terrain/NativeIron/Materials/MI_native_iron",
    "/Game/Astrosol/Terrain/NativeCopper/Materials/MI_native_copper",
    "/Game/Astrosol/Terrain/Anorthite/Materials/MI_anorthite",
    "/Game/Astrosol/Terrain/Troilite/Materials/MI_troilite",
    "/Game/Astrosol/Terrain/Ilmenite/Materials/MI_ilmenite",
    "/Game/Astrosol/Terrain/Taenite/Materials/MI_taenite",
    "/Game/Astrosol/Terrain/Chromite/Materials/MI_chromite",
    "/Game/Astrosol/Terrain/Thorite/Materials/MI_thorite",
    "/Game/Astrosol/Terrain/Merrillite/Materials/MI_merrillite",
    "/Game/Astrosol/Terrain/Olivine/Materials/MI_olivine",
    "/Game/Astrosol/Terrain/Diamond/Materials/MI_diamond",
    "/Game/Astrosol/Terrain/Zircon/Materials/MI_zircon",
    "/Game/Astrosol/Terrain/Wolframite/Materials/MI_wolframite",
]


def log(msg):
    unreal.log(str(msg))
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


def fail(msg):
    log("FAIL: " + msg)
    raise RuntimeError(msg)


def load(path):
    asset = unreal.EditorAssetLibrary.load_asset(path)
    if not asset:
        fail("Could not load " + path)
    return asset


def save(path):
    if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
        fail("Could not save " + path)


def create_asset(name, folder, cls, factory):
    path = folder + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    asset = ASSET_TOOLS.create_asset(name, folder, cls, factory)
    if not asset:
        fail("Could not create " + path)
    return asset


def expr(mat, cls, x, y):
    node = MEL.create_material_expression(mat, cls, x, y)
    if not node:
        fail("Could not create expression " + str(cls))
    return node


def connect(src, src_out, dst, dst_in):
    if not MEL.connect_material_expressions(src, src_out, dst, dst_in):
        fail("Connect failed %s.%s -> %s.%s" % (src.get_name(), src_out, dst.get_name(), dst_in))


def mask(mat, src, x, y, r=False, g=False, b=False, a=False):
    node = expr(mat, unreal.MaterialExpressionComponentMask, x, y)
    node.set_editor_property("r", r)
    node.set_editor_property("g", g)
    node.set_editor_property("b", b)
    node.set_editor_property("a", a)
    connect(src, "", node, "")
    return node


def triplanar_layer(mat, prefix, uv_xy, uv_xz, uv_yz, w_x, w_y, w_z, defaults, x0, y0):
    def sample(param_suffix, default_tex, y):
        samples = []
        for i, uv in enumerate((uv_yz, uv_xz, uv_xy)):
            node = expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, x0, y + i * 180)
            node.set_editor_property("parameter_name", prefix + param_suffix)
            node.set_editor_property("texture", default_tex)
            connect(uv, "", node, "UVs")
            samples.append(node)
        muls = []
        weights = (w_x, w_y, w_z)
        for i, sample_node in enumerate(samples):
            mul = expr(mat, unreal.MaterialExpressionMultiply, x0 + 280, y + i * 180)
            connect(sample_node, "RGB", mul, "A")
            connect(weights[i], "", mul, "B")
            muls.append(mul)
        add0 = expr(mat, unreal.MaterialExpressionAdd, x0 + 520, y)
        connect(muls[0], "", add0, "A")
        connect(muls[1], "", add0, "B")
        add1 = expr(mat, unreal.MaterialExpressionAdd, x0 + 700, y)
        connect(add0, "", add1, "A")
        connect(muls[2], "", add1, "B")
        return add1

    color = sample("BaseColor", defaults["BaseColor"], y0)
    normal = sample("Normal", defaults["Normal"], y0 + 560)
    rough = sample("Roughness", defaults["Roughness"], y0 + 1120)
    return color, normal, rough


def lerp_node(mat, a, b, alpha, alpha_out, x, y):
    node = expr(mat, unreal.MaterialExpressionLinearInterpolate, x, y)
    connect(a, "", node, "A")
    connect(b, "", node, "B")
    connect(alpha, alpha_out, node, "Alpha")
    return node


def static_switch(mat, name, true_node, false_node, x, y):
    node = expr(mat, unreal.MaterialExpressionStaticSwitchParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", False)
    connect(true_node, "", node, "True")
    connect(false_node, "", node, "False")
    return node


def copy_mine_holes(src_mat, dst_mat):
    src_exprs = MEL.get_material_expressions(src_mat)
    custom_src = None
    for node in src_exprs:
        if node.get_class().get_name() == "MaterialExpressionCustom":
            custom_src = node
            break
    if not custom_src:
        fail("M_MoonTerrain has no mine-hole custom node")

    world = expr(dst_mat, unreal.MaterialExpressionWorldPosition, -400, 2200)
    skip = expr(dst_mat, unreal.MaterialExpressionScalarParameter, -400, 2360)
    skip.set_editor_property("parameter_name", "MineHoleSkipClip")
    skip.set_editor_property("default_value", 0.0)
    pdo = expr(dst_mat, unreal.MaterialExpressionScalarParameter, -400, 2480)
    pdo.set_editor_property("parameter_name", "MineHolePixelDepthOffset")
    pdo.set_editor_property("default_value", 0.0)

    collection = None
    src_count = None
    holes = []
    for node in src_exprs:
        if node.get_class().get_name() != "MaterialExpressionCollectionParameter":
            continue
        pname = str(node.get_editor_property("parameter_name"))
        if collection is None:
            collection = node.get_editor_property("collection")
        if pname == "MineHoleCount":
            src_count = node
        elif pname.startswith("MineHole"):
            holes.append(pname)
    if collection is None or src_count is None:
        fail("M_MoonTerrain mine-hole collection parameters are missing")

    count = expr(dst_mat, unreal.MaterialExpressionCollectionParameter, -400, 2600)
    count.set_editor_property("collection", collection)
    count.set_editor_property("parameter_name", "MineHoleCount")

    custom = expr(dst_mat, unreal.MaterialExpressionCustom, 0, 2300)
    custom.set_editor_property("code", custom_src.get_editor_property("code"))
    custom.set_editor_property("description", "AstrosolMineHoleClip")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)

    src_inputs = []
    try:
        src_inputs = list(custom_src.get_editor_property("inputs"))
    except Exception:
        src_inputs = []
    input_names = []
    for item in src_inputs:
        try:
            input_names.append(str(item.get_editor_property("input_name")))
        except Exception:
            pass
    if len(input_names) != 11:
        input_names = ["WorldPos", "SkipClip", "Count"] + ["Hole%d" % i for i in range(8)]
    log("Mine hole custom inputs: %s" % input_names)

    sources = [world, skip, count]
    for i in range(8):
        hole = expr(dst_mat, unreal.MaterialExpressionCollectionParameter, -400, 2740 + i * 80)
        hole.set_editor_property("collection", collection)
        hole.set_editor_property("parameter_name", "MineHole%d" % i)
        sources.append(hole)

    for name in input_names:
        MEL.add_custom_input(custom, name)

    for i, src in enumerate(sources):
        connect(src, "", custom, input_names[i])

    MEL.connect_material_property(custom, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    MEL.connect_material_property(pdo, "", unreal.MaterialProperty.MP_PIXEL_DEPTH_OFFSET)


def build_blend_material():
    src = load("/Game/Astrosol/Materials/Masters/M_MoonTerrain")
    mat = create_asset(
        "M_MoonLayersBlend",
        "/Game/Astrosol/Materials/Masters",
        unreal.Material,
        unreal.MaterialFactoryNew(),
    )
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    try:
        mat.set_editor_property("two_sided", src.get_editor_property("two_sided"))
    except Exception:
        pass

    defaults = {
        "BaseColor": load("/Game/Astrosol/Terrain/Regolith/Textures/T_regolith_A"),
        "Normal": load("/Game/Astrosol/Terrain/Regolith/Textures/T_regolith_N"),
        "Roughness": load("/Game/Astrosol/Terrain/Regolith/Textures/T_regolith_R"),
    }

    world = expr(mat, unreal.MaterialExpressionWorldPosition, -1800, 0)
    tile = expr(mat, unreal.MaterialExpressionScalarParameter, -1800, 160)
    tile.set_editor_property("parameter_name", "VOXELPARAM_0:TileSize")
    tile.set_editor_property("default_value", 400.0)
    div = expr(mat, unreal.MaterialExpressionDivide, -1560, 40)
    connect(world, "", div, "A")
    connect(tile, "", div, "B")
    uv_xy = mask(mat, div, -1320, -80, r=True, g=True)
    uv_xz = mask(mat, div, -1320, 40, r=True, b=True)
    uv_yz = mask(mat, div, -1320, 160, g=True, b=True)

    nrm = expr(mat, unreal.MaterialExpressionVertexNormalWS, -1800, 360)
    absn = expr(mat, unreal.MaterialExpressionAbs, -1560, 360)
    connect(nrm, "", absn, "")
    nx = mask(mat, absn, -1320, 300, r=True)
    ny = mask(mat, absn, -1320, 400, g=True)
    nz = mask(mat, absn, -1320, 500, b=True)
    add_xy = expr(mat, unreal.MaterialExpressionAdd, -1080, 340)
    connect(nx, "", add_xy, "A")
    connect(ny, "", add_xy, "B")
    add_xyz = expr(mat, unreal.MaterialExpressionAdd, -900, 380)
    connect(add_xy, "", add_xyz, "A")
    connect(nz, "", add_xyz, "B")
    w_x = expr(mat, unreal.MaterialExpressionDivide, -700, 300)
    connect(nx, "", w_x, "A")
    connect(add_xyz, "", w_x, "B")
    w_y = expr(mat, unreal.MaterialExpressionDivide, -700, 400)
    connect(ny, "", w_y, "A")
    connect(add_xyz, "", w_y, "B")
    w_z = expr(mat, unreal.MaterialExpressionDivide, -700, 500)
    connect(nz, "", w_z, "A")
    connect(add_xyz, "", w_z, "B")

    layers = []
    for i in range(MAX_BLENDS):
        layers.append(
            triplanar_layer(
                mat,
                "VOXELPARAM_%d:" % i,
                uv_xy,
                uv_xz,
                uv_yz,
                w_x,
                w_y,
                w_z,
                defaults,
                -400,
                i * 1700,
            )
        )

    blend_fn = load("/Voxel/MaterialHelpers/Voxel_GetMultiIndexBlends")
    outputs = MEL.get_material_function_outputs(blend_fn)
    output_names = []
    for item in outputs:
        name = None
        for key in ("output_name", "name"):
            try:
                name = item.get_editor_property(key)
                if name:
                    break
            except Exception:
                pass
        output_names.append(str(name) if name else str(item))
    log("Voxel_GetMultiIndexBlends outputs: %s" % output_names)
    call = MEL.create_material_function_call(mat, blend_fn, 900, -200)
    if not call:
        fail("Could not place Voxel_GetMultiIndexBlends")

    blend_pins = []
    for name in ("Blend0", "Blend1", "Blend2", "Blend3"):
        blend_pins.append(name)

    color = layers[0][0]
    normal = layers[0][1]
    rough = layers[0][2]
    switches = ["Num Blends > 1", "Num Blends > 2", "Num Blends > 3"]
    for i in range(1, MAX_BLENDS):
        color_lerp = lerp_node(mat, color, layers[i][0], call, blend_pins[i - 1], 1200, i * 220)
        normal_lerp = lerp_node(mat, normal, layers[i][1], call, blend_pins[i - 1], 1200, 900 + i * 220)
        rough_lerp = lerp_node(mat, rough, layers[i][2], call, blend_pins[i - 1], 1200, 1800 + i * 220)
        # Always mix. Voxel Free in this UE5.9 build does not see the Num Blends switches,
        # so a switch would leave joins on the strongest index.
        color = color_lerp
        normal = normal_lerp
        rough = rough_lerp

    MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(normal, "", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    copy_mine_holes(src, mat)
    try:
        MEL.recompile_material(mat)
        errors = MEL.get_material_error_expressions(mat) if hasattr(MEL, "get_material_error_expressions") else []
        if errors:
            fail("Blend material compile errors: %s" % errors)
    except Exception as exc:
        log("Material compile skipped or failed: %s" % exc)
    save(BLEND_MAT_PATH)
    log("Saved " + BLEND_MAT_PATH)
    return mat


def make_template_instance(parent, index, folder):
    name = "MI_MoonLayersBlend_%dx" % index
    factory = unreal.MaterialInstanceConstantFactoryNew()
    mi = create_asset(name, folder, unreal.MaterialInstanceConstant, factory)
    MEL.set_material_instance_parent(mi, parent)
    for blend_n, switch_name in enumerate(
        ["Num Blends > 1", "Num Blends > 2", "Num Blends > 3", "Num Blends > 4", "Num Blends > 5"],
        start=2,
    ):
        MEL.set_material_instance_static_switch_parameter_value(mi, switch_name, index >= blend_n)
    MEL.update_material_instance(mi)
    save(folder + "/" + name)
    return mi


def build_templates(blend_mat):
    templates = create_asset(
        "MCT_MoonLayers",
        "/Game/Astrosol/Terrain",
        unreal.VoxelInstancedMaterialCollectionTemplates,
        unreal.VoxelInstancedMaterialCollectionTemplatesFactory(),
    )
    templates.set_editor_property("template", blend_mat)
    switches = MEL.get_static_switch_parameter_names(blend_mat)
    log("blend static switches=%s" % [str(n) for n in switches])
    for name in ("template1x", "template2x", "template3x", "template4x"):
        generated = templates.get_editor_property(name)
        log("%s=%s" % (name, generated.get_path_name() if generated else None))
        if not generated:
            fail("Generated blend template %s is missing" % name)
    save(TEMPLATES_PATH)
    log("Saved " + TEMPLATES_PATH)
    return templates


def build_collection(templates):
    old = load(COLLECTION_PATH)
    log("Old collection class=%s" % old.get_class().get_name())
    if old.get_class().get_name() == "VoxelBasicMaterialCollection":
        if unreal.EditorAssetLibrary.does_asset_exist(OLD_COLLECTION_PATH):
            unreal.EditorAssetLibrary.delete_asset(OLD_COLLECTION_PATH)
        if not unreal.EditorAssetLibrary.rename_asset(COLLECTION_PATH, OLD_COLLECTION_PATH):
            fail("Could not rename old MC_MoonLayers")

    collection = create_asset(
        "MC_MoonLayers",
        "/Game/Astrosol/Terrain",
        unreal.VoxelInstancedMaterialCollection,
        unreal.VoxelInstancedMaterialCollectionFactory(),
    )
    collection.set_editor_property("max_materials_to_blend_at_once", MAX_BLENDS)
    collection.set_editor_property("templates", templates)
    collection.set_editor_property("parameters_prefix", "VOXELPARAM_")
    layers = []
    for index, path in enumerate(LAYER_PATHS):
        layer = unreal.VoxelInstancedMaterialCollectionLayer()
        layer.set_editor_property("layer_index", index)
        layer.set_editor_property("layer_material_instance", load(path))
        layers.append(layer)
        log("layer %d %s" % (index, path))
    collection.set_editor_property("layers", layers)
    save(COLLECTION_PATH)
    log("Saved instanced " + COLLECTION_PATH)
    return collection


def rebind_moonworld(collection):
    unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    voxel = None
    for actor in actors:
        if actor.get_class().get_name() == "VoxelWorld":
            voxel = actor
            break
    if not voxel:
        fail("MoonWorld has no VoxelWorld")
    current = voxel.get_editor_property("material_collection")
    log("MoonWorld collection before rebind=%s class=%s" % (
        current.get_path_name() if current else None,
        current.get_class().get_name() if current else None,
    ))
    voxel.set_editor_property("material_collection", collection)
    after = voxel.get_editor_property("material_collection")
    log("MoonWorld collection after rebind=%s class=%s" % (
        after.get_path_name() if after else None,
        after.get_class().get_name() if after else None,
    ))
    if not after or after.get_class().get_name() != "VoxelInstancedMaterialCollection":
        fail("MoonWorld did not take the instanced moon collection")
    if not unreal.EditorLoadingAndSavingUtils.save_current_level():
        # Fallback used by some editor builds.
        if not unreal.EditorAssetLibrary.save_asset(MAP_PATH, only_if_is_dirty=False):
            fail("Could not save MoonWorld after collection rebind")
    log("Saved MoonWorld collection rebind")


open(LOG_PATH, "w", encoding="utf-8").write("build start\n")
blend = build_blend_material()
templates = build_templates(blend)
collection = build_collection(templates)
rebind_moonworld(collection)
log("build done")
