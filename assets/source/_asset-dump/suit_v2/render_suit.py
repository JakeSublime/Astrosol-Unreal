import os, sys, pickle, math, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, bpy
from mathutils import Vector, Matrix
import suit_common as C

args = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
final = 'final' in args
OUT = os.path.join(C.EXTRA, 'preview') if final else os.path.join(C.WORK, 'preview')
S = pickle.load(open(os.path.join(C.WORK, 'suit.pkl'), 'rb'))
D = json.load(open(os.path.join(C.WORK, 'manny.json')))
B = {b['name']: np.array([b['w']['t'][0], -b['w']['t'][1], b['w']['t'][2]]) / 100 for b in D['bones']}
PAR = {b['name']: b['parent'] for b in D['bones']}
PAR.update({'helmet': 'head', 'sunshade': 'helmet', 'camera': 'helmet'})
B['helmet'] = np.array([0, -.025, 1.695]); B['sunshade'] = np.array([0, -.02, 1.695]); B['camera'] = B['helmet']

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene


def img(n, data=False):
    i = bpy.data.images.load(os.path.join(C.TEX, 'T_SuitV2_%s.png' % n), check_existing=True)
    if data: i.colorspace_settings.name = 'Non-Color'
    return i


def mat(n):
    m = bpy.data.materials.new(n); m.use_nodes = True; nt = m.node_tree; b = nt.nodes['Principled BSDF']
    if n in ('Fabric', 'Shell', 'Trim'):
        def tx(s, d=False):
            t = nt.nodes.new('ShaderNodeTexImage'); t.image = img(n + '_' + s, d); return t
        a, nm, o = tx('A'), tx('N', 1), tx('ORM', 1)
        vc = nt.nodes.new('ShaderNodeVertexColor'); vc.layer_name = 'Col'
        mx = nt.nodes.new('ShaderNodeMix'); mx.data_type = 'RGBA'; mx.blend_type = 'MULTIPLY'; mx.inputs[0].default_value = 1
        nt.links.new(a.outputs[0], mx.inputs[6]); nt.links.new(vc.outputs[0], mx.inputs[7]); nt.links.new(mx.outputs[2], b.inputs['Base Color'])
        sp = nt.nodes.new('ShaderNodeSeparateColor'); nt.links.new(o.outputs[0], sp.inputs[0])
        nt.links.new(sp.outputs[1], b.inputs['Roughness']); nt.links.new(sp.outputs[2], b.inputs['Metallic'])
        nn = nt.nodes.new('ShaderNodeNormalMap'); nt.links.new(nm.outputs[0], nn.inputs['Color']); nt.links.new(nn.outputs[0], b.inputs['Normal'])
        if n == 'Trim':
            nt.links.new(a.outputs[0], b.inputs['Emission Color'])
            mu = nt.nodes.new('ShaderNodeMath'); mu.operation = 'MULTIPLY'; mu.inputs[1].default_value = 2.5
            nt.links.new(sp.outputs[0], mu.inputs[0]); nt.links.new(mu.outputs[0], b.inputs['Emission Strength'])
    else:
        b.inputs['Base Color'].default_value = (.035, .026, .016, 1); b.inputs['Roughness'].default_value = .05
        b.inputs['Metallic'].default_value = 1.0; b.inputs['Coat Weight'].default_value = 1
    return m


MAT = {n: mat(n) for n in ('Fabric', 'Shell', 'Trim', 'VisorOuter')}


def rot(axis, deg, piv):
    return np.array(Matrix.Translation(Vector(piv)) @ Matrix.Rotation(math.radians(deg), 4, Vector(axis)) @ Matrix.Translation(-Vector(piv)))


def pose_mats(pose):
    G = {}
    def get(b):
        if b in G: return G[b]
        M = get(PAR[b]) if PAR.get(b) in B else np.eye(4)
        for ax, dg in pose.get(b, []): M = M @ rot(ax, dg, B[b])
        G[b] = M; return M
    for b in B: get(b)
    return G


def make(pose={}, only=None):
    for o in [o for o in bpy.data.objects if o.get('suit')]: bpy.data.objects.remove(o)
    G = pose_mats(pose)
    for name, ms in S['meshes'].items():
        if only and name not in only: continue
        for m, d in ms.items():
            if m not in MAT: continue
            P = np.zeros_like(d['P']); N = np.zeros_like(d['P']); W = d['W'] / d['W'].sum(1, keepdims=True)
            for i, b in enumerate(d['bones']):
                P += W[:, i:i + 1] * (d['P'] @ G[b][:3, :3].T + G[b][:3, 3]); N += W[:, i:i + 1] * (d['N'] @ G[b][:3, :3].T)
            me = bpy.data.meshes.new(name); me.from_pydata(P.tolist(), [], d['T'].tolist())
            me.uv_layers.new().data.foreach_set('uv', d['UV'][d['T'].ravel()].ravel())
            ca = me.color_attributes.new('Col', 'FLOAT_COLOR', 'POINT'); ca.data.foreach_set('color', np.column_stack([d['C'], np.ones(len(P))]).ravel())
            me.polygons.foreach_set('use_smooth', [True] * len(d['T'])); me.normals_split_custom_set_from_vertices(N.tolist())
            me.materials.append(MAT[m]); me.update()
            o = bpy.data.objects.new(name, me); o['suit'] = 1; sc.collection.objects.link(o)
    return G


sc.render.engine = 'CYCLES'; sc.cycles.samples = 64 if final else 16; sc.cycles.use_denoising = True
try:
    pr = bpy.context.preferences.addons['cycles'].preferences
    for t in ('OPTIX', 'CUDA'):
        pr.compute_device_type = t; pr.get_devices()
        if any(d.type == t for d in pr.devices):
            for d in pr.devices: d.use = True
            sc.cycles.device = 'GPU'; break
except Exception as e: print(e)
sc.view_settings.view_transform = 'AgX'; sc.view_settings.look = 'AgX - Medium High Contrast'
w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True
bg = w.node_tree.nodes['Background']; bg.inputs[0].default_value = (.75, .78, .82, 1); bg.inputs[1].default_value = .6
bpy.ops.mesh.primitive_plane_add(size=40); fl = bpy.context.object
fm = bpy.data.materials.new('f'); fm.use_nodes = True; fm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (.5, .52, .55, 1)
fm.node_tree.nodes['Principled BSDF'].inputs['Roughness'].default_value = .6; fl.data.materials.append(fm)
rig = bpy.data.objects.new('rig', None); sc.collection.objects.link(rig)
for loc, e, s in (((2.5, -3, 3.5), 500, 2.5), ((-3, -2, 1.5), 150, 3), ((-1.5, 3, 3), 400, 2)):
    l = bpy.data.lights.new('l', 'AREA'); l.energy = e; l.size = s; o = bpy.data.objects.new('l', l); sc.collection.objects.link(o)
    o.location = loc; o.rotation_euler = (Vector((0, 0, 1)) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler(); o.parent = rig
cd = bpy.data.cameras.new('c'); cam = bpy.data.objects.new('c', cd); sc.collection.objects.link(cam); sc.camera = cam


def shot(name, az, tgt=(0, 0, .95), dist=5.2, el=5, lens=85, res=(800, 1100), fov=None, look=None):
    if len(args) and not final and name not in args: return
    a, e = math.radians(az), math.radians(el); t = Vector(tgt)
    if look is None:
        cam.location = t + Vector((math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e))) * dist
        rig.rotation_euler[2] = a; cd.lens = lens; cd.clip_start = .05
    else:
        cam.location = t; t = t + Vector(look); cd.angle = math.radians(fov); cd.clip_start = .03; rig.rotation_euler[2] = 0
    cam.rotation_euler = (t - cam.location).to_track_quat('-Z', 'Y').to_euler()
    k = 1.5 if final else 1
    sc.render.resolution_x, sc.render.resolution_y = int(res[0] * k), int(res[1] * k)
    sc.render.filepath = os.path.join(OUT, name + '.png'); bpy.ops.render.render(write_still=True)


def relax():
    return {'upperarm_l': [((0, 1, 0), 18)], 'upperarm_r': [((0, 1, 0), -18)], 'lowerarm_l': [((1, 0, 0), 15)], 'lowerarm_r': [((1, 0, 0), 15)]}


make(relax())
shot('front', -28); shot('side', -90); shot('back', 150); shot('torso', -25, (0, -.05, 1.45), 2.6, 5, res=(900, 900))
shot('arm_left', 55, (.33, -.08, 1.12), 2.0, 8, res=(900, 900))
shot('arm_right', -60, (-.33, -.08, 1.12), 2.0, 8, res=(900, 900))

X_, Y_, Z_ = (1, 0, 0), (0, 1, 0), (0, 0, 1)
P = {'spine_03': [(X_, 10)], 'thigh_l': [(X_, -65)], 'calf_l': [(X_, 80)], 'thigh_r': [(X_, 5)], 'calf_r': [(X_, 12)], 'foot_r': [(X_, -15)],
     'upperarm_r': [(X_, -30), (Y_, -20)], 'lowerarm_r': [(X_, -55)], 'upperarm_l': [(Y_, 20)], 'lowerarm_l': [(X_, -50), (Z_, -30)], 'head': [(Z_, 20)]}
for sd in 'lr':
    k = B['index_01_' + sd] - B['pinky_01_' + sd]; k /= np.linalg.norm(k)
    for f in ('index', 'middle', 'ring', 'pinky'):
        for i in (1, 2, 3): P['%s_0%d_%s' % (f, i, sd)] = [(tuple(k), 50 if sd == 'r' else -50)]
if final or 'pose' in args or not args:
    make(P); shot('pose', -50, (0, -.1, .95), 5.4)
if final or 'inside' in args or not args:
    make({'upperarm_r': [(X_, -70), (Y_, -22)], 'lowerarm_r': [(X_, -35)], 'upperarm_l': [(X_, -70), (Y_, 22)], 'lowerarm_l': [(X_, -35)]},
         only=('Helmet', 'ArmL', 'ArmR', 'LegL', 'LegR'))
    shot('inside', 0, (0, -.045, 1.695), res=(1280, 720), fov=110, look=(0, -1, 0))
