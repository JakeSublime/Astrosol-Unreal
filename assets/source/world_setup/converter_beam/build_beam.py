"""Build the matter converter beam mesh and material in /Game/Astrosol/Equipment/MatterConverter/Beam.

UnrealEditor.exe Astrosol.uproject -ExecutePythonScript="<this file>"
The shader code lives in the .hlsl files beside this script.
"""
import os, traceback
from datetime import datetime
import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
HERE = os.path.join(PROJECT, "assets", "source", "world_setup", "converter_beam")
WORK = os.path.join(PROJECT, "temp", "beam_pass")
DEST = "/Game/Astrosol/Equipment/MatterConverter/Beam"
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MP = unreal.MaterialProperty
OUT = []
os.makedirs(WORK, exist_ok=True)


def add(*a): OUT.append(" ".join(str(x) for x in a))


def fail(what, why):
    line = "{} | {} | where=build_beam | why={}".format(datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), what, why)
    with open(os.path.join(PROJECT, "temp", "game.log"), "a", encoding="utf-8") as f: f.write(line + "\n")
    OUT.append(line)


def src(name): return open(os.path.join(HERE, name), encoding="utf-8").read()


def E(m, cls, x=-900, y=0, **kw):
    n = MEL.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), x, y)
    for k, v in kw.items(): n.set_editor_property(k, v)
    return n


def C(a, ao, b, bi):
    if not MEL.connect_material_expressions(a, ao, b, bi):
        names = [str(n) for n in MEL.get_material_expression_input_names(b)]
        raise RuntimeError("connect failed {} -> {} (has {})".format(a.get_name(), bi, names))


def P(a, ao, prop):
    if not MEL.connect_material_property(a, ao, getattr(MP, "MP_" + prop)): raise RuntimeError("connect failed " + prop)


def vec(m, name, v, y):
    return E(m, "VectorParameter", -1200, y, parameter_name=name, default_value=unreal.LinearColor(*v))


def custom(m, desc, code, inputs, out, extra, x, y):
    n = E(m, "Custom", x, y, description=desc, output_type=getattr(unreal.CustomMaterialOutputType, out),
          preamble=src("beam_common.hlsl"), code=src(code))
    for k, _, _ in inputs: MEL.add_custom_input(n, k)
    o = unreal.CustomOutput()
    o.set_editor_property("output_name", extra[0])
    o.set_editor_property("output_type", getattr(unreal.CustomMaterialOutputType, extra[1]))
    n.set_editor_property("additional_outputs", [o])
    for k, s, so in inputs: C(s, so, n, k)
    return n


def build_material():
    path = DEST + "/M_ConverterBeam"
    if EAL.does_asset_exist(path):
        m = EAL.load_asset(path)
        for _ in range(5):
            MEL.delete_all_material_expressions(m)
            if not MEL.get_material_expressions(m): break
    else:
        m = TOOLS.create_asset("M_ConverterBeam", DEST, unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    m.set_editor_property("use_translucency_vertex_fog", False)
    m.set_editor_property("enable_responsive_aa", True)

    params = [
        ("Beam", vec(m, "Beam", (200, 0, 0, 200), 0), "RGBA"),
        ("Cam", vec(m, "Cam", (-50, -20, 20, 1), 200), "RGBA"),
        ("Flow", vec(m, "Flow", (0, -1, 1, 1), 400), "RGBA"),
        ("Surf", vec(m, "Surf", (-1, 0, 0, 0), 600), "RGBA"),
        ("Look", vec(m, "Look", (1, 1, 110, 0), 800), "RGBA"),
        ("Ring", vec(m, "Ring", (20, 0, 0, 0), 1200), "RGBA"),
    ]
    tint = ("Tint", vec(m, "Tint", (0.04, 0.32, 1.0, 1), 1000), "RGBA")

    local = E(m, "LocalPosition", -1200, -200)
    vs = custom(m, "BeamPlace", "beam_vertex.hlsl", [("P", local, "")] + params, "CMOT_FLOAT3", ("Data", "CMOT_FLOAT4"), -800, -200)
    P(vs, "", "WORLD_POSITION_OFFSET")

    data = E(m, "VertexInterpolator", -500, 0); C(vs, "Data", data, "VS")
    mask = E(m, "ComponentMask", -800, 100, r=False, g=False, b=True, a=False); C(local, "", mask, "")
    ident = E(m, "VertexInterpolator", -500, 100); C(mask, "", ident, "VS")

    ps = custom(m, "BeamShade", "beam_pixel.hlsl",
                [("Data", data, "PS"), ("Id", ident, "PS"), ("SceneZ", E(m, "SceneDepth", -500, 300), ""),
                 ("PixelZ", E(m, "PixelDepth", -500, 400), "")] + params + [tint],
                "CMOT_FLOAT3", ("Cover", "CMOT_FLOAT1"), -250, 100)
    # Brightness is in display terms, whatever the exposure.
    inv = E(m, "EyeAdaptationInverse", 0, 100)
    C(ps, "", inv, str(MEL.get_material_expression_input_names(inv)[0]))
    P(inv, "", "EMISSIVE_COLOR")
    P(ps, "Cover", "OPACITY")

    r = list(MEL.recompile_material(m) or [])
    stats = MEL.get_statistics(m)
    add("compiled", r, "vs", stats.get_editor_property("num_vertex_shader_instructions"),
        "ps", stats.get_editor_property("num_pixel_shader_instructions"))
    if r or stats.get_editor_property("num_pixel_shader_instructions") <= 0:
        raise RuntimeError("M_ConverterBeam did not compile: {}".format(r))
    EAL.save_asset(path, False)
    return m


def build_mesh(mat):
    path = DEST + "/SM_ConverterBeam"
    if EAL.does_asset_exist(path):
        me = EAL.load_asset(path)
        me.set_material(0, mat); EAL.save_asset(path, False)
        return me
    d = unreal.StaticMesh.create_static_mesh_description()
    g = d.create_polygon_group()
    d.set_polygon_group_material_slot_name(g, "Beam")

    def vert(x, y, z):
        v = d.create_vertex(); d.set_vertex_position(v, unreal.Vector(x, y, z))
        i = d.create_vertex_instance(v); d.set_vertex_instance_uv(i, unreal.Vector2D(x * 0.1, y * 0.05 + 0.5), 0)
        return i

    def strip(ident, n):
        prev = (vert(0, -10, ident), vert(0, 10, ident))
        for k in range(1, n + 1):
            cur = (vert(10.0 * k / n, -10, ident), vert(10.0 * k / n, 10, ident))
            d.create_triangle(g, [prev[0], prev[1], cur[1]])
            d.create_triangle(g, [prev[0], cur[1], cur[0]])
            prev = cur

    # Draw order: surface, main beam, strands, motes, sparks, flares.
    strip(6, 1)
    strip(0, 48)
    for k in (1, 2, 3): strip(k, 160)
    for k in range(10, 90): strip(k, 1)
    strip(5, 1); strip(4, 1)

    me = unreal.AssetToolsHelpers.get_asset_tools().create_asset("SM_ConverterBeam", DEST, unreal.StaticMesh, None)
    me.set_editor_property("static_materials", [unreal.StaticMaterial(material_interface=mat, material_slot_name="Beam")])
    me.build_from_static_mesh_descriptions([d], False, False)
    me.set_material(0, mat)
    # The shader moves vertices up to the mining reach away from the muzzle.
    me.set_editor_property("positive_bounds_extension", unreal.Vector(800, 800, 800))
    me.set_editor_property("negative_bounds_extension", unreal.Vector(800, 800, 800))
    EAL.save_asset(path, False)
    add("mesh tris", me.get_num_triangles(0), me.get_bounds().box_extent.to_tuple())
    return me


try:
    build_mesh(build_material())
    add("done")
except Exception:
    fail("Converter beam build failed", traceback.format_exc())
open(os.path.join(WORK, "build_result.txt"), "w").write("\n".join(OUT))
