"""Check the held converter in play. Nothing in the level is saved."""
import os, time, math, traceback, json, runpy
import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
WORK = os.path.join(PROJECT, "temp", "_asset-dump", "converter_v2")
OUTDIR = os.path.join(WORK, "ue_preview"); os.makedirs(OUTDIR, exist_ok=True)
TAG = os.environ.get("CONV_TAG", "a")
if os.environ.get("CONV_IMPORT"):
    runpy.run_path(os.path.join(WORK, "import_converter.py"))
    if not open(os.path.join(WORK, "import_result.txt")).read().endswith("done"): raise SystemExit
EAL = unreal.EditorAssetLibrary
PRE = [EAL.load_asset(p) for d in ("/Game/Astrosol/Equipment/MatterConverter", "/Game/Astrosol/Equipment/SuitV2") for p in EAL.list_assets(d, True, False)]
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
S = {"t": time.time(), "step": 0, "start": time.time(), "i": 0}
V = unreal.Vector
# name, sun yaw offset, camera offset in tool space, material overrides
SHOTS = json.load(open(os.path.join(WORK, "shots.json")))
PARTS = list(json.load(open(os.path.join(WORK, "out", "parts.json"))))


def log(*m):
    with open(os.path.join(OUTDIR, "log.txt"), "a") as f: f.write(" ".join(str(x) for x in m) + "\n")


def cmd(w, c): unreal.SystemLibrary.execute_console_command(w, c)
def go(n): S["step"] = n; S["t"] = time.time()


def finish():
    unreal.unregister_slate_post_tick_callback(S["h"])
    try: les.editor_request_end_play()
    except Exception: pass
    unreal.EditorPythonScripting.set_keep_python_script_alive(False)


c = eas.spawn_actor_from_class(unreal.CameraActor, V(0, 0, -100000)); c.tags = ["cv_cam"]
c.camera_component.set_editor_property("constrain_aspect_ratio", False)
for n in PARTS:
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, V(0, 0, -100000)); a.tags = ["cv_" + n]
    a.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    a.static_mesh_component.set_static_mesh(EAL.load_asset("/Game/Astrosol/Equipment/MatterConverter/Meshes/" + n))


def comps(pawn):
    return {q.get_name(): q for q in pawn.get_components_by_class(unreal.SceneComponent)}


def setup(w, pc, pawn):
    sun = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.DirectionalLight)[0].get_component_by_class(unreal.DirectionalLightComponent)
    S["yaw"] = sun.get_world_rotation().yaw
    C = comps(pawn); r = C.get("MatterConverterRoot")
    if r is None: log("no converter root", list(C)[:60]); return
    log("root parent", r.get_attach_parent().get_name(), r.get_attach_socket_name(), "scale", r.get_editor_property("relative_scale3d").to_tuple(), "visible", r.is_visible())
    for k in r.get_children_components(False):
        m = k.static_mesh.get_name() if isinstance(k, unreal.StaticMeshComponent) and k.static_mesh else k.get_name()
        if m in ("SM_Grip", "SM_Body", "MatterConverterMuzzle"):
            log(m, k.get_editor_property("relative_location").to_tuple(), k.get_editor_property("relative_rotation").to_tuple(),
                k.get_material(0).get_name() if isinstance(k, unreal.StaticMeshComponent) else "")
        if isinstance(k, unreal.StaticMeshComponent): k.prestream_textures(60.0, True)
    S["root"] = r


def stage(w, pc, pawn):
    rigs = unreal.GameplayStatics.get_all_actors_of_class(w, unreal.AstrosolSkyRig)
    for r in rigs: r.set_actor_tick_enabled(False)
    here = pawn.get_actor_location(); x, y = here.x + 2500, here.y + 1500
    h = unreal.SystemLibrary.line_trace_single(w, V(x, y, here.z + 5000), V(x, y, here.z - 8000), unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [pawn], unreal.DrawDebugTrace.NONE, True)
    z = h.to_tuple()[4].z if h else here.z
    log("stage", x, y, z, bool(h))
    S["at"] = V(x, y, z + 170)
    S["parts"] = [unreal.GameplayStatics.get_all_actors_with_tag(w, "cv_" + n)[0] for n in PARTS]
    S["mids"] = []
    for a in S["parts"]:
        a.set_actor_enable_collision(False); m = a.static_mesh_component; m.prestream_textures(60.0, True)
        S["mids"].append(m.create_dynamic_material_instance(0, m.get_material(0)))
    pawn.set_actor_hidden_in_game(True); pawn.set_actor_enable_collision(False)
    pawn.character_movement.set_movement_mode(unreal.MovementMode.MOVE_NONE)


def apply(w, pc):
    n, dy, off, params = SHOTS[S["i"]]
    # The camera looks along the sun's yaw plus dy; the tool keeps its side toward the camera.
    t = unreal.Transform(S["at"], unreal.Rotator(roll=0, pitch=0, yaw=S["yaw"] + dy - 90), V(1, 1, 1))
    for a in S["parts"]: a.set_actor_transform(t, False, True)
    for m in S["mids"]:
        for k, v in params.items(): m.set_scalar_parameter_value(k, v)
    at = t.transform_location(V(-2, 0, 2)); loc = t.transform_location(V(*off))
    cam = unreal.GameplayStatics.get_all_actors_with_tag(w, "cv_cam")[0]
    cam.set_actor_location_and_rotation(loc, unreal.MathLibrary.find_look_at_rotation(loc, at), False, True)
    cam.camera_component.set_field_of_view(50); pc.set_view_target_with_blend(cam, 0.0)
    pc.get_controlled_pawn().set_actor_location(loc, False, True)


def place(w, pc): pass


def tick(dt):
    try:
        el = time.time() - S["t"]
        if time.time() - S["start"] > 240: log("timeout"); return finish()
        w = ues.get_game_world()
        if w is None: return
        pc = unreal.GameplayStatics.get_player_controller(w, 0)
        if pc is None or pc.get_controlled_pawn() is None: return
        st = S["step"]
        if st == 0 and el > 8: cmd(w, "slomo 20"); go(1)
        elif st == 1 and el > 5: cmd(w, "slomo 1"); setup(w, pc, pc.get_controlled_pawn()); stage(w, pc, pc.get_controlled_pawn()); go(2)
        elif st == 2:
            if S["i"] >= len(SHOTS): return finish()
            apply(w, pc); go(5)
        elif st == 5 and el > 1.5: place(w, pc); go(3)
        elif st == 3 and el > (6 if S["i"] == 0 else 3):
            p = os.path.join(OUTDIR, "{}_{}.png".format(SHOTS[S["i"]][0], TAG)).replace("\\", "/")
            cmd(w, 'HighResShot 1280x720 filename="{}"'.format(p)); go(4)
        elif st == 4 and el > 1.5: S["i"] += 1; go(2)
    except Exception:
        log(traceback.format_exc()); finish()


unreal.EditorPythonScripting.set_keep_python_script_alive(True)
S["h"] = unreal.register_slate_post_tick_callback(tick)
les.editor_request_begin_play()
