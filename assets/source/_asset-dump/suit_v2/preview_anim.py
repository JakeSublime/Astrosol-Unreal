import os, sys, pickle, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, bpy
from mathutils import Vector, Matrix
import suit_common as C
from rig import REST, c2b, FLIP, SOCK, xf

args = sys.argv[sys.argv.index('--') + 1:]
mode = args[0]; names = args[1:]
M = pickle.load(open(os.path.join(C.WORK, 'suit.pkl'), 'rb'))['meshes']
CL = pickle.load(open(os.path.join(C.WORK, 'clips.pkl'), 'rb'))
CV = pickle.load(open(os.path.join(C.WORK, 'conv.pkl'), 'rb'))
OUT = os.path.join(C.WORK, 'anim_prev'); os.makedirs(OUT, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene; sc.render.engine = 'BLENDER_WORKBENCH'
sh = sc.display.shading; sh.light = 'STUDIO'; sh.color_type = 'VERTEX'; sh.show_cavity = True; sh.show_shadows = True; sh.shadow_intensity = .3
sc.display.light_direction = (.4, -.5, .8)
sc.view_settings.view_transform = 'Standard'
w = bpy.data.worlds.new('w'); sc.world = w; w.color = (.25, .27, .3)
TRIM = {'metal': (.3, .3, .32), 'dark': (.05, .05, .05), 'rubber': (.03, .03, .03), 'rib': (.05, .05, .05), 'strap': (.06, .06, .07), 'screen': (.1, .8, .3),
        'l07': (.6, .3, .2), 'lexo': (.55, .55, .5), 'green': (.1, 1, .2), 'amber': (1, .5, .1), 'cyan': (.2, .7, 1), 'red': (1, .1, .1), 'patch': (.05, .1, .3)}


def trimcol(uv):
    out = np.full((len(uv), 3), .08)
    for n, (i, j) in C.TILES.items():
        k = (np.floor(uv[:, 0] * 4) == i) & (np.floor(uv[:, 1] * 4) == j)
        if n in TRIM: out[k] = TRIM[n]
        if n == 'lights':
            for l, (a, b) in C.LIGHTS.items():
                kk = k & (np.floor(uv[:, 0] * 8) % 2 == a) & (np.floor(uv[:, 1] * 8) % 2 == b); out[kk] = TRIM[l]
    return out


def obj(name, P, T, col):
    me = bpy.data.meshes.new(name); me.from_pydata(P.tolist(), [], T.tolist())
    ca = me.color_attributes.new('Col', 'FLOAT_COLOR', 'POINT'); ca.data.foreach_set('color', np.column_stack([col, np.ones(len(P))]).ravel())
    me.color_attributes.active_color = ca
    me.polygons.foreach_set('use_smooth', [True] * len(T))
    o = bpy.data.objects.new(name, me); sc.collection.objects.link(o); return o


OBJ = []
for name, ms in M.items():
    if name in ('VisorGlass', 'CrackLight', 'CrackHeavy'): continue
    for m, d in ms.items():
        col = d['C'].copy()
        if m == 'Trim': col = col * trimcol(d['UV'])
        if m == 'WristScreen': col[:] = (.02, .12, .08)
        if m == 'VisorOuter': col[:] = (.03, .025, .02)
        if m == 'VisorShade': col[:] = (.6, .35, .05)
        T = d['T']
        if m == 'VisorShade':
            OBJ.append(('shadeedge', obj('edge', d['P'], T[:44], col), d))
        OBJ.append((name, obj(name + m, d['P'], T, col), d))
# converter in char space
b, p, f, u = SOCK['ToolSocket_R']; r = np.cross(f, u)
cp, ct, o_ = [], [], 0
for k, (P, T) in CV.items():
    cp.append(p + P[:, :1] * f + P[:, 1:2] * r + P[:, 2:] * u); ct.append(T + o_); o_ += len(P)
# grip stand-in
g0, g1 = np.array([-.16, -.007, -.01]), np.array([-.08, -.007, .035])
for s in np.linspace(0, 1, 2):
    pass
ax = (g1 - g0) / np.linalg.norm(g1 - g0); e1 = np.array([0, 1, 0.]); e2 = np.cross(ax, e1)
ring = [g + .018 * (math.cos(a) * e1 + math.sin(a) * e2) for g in (g0, g1) for a in np.linspace(0, 6.28, 8, endpoint=False)]
P = np.array(ring); cp.append(p + P[:, :1] * f + P[:, 1:2] * r + P[:, 2:] * u)
ct.append(np.array([(i, (i + 1) % 8, 8 + i) for i in range(8)] + [((i + 1) % 8, 8 + (i + 1) % 8, 8 + i) for i in range(8)]) + o_)
CP = np.concatenate(cp); conv = obj('conv', CP, np.concatenate(ct), np.full((len(CP), 3), .12))

# ground checker
n = 16; gp, gt, gc = [], [], []
for i in range(-n, n):
    for j in range(-n, n):
        k = len(gp); s = .5
        gp += [(i * s, j * s, 0), (i * s + s, j * s, 0), (i * s + s, j * s + s, 0), (i * s, j * s + s, 0)]; gt += [(k, k + 1, k + 2), (k, k + 2, k + 3)]
        gc += [(.2, .2, .21) if (i + j) % 2 else (.28, .28, .29)] * 4
obj('ground', np.array(gp), np.array(gt), np.array(gc))

cd = bpy.data.cameras.new('c'); cam = bpy.data.objects.new('c', cd); sc.collection.objects.link(cam); sc.camera = cam


def pose(G):
    for name, o, d in OBJ:
        P = np.zeros_like(d['P']); W = d['W'] / d['W'].sum(1, keepdims=True); Pc = c2b(d['P'])
        for i, bn in enumerate(d['bones']):
            R_, t_ = G[bn]; P += W[:, i:i + 1] * ((Pc - REST[bn]) @ R_.T + t_)
        o.data.vertices.foreach_set('co', c2b(P).ravel()); o.data.update()
    R_, t_ = G['hand_r']; conv.data.vertices.foreach_set('co', c2b((CP - REST['hand_r']) @ R_.T + t_).ravel()); conv.data.update()


def view(G, kind, clip):
    fp = kind == 'fp'
    for name, o, d in OBJ:
        hide = (fp and name in ('Body', 'VisorOuter', 'VisorShade')) or (not fp and name == 'shadeedge')
        o.hide_render = hide
    conv.hide_render = not clip.startswith('hold_tool')
    if fp:
        R_, t_ = G['camera']; f = c2b(R_ @ [0, 1, 0]); up = c2b(R_ @ [0, 0, 1]); rt = np.cross(f, up)
        m = Matrix(((rt[0], up[0], -f[0], 0), (rt[1], up[1], -f[1], 0), (rt[2], up[2], -f[2], 0), (0, 0, 0, 1)))
        m.translation = Vector(c2b(t_)); cam.matrix_world = m; cd.angle = math.radians(90); cd.clip_start = .05
    else:
        loc, at, fov = {'tp': ((2.6, 3.4, 1.5), (0, .2, .85), 50), 'sd': ((4.2, .3, 1.0), (0, .3, .85), 50), 'cl': ((.9, 1.3, 1.7), (.15, .4, 1.45), 35),
                        'hd': ((-1.0, 1.4, 1.8), (0, .15, 1.55), 35)}[kind]
        L, T = Vector(c2b(np.array(loc))), Vector(c2b(np.array(at)))
        cam.location = L; cam.rotation_euler = (T - L).to_track_quat('-Z', 'Y').to_euler(); cd.angle = math.radians(fov); cd.clip_start = .1


def render(path, res):
    sc.render.resolution_x, sc.render.resolution_y = res; sc.render.filepath = path; bpy.ops.render.render(write_still=True)


def load(p):
    i = bpy.data.images.load(p); a = np.empty(i.size[0] * i.size[1] * 4, 'f'); i.pixels.foreach_get(a); s = tuple(i.size); bpy.data.images.remove(i)
    return a.reshape(s[1], s[0], 4)


for spec in names:
    clip, _, kinds = spec.partition(':'); kinds = (kinds or 'tp,fp').split(',')
    fr = CL[clip][0]
    if mode == 'sheet':
        idx = np.linspace(0, len(fr) - 1, 6).astype(int) if len(fr) > 8 else [0]
        rows = []
        for k in kinds:
            row = []
            for i in idx:
                pose(fr[i]); view(fr[i], k, clip); pth = os.path.join(OUT, '_t.png'); render(pth, (320, 180) if k == 'fp' else (240, 240) if len(kinds) == 1 else (320, 180))
                row.append(load(pth))
            rows.append(np.concatenate(row, 1))
        img = np.concatenate(rows[::-1], 0)
        im = bpy.data.images.new('s', img.shape[1], img.shape[0]); im.pixels.foreach_set(img.ravel())
        im.filepath_raw = os.path.join(OUT, clip + '.png'); im.file_format = 'PNG'; im.save()
    else:
        d = os.path.join(OUT, clip); os.makedirs(d, exist_ok=True)
        for i in range(0, len(fr) - (1 if CL[clip][1] else 0)):
            pose(fr[i]); parts = []
            for k in kinds:
                view(fr[i], k, clip); pth = os.path.join(OUT, '_t.png'); render(pth, (640, 360)); parts.append(load(pth))
            img = np.concatenate(parts, 1)
            im = bpy.data.images.new('s', img.shape[1], img.shape[0]); im.pixels.foreach_set(img.ravel())
            im.filepath_raw = os.path.join(d, '%04d.png' % i); im.file_format = 'PNG'; im.save(); bpy.data.images.remove(im)
