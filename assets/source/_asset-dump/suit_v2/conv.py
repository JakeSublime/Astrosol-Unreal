import bpy, json, os, sys, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import suit_common as C
D = json.load(open(os.path.join(C.WORK, 'manny.json')))['conv']
cv = {a: np.array(b) for a, b in D.items()}
nz = lambda v: v / np.linalg.norm(v)
lo = np.min([c - e for c, e in cv.values()], 0); hi = np.max([c + e for c, e in cv.values()], 0)
ctr = (lo + hi) / 2; sc = 32 / (hi - lo).max() / 100
X = nz(cv['SM_Nozzle'][0] - cv['SM_Pommel'][0]); Z = cv['SM_ChargeWindow'][0] - cv['SM_Body'][0]; Z = nz(Z - X * Z.dot(X)); Y = np.cross(Z, X)
R = np.array([X, Y, Z])
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=os.path.join(C.PROJECT, r"temp\_asset-dump\matter converter\finished\matter_converter.glb"))
out = {}
for o in bpy.data.objects:
    if o.type != 'MESH': continue
    me = o.data; me.calc_loop_triangles()
    V = np.array([o.matrix_world @ v.co for v in me.vertices]) * [100, -100, 100]
    T = np.array([t.vertices[:] for t in me.loop_triangles])
    P = (V - ctr) @ R.T * sc
    out[o.name] = (P, T)
    print('C', o.name, P.min(0).round(3), P.max(0).round(3), P.mean(0).round(3))
    if o.name == 'Grip':
        for z in np.linspace(P[:, 2].min(), P[:, 2].max(), 8)[1:-1]:
            s = P[abs(P[:, 2] - z) < .008]
            if len(s): print('C  grip z', round(z, 3), s.min(0).round(3), s.max(0).round(3))
import pickle; pickle.dump(out, open(os.path.join(C.WORK, 'conv.pkl'), 'wb'))

