import bpy, sys, os, math
from mathutils import Vector
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pod_layout as L

sc = bpy.context.scene
sc.render.engine = 'BLENDER_EEVEE'
sc.render.resolution_x = sc.render.resolution_y = 800
for m in bpy.data.materials:
    if m.name not in ('Glass', 'Smoke'): m.use_backface_culling = True
w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True
w.node_tree.nodes['Background'].inputs[0].default_value = (0.25, 0.27, 0.3, 1)
w.node_tree.nodes['Background'].inputs[1].default_value = 0.8
bpy.ops.mesh.primitive_plane_add(size=30)
gm = bpy.data.materials.new('g'); gm.use_nodes = True
gm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.15, 0.15, 0.15, 1)
bpy.context.object.data.materials.append(gm)
def light(t, e, loc, rot=(0, 0, 0)):
    l = bpy.data.lights.new('l', t); l.energy = e
    o = bpy.data.objects.new('l', l); sc.collection.objects.link(o); o.location = loc; o.rotation_euler = [math.radians(a) for a in rot]
    return o
light('SUN', 3.5, (0, 0, 5), (50, 0, 50))
light('POINT', 150, (0.1, 0, 2.7))
cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera = cam
cam.data.clip_start = 0.02
hatch = bpy.data.objects['SM_DropPod_Hatch']; smoke = bpy.data.objects['SM_DropPod_ThrusterSmoke']
smoke.hide_render = True
home = hatch.location.copy()
def shot(name, loc, tgt, lens=50):
    cam.location = loc; cam.data.lens = lens
    cam.rotation_euler = (Vector(tgt) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    sc.render.filepath = os.path.join(L.WORK, 'preview', name + '.png'); bpy.ops.render.render(write_still=True)
which = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
def want(n): return not which or n in which
if want('front'): shot('front', (6.5, -4.0, 2.6), (0, 0, 1.65))
if want('back'): shot('back', (-5.5, 5.0, 3.0), (0, 0, 1.65))
if want('seat'): shot('seat', L.EYE, (1, -0.1, 1.7), 14)
if want('seat2'): shot('seat2', (0.6, -0.1, 1.9), (-0.5, 0.1, 1.3), 14)
hatch.location = (2.4, 1.5, 0.25); hatch.rotation_euler = (0, math.radians(-75), 0.4)
if want('open'): shot('open', (5.5, -2.2, 2.0), (0.3, 0.2, 1.5), 40)
if want('inside'): shot('inside', (2.4, 0.2, 1.7), (0, 0, 1.45), 35)
