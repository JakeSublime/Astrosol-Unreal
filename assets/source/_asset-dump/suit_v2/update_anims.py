"""Rewrite the bone tracks of the existing A_SuitV2 clips in place, so blend spaces keep their references."""
import os, json, traceback
from datetime import datetime
import unreal

PROJECT = os.path.abspath(unreal.Paths.project_dir())
WORK = os.path.join(PROJECT, "temp", "_asset-dump", "suit_v2")
FOLDER = "/Game/Astrosol/Equipment/SuitV2/Animations"
EAL = unreal.EditorAssetLibrary
EXT = unreal.AnimPoseExtensions
OUT = []


def fail(what, why):
    line = "{} | {} | where=update_anims | why={}".format(datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), what, why)
    with open(os.path.join(PROJECT, "temp", "game.log"), "a", encoding="utf-8") as f: f.write(line + "\n")
    OUT.append(line)


def pose(a, k): return EXT.get_anim_pose_at_time(a, k / 30.0, unreal.AnimPoseEvaluationOptions())


def main():
    data = json.load(open(os.path.join(WORK, "tracks.json")))
    # Confirm the track axes match what the importer produced before touching anything.
    a = EAL.load_asset(FOLDER + "/A_SuitV2_idle"); c = data["idle"]; p = pose(a, c["k"])
    for b in ("pelvis", "head", "hand_l", "calf_r"):
        t, q = c["tracks"][b]; t = t[min(c["k"], len(t) - 1)]; q = q[min(c["k"], len(q) - 1)]
        g = EXT.get_bone_pose(p, b, unreal.AnimPoseSpaces.LOCAL)
        dt = max(abs(u - v) for u, v in zip(g.translation.to_tuple(), t))
        dq = 1 - abs(sum(u * v for u, v in zip((g.rotation.x, g.rotation.y, g.rotation.z, g.rotation.w), q)))
        OUT.append("axes {} {} {}".format(b, dt, dq))
        if dt > .05 or dq > 1e-4: raise RuntimeError("track axes differ on " + b)
    one = unreal.Vector(1, 1, 1); worst = 0
    for name, c in data.items():
        a = EAL.load_asset(FOLDER + "/A_SuitV2_" + name)
        if a is None: raise RuntimeError("missing clip " + name)
        n = c["frames"]
        if abs(a.get_play_length() - (n - 1) / 30.0) > .01: raise RuntimeError("length changed for " + name)
        ctl = a.get_editor_property("controller")
        have = {str(x).lower() for x in unreal.AnimationLibrary.get_animation_track_names(a)}
        ctl.open_bracket("Update suit clip", False)
        for b, (t, q) in c["tracks"].items():
            if b.lower() not in have:
                ctl.add_bone_curve(b, False); OUT.append("added track {} {}".format(name, b))
            T = [unreal.Vector(*v) for v in t]; Q = [unreal.Quat(*v) for v in q]
            if len(T) == 1: T = T * n
            if len(Q) == 1: Q = Q * n
            if not ctl.set_bone_track_keys(b, T, Q, [one] * n, False): raise RuntimeError("keys refused {} {}".format(name, b))
        ctl.close_bracket(False)
        p = pose(a, c["k"])
        err = max(max(abs(u - v) for u, v in zip(EXT.get_bone_pose(p, b, unreal.AnimPoseSpaces.WORLD).translation.to_tuple(), w)) for b, w in c["check"].items())
        worst = max(worst, err)
        if err > .2: raise RuntimeError("clip {} off by {} cm".format(name, err))
        OUT.append("{} err {:.3f}".format(name, err))
    # Fitted right-hand sockets.
    socks = json.load(open(os.path.join(PROJECT, "temp", "art_extras", "suit_v2", "suit_v2_sockets.json")))
    body = EAL.load_asset("/Game/Astrosol/Equipment/SuitV2/Meshes/SK_SuitV2_Body")
    ref = EXT.get_reference_pose(body.get_editor_property("skeleton"))
    for name in ("ToolSocket_R", "HandSocket_R"):
        s = socks[name]
        rot = unreal.MathLibrary.make_rot_from_xz(unreal.Vector(*s["fwd"]), unreal.Vector(*s["up"]))
        want = unreal.Transform(unreal.Vector(*s["pos"]), rot, one)
        bone = EXT.get_ref_bone_pose(ref, s["bone"], unreal.AnimPoseSpaces.WORLD)
        loc = unreal.MathLibrary.make_relative_transform(want, bone)
        so = body.find_socket(name)
        if so is None: raise RuntimeError("missing socket " + name)
        so.modify(); so.set_socket_local_transform(loc)
        got = unreal.MathLibrary.compose_transforms(so.get_socket_local_transform(), bone).translation.to_tuple()
        if max(abs(u - v) for u, v in zip(got, s["pos"])) > .05: raise RuntimeError("socket not moved " + name)
        OUT.append("socket {} on {} at {}".format(name, so.get_outer().get_name(), [round(v, 2) for v in got]))
    for name in data:
        if not EAL.save_asset(FOLDER + "/A_SuitV2_" + name, False): raise RuntimeError("save failed " + name)
    if not EAL.save_loaded_asset(body, False): raise RuntimeError("save failed body")
    EAL.save_loaded_asset(body.get_editor_property("skeleton"), False)
    for bs in ("BS_SuitV2_Locomotion", "BS_SuitV2_WristLocomotion"):
        s = EAL.load_asset(FOLDER + "/" + bs).get_editor_property("sample_data")
        OUT.append("{} {}".format(bs, [x.get_editor_property("animation").get_name() for x in s]))
    OUT.append("done {} clips worst {:.3f} cm".format(len(data), worst))


try: main()
except Exception: fail("Suit v2 animation update failed", traceback.format_exc())
open(os.path.join(WORK, "update_anims.txt"), "w").write("\n".join(OUT))
