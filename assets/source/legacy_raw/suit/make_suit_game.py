"""Split the rigged suit into body, arm, leg, and head pieces for Unreal.

The first-person camera sits in the torso. The game hides SuitBody and still
draws SuitArmL, SuitArmR, SuitLegL, SuitLegR, and the helmet pieces. Every
piece stays on SuitRig, so one pose drives the whole suit.
"""
import os
import sys

import bmesh
import bpy

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from quantize_maps import quantize_glb_png16

PROJECT = r"L:\GitHub Projects\Astrosol Unreal Main"
SRC = os.path.join(PROJECT, "assets", "art", "equipment", "suit", "suit_with_helmet_rig.glb")
BACKUP = os.path.join(PROJECT, "temp", "_asset-dump", "suit", "backup", "suit_with_helmet_rig.glb")
WORK = os.path.join(PROJECT, "temp", "_asset-dump", "suit")
BLEND = os.path.join(WORK, "raw", "suit_game.blend")
GLB = SRC

BODY_MESHES = ("SuitHard", "SuitSoft", "SuitMetal", "SuitRubber")
HELMET_MESHES = (
    "HelmetRing",
    "HelmetFloor",
    "VisorGlass",
    "VisorShade",
    "CrackLight",
    "CrackHeavy",
)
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
PARTS = {
    "SuitBody": {"Root", "Hips", "Spine", "Chest", "Neck"},
    "SuitArmL": {"Shoulder.L", "UpperArm.L", "Forearm.L", "Hand.L"},
    "SuitArmR": {"Shoulder.R", "UpperArm.R", "Forearm.R", "Hand.R"},
    "SuitLegL": {"Thigh.L", "Shin.L", "Foot.L"},
    "SuitLegR": {"Thigh.R", "Shin.R", "Foot.R"},
}
SOCKETS = ("CameraSocket", "HandSocket.R", "ToolSocket.R")


def say(msg):
    print(msg, flush=True)


def bone_of(obj, vert):
    hits = []
    for group in obj.vertex_groups:
        try:
            weight = group.weight(vert.index)
        except RuntimeError:
            continue
        if weight > 0.0:
            hits.append((group.name, weight))
    if len(hits) != 1:
        raise RuntimeError("%s vert %d has %d weights" % (obj.name, vert.index, len(hits)))
    return hits[0][0]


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


def skin_to_head(obj, arm):
    world = obj.matrix_world.copy()
    obj.parent = None
    obj.matrix_world = world
    obj.vertex_groups.clear()
    group = obj.vertex_groups.new(name="Head")
    group.add(list(range(len(obj.data.vertices))), 1.0, "REPLACE")
    ensure_armature(obj, arm)
    say("skinned %s to Head verts %d" % (obj.name, len(obj.data.vertices)))


def delete_verts_outside(obj, keep_bones):
    doomed = [vert.index for vert in obj.data.vertices if bone_of(obj, vert) not in keep_bones]
    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.verts.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[bm.verts[index] for index in doomed], context="VERTS")
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def duplicate_part(src, part_name, keep_bones, arm):
    dup = src.copy()
    dup.data = src.data.copy()
    dup.name = "%s_%s" % (src.name, part_name)
    bpy.context.scene.collection.objects.link(dup)
    delete_verts_outside(dup, keep_bones)
    if len(dup.data.vertices) == 0:
        bpy.data.objects.remove(dup, do_unlink=True)
        return None
    ensure_armature(dup, arm)
    say("part %s verts %d" % (dup.name, len(dup.data.vertices)))
    return dup


def join_named(name, objects, arm):
    objects = [obj for obj in objects if obj is not None]
    if not objects:
        raise RuntimeError("suit game missing pieces for %s" % name)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    if len(objects) > 1:
        bpy.ops.object.join()
    joined = bpy.context.view_layer.objects.active
    joined.name = name
    if joined.data:
        joined.data.name = name
    ensure_armature(joined, arm)
    say(
        "joined %s verts %d mats %s"
        % (
            name,
            len(joined.data.vertices),
            [slot.material.name if slot.material else "-" for slot in joined.material_slots],
        )
    )
    return joined


def save_blend(path):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if os.path.exists(path):
        old = path + ".old"
        if os.path.exists(old):
            os.remove(old)
        os.replace(path, old)
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=path)
    say("saved %s" % path)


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
            raise RuntimeError("suit game missing socket %s" % sock_name)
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
    source = BACKUP if os.path.isfile(BACKUP) else SRC
    if not os.path.isfile(source):
        raise RuntimeError("suit game missing source %s" % source)

    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=source)

    arm = bpy.data.objects.get("SuitRig")
    if arm is None:
        raise RuntimeError("suit game missing SuitRig")

    ico = bpy.data.objects.get("Icosphere")
    if ico is not None:
        bpy.data.objects.remove(ico, do_unlink=True)
        say("removed Icosphere")

    source_counts = {}
    for mesh_name in BODY_MESHES:
        obj = bpy.data.objects.get(mesh_name)
        if obj is None:
            raise RuntimeError("suit game missing %s" % mesh_name)
        source_counts[mesh_name] = len(obj.data.vertices)

    built = {part: [] for part in PARTS}
    for mesh_name in BODY_MESHES:
        src = bpy.data.objects[mesh_name]
        for part_name, bones in PARTS.items():
            built[part_name].append(duplicate_part(src, part_name, bones, arm))

    for mesh_name in BODY_MESHES:
        bpy.data.objects.remove(bpy.data.objects[mesh_name], do_unlink=True)

    parts = []
    for part_name in PARTS:
        parts.append(join_named(part_name, built[part_name], arm))

    kept = 0
    for part in parts:
        kept += len(part.data.vertices)
    expected = sum(source_counts.values())
    if kept != expected:
        raise RuntimeError("suit game split verts %d expected %d" % (kept, expected))
    say("split verts %d" % kept)

    for mesh_name in HELMET_MESHES:
        obj = bpy.data.objects.get(mesh_name)
        if obj is None:
            raise RuntimeError("suit game missing %s" % mesh_name)
        ensure_armature(obj, arm)

    for mesh_name in LEAK_MESHES:
        obj = bpy.data.objects.get(mesh_name)
        if obj is None:
            raise RuntimeError("suit game missing %s" % mesh_name)
        obj.hide_set(False)
        obj.hide_render = False
        skin_to_head(obj, arm)

    for crack_name in ("CrackLight", "CrackHeavy"):
        crack = bpy.data.objects[crack_name]
        crack.hide_render = True
        crack.hide_set(True)

    save_blend(BLEND)
    export_glb(GLB, arm)
    say("suit game done")


if __name__ == "__main__":
    main()
