"""Replace the matter converter parts in /Game/Astrosol/Equipment/MatterConverter."""
import os, json, traceback
from datetime import datetime
import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
WORK = os.path.join(PROJECT, "temp", "_asset-dump", "converter_v2")
ART = os.path.join(WORK, "out")
DEST = "/Game/Astrosol/Equipment/MatterConverter"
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
    line = "{} | {} | where=import_converter | why={}".format(datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), what, why)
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
    imp(os.path.join(ART, name + ".png"), DEST + "/Textures", name)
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
    if r: fail("Matter converter material compile errors", "{}: {}".format(m.get_name(), r))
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



def build_material():
    T = {k: texture("T_Converter_" + k) for k in ("A", "N", "ORM", "E")}
    m = material("M_Converter")
    a = tex(m, "BaseColor", T["A"], ST.SAMPLERTYPE_COLOR, 0)
    n = tex(m, "Normal", T["N"], ST.SAMPLERTYPE_NORMAL, 250)
    o = tex(m, "ORM", T["ORM"], ST.SAMPLERTYPE_MASKS, 500)
    e = tex(m, "Glow", T["E"], ST.SAMPLERTYPE_COLOR, 1000)
    P(mul(m, a, "RGB", S(m, "AlbedoScale", TUNE["albedo"], -100)), "", "BASE_COLOR")
    P(n, "RGB", "NORMAL")
    P(o, "R", "AMBIENT_OCCLUSION")
    P(o, "G", "ROUGHNESS")
    P(mul(m, o, "B", S(m, "MetallicScale", 0.6, 750), y=600), "", "METALLIC")
    P(S(m, "Specular", 0.35, 850), "", "SPECULAR")
    P(mul(m, e, "RGB", S(m, "GlowStrength", TUNE["glow"], 1250), y=1000), "", "EMISSIVE_COLOR")
    done(m)
    # The game forces MI_grip onto SM_Grip, so that instance carries the same surface.
    for name in ("MI_grip",):
        path = DEST + "/Materials/" + name
        if EAL.does_asset_exist(path):
            i = EAL.load_asset(path)
            add(name, "was", i.get_editor_property("parent").get_path_name() if i.get_editor_property("parent") else None)
            MEL.clear_all_material_instance_parameters(i)
            instance(name, m)
    return instance("MI_Converter", m)


def stage(name, folder):
    pipe = unreal.InterchangeGenericAssetsPipeline()
    pipe.set_editor_property("asset_type_sub_folders", False)
    pipe.set_editor_property("scene_name_sub_folder", False)
    pipe.material_pipeline.set_editor_property("import_materials", False)
    pipe.mesh_pipeline.set_editor_property("build_nanite", False)
    pipe.common_meshes_properties.set_editor_property("recompute_normals", False)
    ov = unreal.InterchangePipelineStackOverride(); ov.add_pipeline(pipe)
    t = unreal.AssetImportTask()
    t.filename = os.path.join(ART, name + ".glb").replace("\\", "/"); t.destination_path = folder; t.destination_name = name
    t.automated = True; t.save = True; t.replace_existing = True; t.options = ov
    TOOLS.import_asset_tasks([t])
    got = [p.split(".")[0] for p in t.imported_object_paths if isinstance(EAL.load_asset(p), unreal.StaticMesh)]
    if len(got) != 1: raise RuntimeError("expected one mesh for {}, got {}".format(name, list(t.imported_object_paths)))
    return got[0]


def main():
    parts = json.load(open(os.path.join(ART, "parts.json")))
    folder = DEST + "/Meshes"; tmp = DEST + "/Staging"
    if not TUNE.get("skip_import"):
        if EAL.does_directory_exist(tmp): EAL.delete_directory(tmp)
        staged = {}
        for name, (c, e) in parts.items():
            p = stage(name, tmp); b = EAL.load_asset(p).get_bounds()
            err = max(abs(u - v) for u, v in zip(b.origin.to_tuple() + b.box_extent.to_tuple(), c + e))
            if err > 0.05: raise RuntimeError("{} imported at the wrong place, off by {:.2f} cm: {}".format(name, err, b.origin.to_tuple()))
            staged[name] = p
        add("staged", len(staged))
    mat = build_material()
    if not TUNE.get("skip_import"):
        for name, p in staged.items():
            dst = folder + "/" + name
            if EAL.does_asset_exist(dst):
                refs = [r for r in EAL.find_package_referencers_for_asset(dst, False) if not r.startswith(folder)]
                if refs: raise RuntimeError("{} is referenced by {}".format(dst, refs))
        for name, p in staged.items():
            dst = folder + "/" + name
            if EAL.does_asset_exist(dst) and not EAL.delete_asset(dst): raise RuntimeError("could not replace " + dst)
            if not EAL.rename_asset(p, dst): raise RuntimeError("could not move " + p)
        EAL.delete_directory(tmp)
        for name in parts:
            me = EAL.load_asset(folder + "/" + name)
            for i in range(len(me.get_editor_property("static_materials"))): me.set_material(i, mat)
            SMS.remove_collisions(me)
            EAL.save_asset(folder + "/" + name, False)
        icon = "/Game/Astrosol/Equipment/MatterConverter/Icons/T_Icon_MatterConverter"
        imp(os.path.join(ART, "icon.png"), "/Game/Astrosol/Equipment/MatterConverter/Icons", "T_Icon_MatterConverter")
        a = EAL.load_asset(icon)
        a.set_editor_property("srgb", True)
        a.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
        a.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
        EAL.save_asset(icon, False)
    tris = sum(EAL.load_asset(folder + "/" + n).get_num_triangles(0) for n in parts)
    add("triangles", tris)
    add("done")


try:
    main()
except Exception:
    fail("Matter converter import failed", traceback.format_exc())
open(os.path.join(WORK, "import_result.txt"), "w").write("\n".join(OUT))

