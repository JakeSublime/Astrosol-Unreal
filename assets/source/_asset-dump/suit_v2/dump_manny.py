import unreal, json, os, traceback
W = os.path.join(os.path.abspath(unreal.Paths.project_dir()), "temp", "_asset-dump", "suit_v2")
ext = unreal.AnimPoseExtensions
def xf(t):
    q = t.rotation
    return {"t": list(t.translation.to_tuple()), "q": [q.x, q.y, q.z, q.w], "s": list(t.scale3d.to_tuple())}
out = {}
try:
    mesh = unreal.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
    ref = ext.get_reference_pose(mesh.skeleton)
    mod = unreal.SkeletonModifier(); mod.set_skeletal_mesh(mesh)
    bones = []
    for n in mod.get_all_bone_names():
        bones.append({"name": str(n), "parent": str(mod.get_parent_name(n)),
                      "w": xf(mod.get_bone_transform(n, True)), "l": xf(mod.get_bone_transform(n, False))})
    out["bones"] = bones
    out["methods"] = [m for m in dir(unreal.SkeletalMesh) if "socket" in m.lower()] + [m for m in dir(unreal.Skeleton) if "socket" in m.lower()]
    old = unreal.load_asset("/Game/Astrosol/Equipment/Suit/Meshes/SuitBody")
    oref = ext.get_reference_pose(old.skeleton)
    hold = ext.get_anim_pose_at_time(unreal.load_asset("/Game/Astrosol/Equipment/Suit/Animations/A_Suit_hold_tool"), 0.0, unreal.AnimPoseEvaluationOptions())
    out["old"] = {str(n): {"ref": xf(ext.get_ref_bone_pose(oref, n, unreal.AnimPoseSpaces.WORLD)), "hold": xf(ext.get_bone_pose(hold, n, unreal.AnimPoseSpaces.WORLD))} for n in ext.get_bone_names(oref)}
    for p in unreal.EditorAssetLibrary.list_assets("/Game/Astrosol/Equipment/MatterConverter/Meshes", False, False):
        a = unreal.load_asset(p)
        if isinstance(a, unreal.StaticMesh):
            b = a.get_bounds(); out.setdefault("conv", {})[a.get_name()] = [list(b.origin.to_tuple()), list(b.box_extent.to_tuple())]
    for n in ("MI_VisorGlass", "MI_VisorShade", "MI_CrackLight", "MI_CrackHeavy", "MI_HelmetRing", "MI_HelmetFloor"):
        m = unreal.load_asset("/Game/Astrosol/Equipment/Suit/Materials/" + n)
        par = m.get_editor_property("parent")
        out[n] = {"parent": par.get_path_name(), "two": par.get_editor_property("two_sided"), "blend": str(par.get_editor_property("blend_mode")),
                  "tex": [str(t.parameter_info.name) + "=" + t.parameter_value.get_path_name() for t in m.get_editor_property("texture_parameter_values")]}
except Exception:
    out["err"] = traceback.format_exc()
json.dump(out, open(os.path.join(W, "manny.json"), "w"), indent=0)
