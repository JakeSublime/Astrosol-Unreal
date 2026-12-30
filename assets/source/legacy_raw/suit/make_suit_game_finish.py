"""Finish the game suit: leak bones, leak clip, and Unreal forward."""
import math
import os
import sys

import bpy
import mathutils

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from quantize_maps import quantize_glb_png16

PROJECT = r"L:\GitHub Projects\Astrosol Unreal Main"
BLEND = os.path.join(PROJECT, "temp", "_asset-dump", "suit", "raw", "suit_game.blend")
GLB = os.path.join(PROJECT, "assets", "art", "equipment", "suit", "suit_with_helmet_rig.glb")
LEAK_MESHES = (
    "LeakCore",
    "LeakFace0",
    "LeakFace1",
    "LeakFace2",
    "LeakFace3",
    "LeakJet",
    "LeakMist",
    "LeakPulse0",
    "LeakPulse1",
    "LeakPulse2",
    "LeakPulse3",
    "LeakPulse4",
    "LeakWisp0",
    "LeakWisp1",
    "LeakWisp2",
)
SOCKETS = ("CameraSocket", "HandSocket.R", "ToolSocket.R")
# Blender +Y is authored forward. After glTF/Unreal import the visor sits on -Y.
# A +90 degree yaw makes the imported visor face Unreal +X.
UNREAL_YAW = math.radians(-90.0)


def say(msg):
    print(msg, flush=True)


def ensure_armature(obj, arm):
    obj.parent = arm
    obj.parent_type = "OBJECT"
    mod = None
    for existing in obj.modifiers:
        if existing.type == "ARMATURE":
            mod = existing
            break
    if mod is None:
        mod = obj.modifiers.new("Armature", "ARMATURE")
    mod.object = arm
    mod.use_vertex_groups = True


def add_leak_bones(arm):
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    head = arm.data.edit_bones.get("Head")
    if head is None:
        raise RuntimeError("suit finish missing Head bone")
    for name in LEAK_MESHES:
        obj = bpy.data.objects.get(name)
        if obj is None:
            raise RuntimeError("suit finish missing " + name)
        bone_name = name + "_B"
        bone = arm.data.edit_bones.get(bone_name)
        if bone is None:
            bone = arm.data.edit_bones.new(bone_name)
        world = obj.matrix_world.translation
        local = arm.matrix_world.inverted() @ world
        bone.head = local
        bone.tail = local + mathutils.Vector((0.0, 0.04, 0.0))
        bone.parent = head
        bone.use_deform = True
        say("leak bone %s at %.4f %.4f %.4f" % (name, local.x, local.y, local.z))
    bpy.ops.object.mode_set(mode="OBJECT")


def skin_leak(obj, arm):
    world = obj.matrix_world.copy()
    obj.parent = None
    obj.matrix_world = world
    obj.scale = (1.0, 1.0, 1.0)
    obj.vertex_groups.clear()
    group = obj.vertex_groups.new(name=obj.name + "_B")
    group.add(list(range(len(obj.data.vertices))), 1.0, "REPLACE")
    ensure_armature(obj, arm)
    if obj.animation_data:
        obj.animation_data_clear()


def sample_oxygen_leak():
    action = bpy.data.actions.get("oxygen_leak")
    if action is None:
        raise RuntimeError("suit finish missing oxygen_leak")
    scene = bpy.context.scene
    start, end = [int(v) for v in action.frame_range]
    samples = {name: [] for name in LEAK_MESHES}
    for frame in range(start, end + 1):
        scene.frame_set(frame)
        bpy.context.view_layer.update()
        for name in LEAK_MESHES:
            obj = bpy.data.objects[name]
            samples[name].append((frame, obj.matrix_world.copy()))
    return action, samples


def bake_oxygen_leak(arm, action, samples):
    bone_action = bpy.data.actions.new("oxygen_leak_bones")
    bone_action.use_fake_user = True
    arm.animation_data_create()
    arm.animation_data.action = bone_action
    for name in LEAK_MESHES:
        pose = arm.pose.bones.get(name + "_B")
        if pose is None:
            raise RuntimeError("suit finish missing pose bone " + name + "_B")
        pose.rotation_mode = "QUATERNION"
        for frame, world in samples[name]:
            local = arm.matrix_world.inverted() @ world
            pose.matrix = local
            bpy.context.view_layer.update()
            pose.keyframe_insert("location", frame=frame)
            pose.keyframe_insert("rotation_quaternion", frame=frame)
            pose.keyframe_insert("scale", frame=frame)
        say("baked %s frames %d" % (name, len(samples[name])))

    bpy.data.actions.remove(action)
    bone_action.name = "oxygen_leak"
    arm.animation_data.action = bpy.data.actions.get("hold_item")
    bpy.context.scene.frame_set(1)


def apply_unreal_yaw(arm):
    arm.rotation_mode = "XYZ"
    arm.rotation_euler[2] += UNREAL_YAW
    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True)
    for obj in bpy.data.objects:
        if obj.parent == arm:
            obj.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)
    say("applied Unreal yaw")


def export_glb(path, arm):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in bpy.data.objects:
        if obj.type == "MESH" and obj.name != "Icosphere":
            obj.hide_set(False)
            obj.select_set(True)
    arm.select_set(True)
    for sock_name in SOCKETS:
        sock = bpy.data.objects.get(sock_name)
        if sock is None:
            raise RuntimeError("suit finish missing socket " + sock_name)
        sock.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.gltf(
        filepath=path,
        export_format="GLB",
        use_selection=True,
        export_apply=False,
        export_yup=True,
        export_animations=True,
        export_animation_mode="ACTIONS",
        export_skins=True,
        export_morph=False,
        export_extras=True,
        export_materials="EXPORT",
        export_texcoords=True,
        export_normals=True,
        export_cameras=False,
        export_lights=False,
        export_frame_range=False,
    )
    say("exported %s" % path)
    quantize_glb_png16(path)


def main():
    if not os.path.isfile(BLEND):
        raise RuntimeError("suit finish missing blend " + BLEND)
    bpy.ops.wm.open_mainfile(filepath=BLEND)
    arm = bpy.data.objects.get("SuitRig")
    if arm is None:
        raise RuntimeError("suit finish missing SuitRig")

    action, samples = sample_oxygen_leak()
    for name in LEAK_MESHES:
        obj = bpy.data.objects[name]
        obj.scale = (1.0, 1.0, 1.0)
        if obj.animation_data:
            obj.animation_data_clear()
    bpy.context.view_layer.update()
    add_leak_bones(arm)
    bake_oxygen_leak(arm, action, samples)
    for name in LEAK_MESHES:
        skin_leak(bpy.data.objects[name], arm)
    apply_unreal_yaw(arm)

    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=BLEND)
    export_glb(GLB, arm)
    say("suit finish done")


if __name__ == "__main__":
    main()
