"""Import the drop pod into /Game/Astrosol/Vehicles/DropPod."""
import os, json, traceback
from datetime import datetime
import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
WORK = os.path.join(PROJECT, "temp", "_asset-dump", "droppod")
ART = os.path.join(PROJECT, "temp", "art_extras", "unused_art", "vehicles", "drop_pod")
DEST = "/Game/Astrosol/Vehicles/DropPod"
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
MP = unreal.MaterialProperty
ST = unreal.MaterialSamplerType
OUT = []
TUNE = json.load(open(os.path.join(WORK, "tune.json")))


def add(*a): OUT.append(" ".join(str(x) for x in a))


def fail(what, why):
    line = "{} | {} | where=import_pod | why={}".format(datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), what, why)
    with open(os.path.join(PROJECT, "temp", "game.log"), "a", encoding="utf-8") as f: f.write(line + "\n")
    OUT.append(line)


def imp(src, folder, name):
    t = unreal.AssetImportTask()
    t.filename = src.replace("\\", "/"); t.destination_path = folder; t.destination_name = name
    t.automated = True; t.save = True; t.replace_existing = True
    TOOLS.import_asset_tasks([t])
    paths = list(t.imported_object_paths)
    if not paths: raise RuntimeError("import produced nothing for " + src)
    return paths


def texture(name):
    path = DEST + "/Textures/" + name
    if TUNE.get("skip_import") and EAL.does_asset_exist(path): return EAL.load_asset(path)
    imp(os.path.join(ART, "textures", name + ".png"), DEST + "/Textures", name)
    a = EAL.load_asset(path)
    C = unreal.TextureCompressionSettings
    if name.endswith("_N"):
        a.set_editor_property("srgb", False); a.set_editor_property("compression_settings", C.TC_NORMALMAP)
        a.set_editor_property("flip_green_channel", True)
    elif name.endswith("_ORM") or name.endswith("_M"):
        a.set_editor_property("srgb", False); a.set_editor_property("compression_settings", C.TC_MASKS)
    else:
        a.set_editor_property("srgb", True); a.set_editor_property("compression_settings", C.TC_DEFAULT)
    EAL.save_asset(path, False)
    return a


def material(name):
    path = DEST + "/Materials/" + name
    if EAL.does_asset_exist(path):
        m = EAL.load_asset(path)
        for _ in range(5):
            MEL.delete_all_material_expressions(m)
            if not MEL.get_material_expressions(m): break
        return m
    return TOOLS.create_asset(name, DEST + "/Materials", unreal.Material, unreal.MaterialFactoryNew())


def E(m, cls, x=-600, y=0, **kw):
    n = MEL.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), x, y)
    for k, v in kw.items(): n.set_editor_property(k, v)
    return n


def C(a, ao, b, bi):
    if not MEL.connect_material_expressions(a, ao, b, bi): raise RuntimeError("connect failed {} -> {}".format(a.get_name(), bi))


def P(a, ao, prop):
    if not MEL.connect_material_property(a, ao, getattr(MP, "MP_" + prop)): raise RuntimeError("connect failed " + prop)


def S(m, name, v, y=0): return E(m, "ScalarParameter", -900, y, parameter_name=name, default_value=float(v))


def mul(m, a, ao, b, bo="", y=0):
    n = E(m, "Multiply", -300, y); C(a, ao, n, "A"); C(b, bo, n, "B"); return n


def tex(m, name, t, st, y=0):
    return E(m, "TextureSampleParameter2D", -900, y, parameter_name=name, texture=t, sampler_type=st)


def custom(m, desc, code, inputs, out="CMOT_FLOAT1"):
    n = E(m, "Custom", -400, 0, description=desc, output_type=getattr(unreal.CustomMaterialOutputType, out), code=code)
    for k, _ in inputs: MEL.add_custom_input(n, k)
    for k, src in inputs: C(src, "", n, k)
    return n


def done(m):
    r = MEL.recompile_material(m)
    add("compiled", m.get_name(), r)
    if r: fail("Drop pod material compile errors", "{}: {}".format(m.get_name(), r))
    EAL.save_asset(m.get_path_name(), False)
    return m


def instance(name, parent, texs={}, scalars={}):
    path = DEST + "/Materials/" + name
    i = EAL.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(name, DEST + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(i, parent)
    for k, v in texs.items(): MEL.set_material_instance_texture_parameter_value(i, k, v)
    for k, v in scalars.items(): MEL.set_material_instance_scalar_parameter_value(i, k, float(v))
    MEL.update_material_instance(i); EAL.save_asset(path, False)
    return i


def translucent(m, mode):
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("translucency_lighting_mode", getattr(unreal.TranslucencyLightingMode, mode))


SMOKE = r"""
float id = floor(UV.x * 0.5 + 0.01);
float u = UV.x - id * 2.0;
float v = 1.0 - UV.y;
float t = T * Speed;
float ph = id * 0.618;
float sway = sin(v * 5.0 - t * 1.3 + id) * 0.10 * v;
float x = (u - 0.5 - sway) * 2.0;
float2 a = float2(u * 0.45 + ph, v * 0.9 - t * 0.22);
float2 b = float2(u * 0.8 - ph * 1.7 + t * 0.03, v * 1.5 - t * 0.35);
float n1 = Texture2DSample(Noise, NoiseSampler, a).r;
float n2 = Texture2DSample(Noise, NoiseSampler, b + (n1 - 0.5) * 0.25).g;
float n3 = Texture2DSample(Noise, NoiseSampler, b * 1.7 + 0.3).b;
float body = saturate(1.0 - abs(x) * (1.15 + (n1 - 0.5) * 0.8));
body = body * body * (3.0 - 2.0 * body);
float ends = smoothstep(0.0, 0.10, v) * (1.0 - smoothstep(0.3, 1.0, v));
float edge = 1.0 - smoothstep(0.75, 1.0, abs(u * 2.0 - 1.0));
float nz = n1 * 0.5 + n2 * 0.35 + n3 * 0.15;
float d = saturate((nz - 0.5) * 2.2 + 0.55) * body;
float face = saturate((abs(dot(normalize(N), normalize(V))) - 0.1) * 2.5);
return saturate(d * ends * edge * face * Opacity);
"""


def build_materials():
    T = {}
    for part in ("Hull", "Interior", "Trim"):
        for s in ("A", "N", "ORM"): T[part + s] = texture("T_DropPod_{}_{}".format(part, s))
    glow = texture("T_DropPod_Glow_E"); noise = texture("T_DropPod_Smoke_M")

    m = material("M_DropPod_Surface")
    a = tex(m, "BaseColor", T["HullA"], ST.SAMPLERTYPE_COLOR, 0)
    n = tex(m, "Normal", T["HullN"], ST.SAMPLERTYPE_NORMAL, 250)
    o = tex(m, "ORM", T["HullORM"], ST.SAMPLERTYPE_MASKS, 500)
    P(mul(m, a, "RGB", S(m, "AlbedoScale", TUNE["albedo"], -100)), "", "BASE_COLOR")
    P(n, "RGB", "NORMAL")
    P(o, "R", "AMBIENT_OCCLUSION")
    P(o, "G", "ROUGHNESS")
    P(mul(m, o, "B", S(m, "MetallicScale", 0.5, 750), y=600), "", "METALLIC")
    P(S(m, "Specular", 0.3, 850), "", "SPECULAR")

    surf = done(m)

    m = material("M_DropPod_Glow")
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    g = tex(m, "Glow", glow, ST.SAMPLERTYPE_COLOR)
    P(mul(m, g, "RGB", S(m, "GlowStrength", TUNE["glow"], 250)), "", "EMISSIVE_COLOR")
    glowm = done(m)

    m = material("M_DropPod_Glass")
    translucent(m, "TLM_SURFACE_PER_PIXEL_LIGHTING")
    col = E(m, "VectorParameter", -900, 0, parameter_name="Tint", default_value=unreal.LinearColor(0.05, 0.07, 0.08, 1))
    P(col, "", "BASE_COLOR")
    P(S(m, "Roughness", 0.08, 200), "", "ROUGHNESS")
    P(S(m, "Specular", 0.5, 300), "", "SPECULAR")
    fr = E(m, "Fresnel", -900, 500, exponent=4.0, base_reflect_fraction=0.0)
    lp = E(m, "LinearInterpolate", -400, 450)
    C(S(m, "Opacity", 0.12, 400), "", lp, "A"); C(S(m, "EdgeOpacity", 0.45, 650), "", lp, "B"); C(fr, "", lp, "Alpha")
    P(lp, "", "OPACITY")
    glass = done(m)

    m = material("M_DropPod_Smoke")
    translucent(m, "TLM_VOLUMETRIC_NON_DIRECTIONAL")
    col = E(m, "VectorParameter", -900, -300, parameter_name="SmokeColor", default_value=unreal.LinearColor(0.6, 0.6, 0.62, 1))
    P(mul(m, col, "", S(m, "SmokeAlbedo", TUNE["smoke_albedo"], -150), y=-300), "", "BASE_COLOR")
    P(mul(m, col, "", S(m, "SmokeGlow", TUNE["smoke_glow"], -50), y=-150), "", "EMISSIVE_COLOR")
    nz = E(m, "TextureObjectParameter", -900, 100, parameter_name="Noise", texture=noise, sampler_type=ST.SAMPLERTYPE_MASKS)
    op = custom(m, "DropPodSmoke", SMOKE, [("UV", E(m, "TextureCoordinate", -900, 250)), ("T", E(m, "Time", -900, 320)),
                ("Speed", S(m, "Speed", 1.0, 400)), ("Opacity", S(m, "Opacity", TUNE["smoke_opacity"], 480)), ("Noise", nz),
                ("N", E(m, "VertexNormalWS", -900, 560)), ("V", E(m, "CameraVectorWS", -900, 640))])
    df = E(m, "DepthFade", -200, 0, fade_distance_default=25.0)
    C(op, "", df, "Opacity")
    P(df, "", "OPACITY")
    smoke = done(m)

    mats = {"Glow": instance("MI_DropPod_Glow", glowm), "Glass": instance("MI_DropPod_Glass", glass), "Smoke": instance("MI_DropPod_Smoke", smoke)}
    for part in ("Hull", "Interior", "Trim"):
        mats[part] = instance("MI_DropPod_" + part, surf, {"BaseColor": T[part + "A"], "Normal": T[part + "N"], "ORM": T[part + "ORM"]},
                              {"AlbedoScale": TUNE["albedo"]})
    return mats


def mesh(name, mats):
    folder = DEST + "/Meshes"; path = folder + "/" + name
    if name in TUNE.get("reimport", []) or not (TUNE.get("skip_import") and EAL.does_asset_exist(path)):
        paths = imp(os.path.join(ART, "meshes", name + ".glb"), folder, name)
        add(name, "imported", paths)
        sm = [p for p in paths if isinstance(EAL.load_asset(p), unreal.StaticMesh)][0].split(".")[0]
        if sm != path:
            if EAL.does_asset_exist(path): EAL.delete_asset(path)
            if not EAL.rename_asset(sm, path): raise RuntimeError("rename failed " + sm)
    me = EAL.load_asset(path)
    ns = me.get_editor_property("nanite_settings"); ns.set_editor_property("enabled", False)
    SMS.set_nanite_settings(me, ns, True)
    for i, slot in enumerate(me.get_editor_property("static_materials")):
        sn = str(slot.get_editor_property("material_slot_name"))
        key = next((k for k in mats if sn == k or sn.startswith(k)), None)
        if key is None: raise RuntimeError("unknown slot " + sn)
        me.set_material(i, mats[key])
        if key == "Glass":
            for s in range(me.get_num_sections(0)):
                if SMS.get_lod_material_slot(me, 0, s) == i: SMS.enable_section_cast_shadow(me, False, 0, s)
    return me


def set_boxes(me, boxes):
    SMS.remove_collisions(me)
    bs = me.get_editor_property("body_setup")
    agg = bs.get_editor_property("agg_geom")
    elems = []
    for b in boxes:
        e = unreal.KBoxElem()
        e.set_editor_property("center", unreal.Vector(*b["c"]))
        e.set_editor_property("rotation", unreal.Rotator(roll=0, pitch=0, yaw=b["yaw"]))
        for k, v in zip("xyz", b["s"]): e.set_editor_property(k, float(v))
        elems.append(e)
    agg.set_editor_property("box_elems", elems)
    bs.set_editor_property("agg_geom", agg)
    bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    me.set_editor_property("body_setup", bs)


def main():
    info = json.load(open(os.path.join(WORK, "pod_info.json")))
    mats = build_materials()
    body = mesh("SM_DropPod_Body", mats); hatch = mesh("SM_DropPod_Hatch", mats); smoke = mesh("SM_DropPod_ThrusterSmoke", mats)
    for name, loc in info["sockets_cm"].items():
        s = body.find_socket(name)
        if s is None:
            s = unreal.new_object(unreal.StaticMeshSocket, outer=body)
            s.set_editor_property("socket_name", name); body.add_socket(s)
        s.set_editor_property("relative_location", unreal.Vector(*loc))
    try:
        set_boxes(body, info["collision"])
    except Exception as ex:
        fail("Drop pod box collision failed, using convex decomposition", ex)
        SMS.set_convex_decomposition_collisions(body, 24, 16, 200000)
    if SMS.get_convex_collision_count(hatch) == 0:
        SMS.set_convex_decomposition_collisions(hatch, 1, 24, 100000)
    SMS.remove_collisions(smoke)
    SMS.enable_section_cast_shadow(smoke, False, 0, 0)
    SMS.enable_section_collision(smoke, False, 0, 0)
    bs = smoke.get_editor_property("build_settings") if False else SMS.get_lod_build_settings(smoke, 0)
    bs.set_editor_property("use_full_precision_u_vs", True)
    SMS.set_lod_build_settings(smoke, 0, bs)
    bi = smoke.get_editor_property("body_setup").get_editor_property("default_instance")
    bi.set_editor_property("collision_profile_name", "NoCollision")
    smoke.get_editor_property("body_setup").set_editor_property("default_instance", bi)
    for me in (body, hatch, smoke):
        EAL.save_asset(me.get_path_name(), False)
        b = me.get_bounds()
        add(me.get_name(), "origin", b.origin, "ext", b.box_extent, "tris", me.get_num_triangles(0),
            "simple", SMS.get_simple_collision_count(me), "convex", SMS.get_convex_collision_count(me),
            [str(s.material_slot_name) + "=" + s.material_interface.get_name() for s in me.static_materials])
    for p in EAL.list_assets(DEST + "/Meshes", True, False):
        if not isinstance(EAL.load_asset(p), unreal.StaticMesh):
            add("removing leftover", p); EAL.delete_asset(p)
    add("sockets", [n for n in info["sockets_cm"] if body.find_socket(n)])
    add("done")


try:
    main()
except Exception:
    fail("Drop pod import failed", traceback.format_exc())
open(os.path.join(WORK, "import_result.txt"), "w").write("\n".join(OUT))
