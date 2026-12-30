"""Write the clips to a glTF and build the oxygen leak effect."""
import os, sys, json, struct, pickle, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import suit_common as C
from rig import *

ANIM = os.path.join(C.ART, 'animations'); os.makedirs(ANIM, exist_ok=True)
SW = np.array([[1, 0, 0], [0, 0, 1], [0, 1, 0.]])
C2U = np.diag([-1., 1, 1])


class Glb:
    def __init__(s): s.buf = bytearray(); s.views = []; s.accs = []
    def acc(s, a, ct, ty, target=None, mm=False):
        a = np.ascontiguousarray(a)
        while len(s.buf) % 4: s.buf.append(0)
        v = {'buffer': 0, 'byteOffset': len(s.buf), 'byteLength': a.nbytes}
        if target: v['target'] = target
        s.buf.extend(a.tobytes()); s.views.append(v)
        d = {'bufferView': len(s.views) - 1, 'componentType': ct, 'count': len(a), 'type': ty}
        if mm:
            b = a.reshape(len(a), -1); d['min'] = b.min(0).tolist(); d['max'] = b.max(0).tolist()
        s.accs.append(d); return len(s.accs) - 1
    def f(s, a, ty, **k): return s.acc(np.asarray(a, 'f4'), 5126, ty, **k)
    def save(s, path, **doc):
        doc.update({'asset': {'version': '2.0', 'generator': 'Astrosol suit v2'}, 'scene': 0, 'accessors': s.accs, 'bufferViews': s.views, 'buffers': [{'byteLength': len(s.buf)}]})
        js = json.dumps(doc).encode(); js += b' ' * (-len(js) % 4); s.buf += b'\0' * (-len(s.buf) % 4)
        with open(path, 'wb') as f:
            f.write(struct.pack('<III', 0x46546C67, 2, 28 + len(js) + len(s.buf)))
            f.write(struct.pack('<II', len(js), 0x4E4F534A) + js); f.write(struct.pack('<II', len(s.buf), 0x004E4942) + bytes(s.buf))


def to_g(G, n):
    Rd, p = G[n]
    return SW @ (C2U @ Rd @ C2U @ UER[n]) @ SW, SW @ (C2U @ p)


def local(G):
    W = {n: to_g(G, n) for n in NAMES}; out = {}
    for n in NAMES:
        R_, t = W[n]; p = PAR[n]
        if p: PR, pt = W[p]; t = PR.T @ (t - pt); R_ = PR.T @ R_
        out[n] = (R_, t)
    return out


def export(src='clips.pkl', dst='suit_v2_anims.glb', js='clips.json'):
    CL = pickle.load(open(os.path.join(C.WORK, src), 'rb'))
    g = Glb(); idx = {n: i for i, n in enumerate(NAMES)}
    rest = {n: (np.eye(3), REST[n]) for n in NAMES}; L0 = local(rest)
    nodes = [{'name': n, 'translation': L0[n][1].tolist(), 'rotation': m2q(L0[n][0]).tolist()} for n in NAMES]
    for n in NAMES:
        if PAR[n]: nodes[idx[PAR[n]]].setdefault('children', []).append(idx[n])
    ibm = []
    for n in NAMES:
        R_, t = to_g(rest, n); M = np.eye(4); M[:3, :3] = R_; M[:3, 3] = t; ibm.append(np.linalg.inv(M).T.ravel())
    skin = {'joints': list(range(len(NAMES))), 'inverseBindMatrices': g.f(ibm, 'MAT4'), 'skeleton': 0}
    # one tiny triangle so importers treat the file as a skinned rig
    prim = {'attributes': {'POSITION': g.f([[0, 0, 0], [.01, 0, 0], [0, .01, 0]], 'VEC3', mm=True),
                           'JOINTS_0': g.acc(np.zeros((3, 4), 'u1'), 5121, 'VEC4'), 'WEIGHTS_0': g.f([[1, 0, 0, 0]] * 3, 'VEC4')}, 'material': 0}
    nodes.append({'name': 'rigproxy', 'mesh': 0, 'skin': 0})
    anims, info = [], {}
    for name, (fr, loop) in CL.items():
        L = [local(G) for G in fr]; N = len(fr)
        tm = g.f(np.arange(N) / 30, 'SCALAR', mm=True); t2 = g.f([0, (N - 1) / 30], 'SCALAR', mm=True)
        sm, ch = [], []
        for n in NAMES:
            q = np.array([m2q(l[n][0]) for l in L]); t = np.array([l[n][1] for l in L])
            for i in range(1, N):
                if q[i] @ q[i - 1] < 0: q[i] = -q[i]
            for path, arr, ty in (('rotation', q, 'VEC4'), ('translation', t, 'VEC3')):
                still = np.abs(arr - arr[0]).max() < 1e-6
                sm.append({'input': t2 if still else tm, 'output': g.f(arr[[0, -1]] if still else arr, ty), 'interpolation': 'LINEAR'})
                ch.append({'sampler': len(sm) - 1, 'target': {'node': idx[n], 'path': path}})
        anims.append({'name': name, 'samplers': sm, 'channels': ch})
        cam = (C2U @ fr[len(fr) // 3]['camera'][1] * 100).round(2).tolist()
        info[name] = {'seconds': round((N - 1) / 30, 3), 'loop': loop, 'check_frame': len(fr) // 3, 'check_cam': cam,
                      'check_hand_l': (C2U @ fr[len(fr) // 3]['hand_l'][1] * 100).round(2).tolist()}
    g.save(os.path.join(ANIM, dst), scenes=[{'nodes': [0, len(NAMES)]}], nodes=nodes, skins=[skin],
           meshes=[{'name': 'rigproxy', 'primitives': [prim]}], materials=[{'name': 'proxy'}], animations=anims)
    json.dump(info, open(os.path.join(C.WORK, js), 'w'), indent=1)
    print('EXPORTED', len(anims))


def leak():
    """Leak effect in socket space: +X points from the crack toward the eye, so -X is outside the glass.
    UV.x = id*2 + u, UV.y = v. 0 is a faint puff just outside the crack, 1-4 are crossed cards of the outward plume, 5-7 are cross-sections of it."""
    P, UV, T = [], [], []
    def card(i, fn, nu=4, nv=8):
        o = len(P)
        for b in range(nv + 1):
            for a in range(nu + 1):
                u, v = a / nu, b / nv; P.append(fn(u, v)); UV.append((i * 2 + .02 + .96 * u, v))
        for b in range(nv):
            for a in range(nu):
                k = o + b * (nu + 1) + a; T.extend([(k, k + 1, k + nu + 2), (k, k + nu + 2, k + nu + 1)])
    card(0, lambda u, v: (-.012, (u - .5) * .05, (v - .5) * .05), 2, 2)
    ax = np.array([-1., 0, 0]); e1 = nz(np.cross(ax, [0, 0, 1.])); e2 = np.cross(ax, e1); o = np.array([-.01, 0, 0])
    for i in range(4):
        a = i * math.pi / 4; sd = e1 * math.cos(a) + e2 * math.sin(a)
        card(i + 1, lambda u, v, sd=sd: tuple(o + ax * .22 * v + sd * (u - .5) * (.015 + .16 * v)))
    # cross-sections keep a soft haze visible when looking straight down the plume
    for i, (dd, r) in enumerate(((.05, .022), (.11, .04), (.18, .06))):
        card(5 + i, lambda u, v, dd=dd, r=r: tuple(o + ax * dd + e1 * (u - .5) * 2 * r + e2 * (v - .5) * 2 * r), 2, 2)
    P = np.array(P) @ SW.T
    g = Glb()
    prim = {'attributes': {'POSITION': g.f(P, 'VEC3', mm=True), 'TEXCOORD_0': g.f(UV, 'VEC2')}, 'indices': g.acc(np.array(T, 'u4').ravel(), 5125, 'SCALAR'), 'material': 0}
    g.save(os.path.join(C.MESH, 'SM_SuitV2_OxygenLeak.glb'), scenes=[{'nodes': [0]}], nodes=[{'name': 'SM_SuitV2_OxygenLeak', 'mesh': 0}],
           meshes=[{'name': 'SM_SuitV2_OxygenLeak', 'primitives': [prim]}], materials=[{'name': 'Leak'}])


if __name__ == '__main__':
    export(); leak()
