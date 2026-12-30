"""Import the v2 suit into /Game/Astrosol/Equipment/SuitV2."""
import os, json, traceback
from datetime import datetime
import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
WORK = os.path.join(PROJECT, "temp", "_asset-dump", "suit_v2")
ART = os.path.join(PROJECT, "temp", "art_extras", "unused_art", "equipment", "suit_v2")
DEST = "/Game/Astrosol/Equipment/SuitV2"
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
MP = unreal.MaterialProperty
ST = unreal.MaterialSamplerType
OUT = []
TUNE = {"albedo": 0.45, "glow": 1.5}


def add(*a): OUT.append(" ".join(str(x) for x in a))


def fail(what, why):
    line = "{} | {} | where=import_suit | why={}".format(datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), what, why)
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
    m.set_editor_property("used_with_skeletal_mesh", True)
    r = MEL.recompile_material(m)
    add("compiled", m.get_name(), r)
    if r: fail("Suit v2 material compile errors", "{}: {}".format(m.get_name(), r))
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


PARTS = ["Body", "ArmL", "ArmR", "LegL", "LegR", "Helmet", "VisorGlass", "VisorShade", "CrackLight", "CrackHeavy", "VisorOuter"]


def build_materials():
    T = {p + s: texture("T_SuitV2_{}_{}".format(p, s)) for p in ("Fabric", "Shell", "Trim") for s in ("A", "N", "ORM")}
    mats = {}
    for name, first, glow in (("M_SuitV2_Surface", "Fabric", False), ("M_SuitV2_Trim", "Trim", True)):
        m = material(name)
        a = tex(m, "BaseColor", T[first + "A"], ST.SAMPLERTYPE_COLOR, 0)
        n = tex(m, "Normal", T[first + "N"], ST.SAMPLERTYPE_NORMAL, 250)
        o = tex(m, "ORM", T[first + "ORM"], ST.SAMPLERTYPE_MASKS, 500)
        vc = E(m, "VertexColor", -900, -250)
        P(mul(m, mul(m, a, "RGB", vc, "", -100), "", S(m, "AlbedoScale", TUNE["albedo"], -150)), "", "BASE_COLOR")
        P(n, "RGB", "NORMAL")
        P(o, "G", "ROUGHNESS")
        P(mul(m, o, "B", S(m, "MetallicScale", 0.5, 750), y=600), "", "METALLIC")
        P(S(m, "Specular", 0.3, 850), "", "SPECULAR")
        if glow:
            P(mul(m, mul(m, a, "RGB", o, "R", 900), "", S(m, "GlowStrength", TUNE["glow"], 950), y=900), "", "EMISSIVE_COLOR")
        else:
            P(o, "R", "AMBIENT_OCCLUSION")
        mats[name] = done(m)
    out = {}
    for p in ("Fabric", "Shell", "Trim"):
        out[p] = instance("MI_SuitV2_" + p, mats["M_SuitV2_Trim" if p == "Trim" else "M_SuitV2_Surface"],
                          {"BaseColor": T[p + "A"], "Normal": T[p + "N"], "ORM": T[p + "ORM"]})
    m = material("M_SuitV2_VisorOuter")
    col = E(m, "VectorParameter", -900, 0, parameter_name="Tint", default_value=unreal.LinearColor(0.02, 0.014, 0.008, 1))
    P(col, "", "BASE_COLOR")
    P(S(m, "Roughness", 0.12, 200), "", "ROUGHNESS")
    P(S(m, "Metallic", 0.6, 300), "", "METALLIC")
    out["VisorOuter"] = done(m)
    m = material("M_SuitV2_WristScreen")
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    black = EAL.load_asset("/Engine/EngineResources/Black")
    t = tex(m, "ScreenTexture", black, ST.SAMPLERTYPE_COLOR, 0)
    bg = E(m, "VectorParameter", -900, 250, parameter_name="Background", default_value=unreal.LinearColor(0.004, 0.012, 0.01, 1))
    ad = E(m, "Add", -200, 0); C(mul(m, t, "RGB", S(m, "Brightness", 1.5, 400)), "", ad, "A"); C(bg, "", ad, "B")
    P(ad, "", "EMISSIVE_COLOR")
    out["WristScreen"] = instance("MI_SuitV2_WristScreen", done(m))
    for k in ("VisorGlass", "VisorShade", "CrackLight", "CrackHeavy"):
        out[k] = EAL.load_asset("/Game/Astrosol/Equipment/Suit/Materials/MI_" + k)
        if out[k] is None: raise RuntimeError("missing visor material " + k)
        add(k, "skeletal usage", out[k].get_base_material().get_editor_property("used_with_skeletal_mesh"))
    return out


def import_meshes():
    folder = DEST + "/Meshes"
    keep = folder + "/SKEL_SuitV2"
    if EAL.does_directory_exist(folder):
        for q in EAL.list_assets(folder, True, False):
            if q.split(".")[0] != keep: EAL.delete_asset(q)
    EAL.make_directory(folder)
    pipe = unreal.InterchangeGenericAssetsPipeline()
    pipe.set_editor_property("asset_type_sub_folders", False)
    pipe.set_editor_property("scene_name_sub_folder", False)
    pipe.material_pipeline.set_editor_property("import_materials", False)
    pipe.common_skeletal_meshes_and_animations_properties.set_editor_property("try_auto_select_skeleton", False)
    if EAL.does_asset_exist(keep): pipe.common_skeletal_meshes_and_animations_properties.set_editor_property("skeleton", EAL.load_asset(keep))
    mp = pipe.mesh_pipeline
    mp.set_editor_property("create_physics_asset", False)
    mp.set_editor_property("build_nanite", False)
    opts = [n for n in dir(unreal.InterchangeCombineSkeletalMeshesBehavior) if n.isupper()]
    add("combine options", opts)
    pick = next(n for n in opts if "NOT" in n or "NONE" in n or "SEPARATE" in n)
    mp.set_editor_property("combine_skeletal_meshes_behavior", getattr(unreal.InterchangeCombineSkeletalMeshesBehavior, pick))
    cm = pipe.common_meshes_properties
    cm.set_editor_property("recompute_normals", False)
    vo = [n for n in dir(unreal.InterchangeVertexColorImportOption) if n.isupper()]
    cm.set_editor_property("vertex_color_import_option", getattr(unreal.InterchangeVertexColorImportOption, next(n for n in vo if "REPLACE" in n)))
    ov = unreal.InterchangePipelineStackOverride(); ov.add_pipeline(pipe)
    t = unreal.AssetImportTask()
    t.filename = os.path.join(ART, "meshes", "suit_v2.glb").replace("\\", "/"); t.destination_path = folder
    t.automated = True; t.save = True; t.replace_existing = True; t.options = ov
    TOOLS.import_asset_tasks([t])
    paths = [p.split(".")[0] for p in EAL.list_assets(folder, True, False)]
    add("imported", paths)
    skels = [p for p in paths if isinstance(EAL.load_asset(p), unreal.Skeleton)]
    if len(skels) != 1: raise RuntimeError("expected one skeleton, got {}".format(skels))
    if skels[0] != keep: EAL.rename_asset(skels[0], keep)
    meshes = {}
    for part in PARTS:
        src = next((p for p in paths if p.endswith("SK_SuitV2_" + part)), None)
        if src is None: raise RuntimeError("missing mesh " + part)
        dst = folder + "/SK_SuitV2_" + part
        if src != dst: EAL.rename_asset(src, dst)
        meshes[part] = EAL.load_asset(dst)
    return EAL.load_asset(folder + "/SKEL_SuitV2"), meshes


LEAK = r"""
float id = floor(UV.x * 0.5);
float u = saturate((UV.x - id * 2.0 - 0.02) / 0.96);
float v = UV.y;
float t = T * Speed;
float ph = id * 0.618;
float a = 0;
if (id < 0.5)
{
    float2 c = float2(u, v) * 2.0 - 1.0;
    float r = length(c);
    float n1 = Texture2DSample(Noise, NoiseSampler, c * 0.4 + float2(t * 0.3, t * 0.2)).r;
    a = saturate(1.0 - r); a = a * a * (0.5 + n1) * 0.7;
}
else if (id > 4.5)
{
    float2 c = float2(u, v) * 2.0 - 1.0;
    float r = length(c);
    float k = (id - 5.0) / 2.0;
    float z = frac(t * 0.9 + ph);
    float n1 = Texture2DSample(Noise, NoiseSampler, c * (0.5 - 0.25 * z) + ph).r;
    float n2 = Texture2DSample(Noise, NoiseSampler, c * 0.6 - float2(t * 0.25, -t * 0.2) + ph).g;
    float body = saturate(1.0 - r * (1.0 + (n1 - 0.5) * 0.6)) * saturate((1.0 - r) * 4.0);
    float face = saturate((abs(dot(normalize(N), normalize(V))) - 0.5) * 2.5);
    a = body * body * face * saturate((n1 + n2) - 0.3) * (0.45 - 0.25 * k) * (0.75 + 0.25 * sin(z * 6.283));
}
else
{
    float n1 = Texture2DSample(Noise, NoiseSampler, float2(u * 0.5 + ph, v * 0.6 - t * 1.1 + ph)).r;
    float n2 = Texture2DSample(Noise, NoiseSampler, float2(u * 0.9 - ph, v * 1.1 - t * 1.7)).g;
    float x = abs(u * 2.0 - 1.0 + (n1 - 0.5) * 0.5 * v);
    float body = saturate(1.0 - x); body = body * body * (3.0 - 2.0 * body);
    body *= 1.0 - smoothstep(0.7, 1.0, abs(u * 2.0 - 1.0));
    float ends = smoothstep(0.0, 0.1, v) * (1.0 - smoothstep(0.15, 1.0, v));
    float face = saturate((abs(dot(normalize(N), normalize(V))) - 0.05) * 4.0);
    a = body * ends * face * saturate((n1 + n2) * 1.1 - 0.35) * 1.1;
}
return saturate(a * Opacity);
"""


def pipeline():
    pipe = unreal.InterchangeGenericAssetsPipeline()
    pipe.set_editor_property("asset_type_sub_folders", False)
    pipe.set_editor_property("scene_name_sub_folder", False)
    pipe.material_pipeline.set_editor_property("import_materials", False)
    pipe.common_skeletal_meshes_and_animations_properties.set_editor_property("try_auto_select_skeleton", False)
    return pipe


def run_pipe(src, folder, pipe):
    ov = unreal.InterchangePipelineStackOverride(); ov.add_pipeline(pipe)
    t = unreal.AssetImportTask()
    t.filename = src.replace("\\", "/"); t.destination_path = folder
    t.automated = True; t.save = True; t.replace_existing = True; t.options = ov
    TOOLS.import_asset_tasks([t])
    return [p.split(".")[0] for p in EAL.list_assets(folder, True, False)]


def fresh(folder):
    if EAL.does_directory_exist(folder): EAL.delete_directory(folder)
    EAL.make_directory(folder)


def build_leak():
    m = material("M_SuitV2_OxygenLeak")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    col = E(m, "VectorParameter", -900, -300, parameter_name="Tint", default_value=unreal.LinearColor(0.8, 0.92, 1.0, 1))
    P(mul(m, col, "", S(m, "Brightness", TUNE.get("leak", 1.8), -150), y=-300), "", "EMISSIVE_COLOR")
    nz = E(m, "TextureObjectParameter", -900, 100, parameter_name="Noise", texture=texture("T_SuitV2_Leak_M"), sampler_type=ST.SAMPLERTYPE_MASKS)
    op = custom(m, "SuitV2OxygenLeak", LEAK, [("UV", E(m, "TextureCoordinate", -900, 250)), ("T", E(m, "Time", -900, 320)),
                ("Speed", S(m, "Speed", 1.0, 400)), ("Opacity", S(m, "Opacity", 1.0, 480)), ("Noise", nz),
                ("N", E(m, "VertexNormalWS", -900, 560)), ("V", E(m, "CameraVectorWS", -900, 640))])
    P(op, "", "OPACITY")
    mi = instance("MI_SuitV2_OxygenLeak", done(m), scalars={"Opacity": 0.75, "Brightness": 1.6})
    folder = DEST + "/Effects"; fresh(folder)
    pipe = pipeline()
    pipe.mesh_pipeline.set_editor_property("build_nanite", False)
    pipe.common_meshes_properties.set_editor_property("use_full_precision_u_vs", True)
    paths = run_pipe(os.path.join(ART, "meshes", "SM_SuitV2_OxygenLeak.glb"), folder, pipe)
    src = next(p for p in paths if isinstance(EAL.load_asset(p), unreal.StaticMesh))
    dst = folder + "/SM_SuitV2_OxygenLeak"
    if src != dst: EAL.rename_asset(src, dst)
    me = EAL.load_asset(dst)
    me.set_material(0, mi)
    SMS.remove_collisions(me)
    SMS.enable_section_cast_shadow(me, False, 0, 0)
    SMS.enable_section_collision(me, False, 0, 0)
    bs = SMS.get_lod_build_settings(me, 0); bs.set_editor_property("use_full_precision_u_vs", True)
    SMS.set_lod_build_settings(me, 0, bs)
    body = me.get_editor_property("body_setup")
    if body:
        bi = body.get_editor_property("default_instance"); bi.set_editor_property("collision_profile_name", "NoCollision")
        body.set_editor_property("default_instance", bi)
    EAL.save_asset(dst, False)
    b = me.get_bounds()
    add("leak", paths, "origin", b.origin.to_tuple(), "ext", b.box_extent.to_tuple(), "tris", me.get_num_triangles(0))


def import_anims(skel, js="clips.json", glb="suit_v2_anims.glb"):
    info = json.load(open(os.path.join(WORK, js)))
    folder = DEST + "/Animations"
    pipe = pipeline()
    cs = pipe.common_skeletal_meshes_and_animations_properties
    cs.set_editor_property("skeleton", skel)
    cs.set_editor_property("import_only_animations", True)
    pipe.animation_pipeline.set_editor_property("use30_hz_to_bake_bone_animation", True)
    paths = run_pipe(os.path.join(ART, "animations", glb), folder, pipe)
    add("anim import", len(paths), paths[:4])
    ext = unreal.AnimPoseExtensions; clips = {}; worst = 0
    for name, c in info.items():
        hits = [p for p in paths if p.endswith(name) and (glb == "suit_v2_anims.glb" or glb[:-4] in p) and isinstance(EAL.load_asset(p), unreal.AnimSequence)]
        if not hits: raise RuntimeError("missing clip " + name)
        src = min(hits, key=len); dst = folder + "/A_SuitV2_" + name
        if src != dst and EAL.does_asset_exist(dst):
            if not EAL.consolidate_assets(EAL.load_asset(src), [EAL.load_asset(dst)]): raise RuntimeError("replace failed " + dst)
            if EAL.does_asset_exist(dst): EAL.delete_asset(dst)
        if src != dst and not EAL.rename_asset(src, dst): raise RuntimeError("rename failed " + src)
        a = EAL.load_asset(dst); clips[name] = a
        a.set_editor_property("loop", bool(c["loop"]))
        ln = a.get_play_length()
        pose = ext.get_anim_pose_at_time(a, c["check_frame"] / 30.0, unreal.AnimPoseEvaluationOptions())
        err = 0
        for bone, key in (("camera", "check_cam"), ("hand_l", "check_hand_l")):
            got = ext.get_bone_pose(pose, bone, unreal.AnimPoseSpaces.WORLD).translation.to_tuple()
            err = max(err, max(abs(u - v) for u, v in zip(got, c[key])))
        worst = max(worst, err)
        add("clip", name, round(ln, 3), "loop", a.get_editor_property("loop"), "err cm", round(err, 3))
        if err > 0.5 or abs(ln - c["seconds"]) > 0.02 or a.get_editor_property("skeleton") != skel:
            fail("Suit v2 clip check failed", "{} len {} err {}".format(name, ln, err))
    for p in EAL.list_assets(folder, True, False):
        if "/A_SuitV2_" not in p and "/BS_" not in p: add("removing leftover", p); EAL.delete_asset(p)
    add("clips", len(clips), "worst err cm", worst)
    return clips


def blend_space(skel, clips, name="BS_SuitV2_Locomotion", idle="idle", pre="jog_"):
    f = unreal.BlendSpaceFactoryNew(); f.set_editor_property("target_skeleton", skel)
    bp = DEST + "/Animations/" + name
    bs = EAL.load_asset(bp) if EAL.does_asset_exist(bp) else TOOLS.create_asset(name, DEST + "/Animations", unreal.BlendSpace, f)
    def axis(n):
        p = unreal.BlendParameter()
        for k, v in (("display_name", n), ("min", -600.0), ("max", 600.0), ("grid_num", 4), ("snap_to_grid", False)): p.set_editor_property(k, v)
        return p
    def sample(n, x, y):
        s = unreal.BlendSample(); s.set_editor_property("animation", clips[n]); s.set_editor_property("sample_value", unreal.Vector(x, y, 0)); return s
    n = bs.setup([axis("RightSpeed"), axis("ForwardSpeed")], [sample(idle, 0, 0), sample(pre + "forward", 0, 600), sample(pre + "back", 0, -600),
                                                              sample(pre + "left", -600, 0), sample(pre + "right", 600, 0)])
    if n != 5: raise RuntimeError("blend space setup returned {}".format(n))
    try:
        ip = list(bs.get_editor_property("interpolation_param"))
        for i in ip[:2]: i.set_editor_property("interpolation_time", 0.2)
        bs.set_editor_property("interpolation_param", ip)
        bs.set_editor_property("target_weight_interpolation_speed_per_sec", 4.0)
        add("smoothing", [i.get_editor_property("interpolation_time") for i in bs.get_editor_property("interpolation_param")])
    except Exception as ex:
        fail("Suit v2 blend space smoothing not set", ex)
    EAL.save_asset(bs.get_path_name(), False)
    add("blend space", [(s.get_editor_property("animation").get_name(), s.get_editor_property("sample_value").to_tuple()) for s in bs.get_editor_property("sample_data")])



def grow_bounds(me, log):
    # No physics asset, so bounds stay at the rest pose. Cover every animated pose to stop culling.
    me.set_editor_property("positive_bounds_extension", unreal.Vector(0, 0, 0)); me.set_editor_property("negative_bounds_extension", unreal.Vector(0, 0, 0))
    b = me.get_bounds(); o, e = b.origin.to_tuple(), b.box_extent.to_tuple()
    lo, hi = (-110, -110, -20), (110, 150, 230)
    me.set_editor_property("positive_bounds_extension", unreal.Vector(*[max(0, hi[i] - (o[i] + e[i])) for i in range(3)]))
    me.set_editor_property("negative_bounds_extension", unreal.Vector(*[max(0, (o[i] - e[i]) - lo[i]) for i in range(3)]))
    b = me.get_bounds(); log("bounds", me.get_name(), [round(v) for v in b.origin.to_tuple()], [round(v) for v in b.box_extent.to_tuple()])

def wrist_space(skel):
    c = {n: EAL.load_asset(DEST + "/Animations/A_SuitV2_" + n) for n in ["wrist_hold"] + ["wrist_jog_" + d for d in ("forward", "back", "left", "right")]}
    blend_space(skel, c, "BS_SuitV2_WristLocomotion", "wrist_hold", "wrist_jog_")


def extra(skel):
    for fn in (build_leak, lambda: blend_space(skel, import_anims(skel)), lambda: wrist_space(skel)):
        try: fn()
        except Exception: fail("Suit v2 extra import failed", traceback.format_exc())


def main():
    for d in ("/Animations", "/Effects"):
        if EAL.does_directory_exist(DEST + d): EAL.delete_directory(DEST + d)
    mats = build_materials()
    skel, meshes = import_meshes()
    for part, me in meshes.items():
        new = []
        for slot in me.get_editor_property("materials"):
            sn = str(slot.get_editor_property("material_slot_name"))
            slot.set_editor_property("material_interface", mats[sn if sn in mats else part]); new.append(slot)
        me.set_editor_property("materials", new)
    ext = unreal.AnimPoseExtensions; ref = ext.get_reference_pose(skel)
    W = lambda b: ext.get_ref_bone_pose(ref, b, unreal.AnimPoseSpaces.WORLD)
    names = [str(n) for n in ext.get_bone_names(ref)]
    add("bones", len(names), names[:3], names[-4:])
    worst_t = worst_q = 0
    for b in json.load(open(os.path.join(WORK, "manny.json")))["bones"]:
        x = W(b["name"]); q = x.rotation
        worst_t = max(worst_t, max(abs(u - v) for u, v in zip(x.translation.to_tuple(), b["w"]["t"])))
        worst_q = max(worst_q, 1 - abs(sum(u * v for u, v in zip((q.x, q.y, q.z, q.w), b["w"]["q"]))))
    add("mannequin mismatch cm", worst_t, "rot", worst_q)
    if worst_t > .1 or worst_q > 1e-3: fail("Suit v2 skeleton differs from mannequin", "{} {}".format(worst_t, worst_q))
    body = meshes["Body"]
    for name, s in json.load(open(os.path.join(PROJECT, "temp", "art_extras", "suit_v2", "suit_v2_sockets.json"))).items():
        rot = unreal.MathLibrary.make_rot_from_xz(unreal.Vector(*s["fwd"]), unreal.Vector(*s["up"]))
        want = unreal.Transform(unreal.Vector(*s["pos"]), rot, unreal.Vector(1, 1, 1))
        loc = unreal.MathLibrary.make_relative_transform(want, W(s["bone"]))
        if body.find_socket(name) is None:
            so = unreal.new_object(unreal.SkeletalMeshSocket, outer=body)
            so.set_socket_parent(body, s["bone"])
            body.add_socket(so, True)
            if not body.rename_socket(so.socket_name, name): raise RuntimeError("socket rename failed " + name)
        so = body.find_socket(name)
        so.set_socket_local_transform(loc)
        so.set_editor_property("force_always_animated", True)
        for i in range(body.num_sockets()):
            o = body.get_socket_by_index(i)
            if str(o.socket_name) == name:
                o.set_socket_local_transform(loc); o.set_editor_property("force_always_animated", True)
        got = unreal.MathLibrary.compose_transforms(so.get_socket_local_transform(), W(so.bone_name))
        add("socket", name, so.bone_name, [round(v, 1) for v in got.translation.to_tuple()], "fwd", [round(v, 2) for v in got.transform_direction(unreal.Vector(1, 0, 0)).to_tuple()])
    extra(skel)
    for part, me in meshes.items():
        mod = unreal.SkeletonModifier(); mod.set_skeletal_mesh(me)
        b = me.get_bounds()
        grow_bounds(me, add)
        add(part, "bones", len(mod.get_all_bone_names()), "sockets", me.num_sockets(), "origin", [round(v) for v in b.origin.to_tuple()],
            [str(s.material_slot_name) for s in me.materials])
    EAL.save_directory(DEST, False, True)
    add("done")


try:
    main()
except Exception:
    fail("Suit v2 import failed", traceback.format_exc())
open(os.path.join(WORK, "import_result.txt"), "w").write("\n".join(OUT))
