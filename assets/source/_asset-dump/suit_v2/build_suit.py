import os, sys, json, struct, math, pickle, traceback
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, bpy
from mathutils import Vector, Matrix, Quaternion
from mathutils.bvhtree import BVHTree
import suit_common as C
import model as MD
from geo import nz


def assemble(parts):
    """-> per material arrays with split normals."""
    out = {}
    for p in parts:
        V = p.v
        tris, tuv = [], []
        for f, t in zip(p.f, p.uv):
            for i in range(1, len(f) - 1):
                tris.append((f[0], f[i], f[i + 1])); tuv.append((t[0], t[i], t[i + 1]))
        T = np.array(tris); UV = np.array(tuv, float)
        fn = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]])
        ar = np.linalg.norm(fn, axis=1); keep = ar > 1e-11
        T, UV, fn = T[keep], UV[keep], fn[keep]
        if not len(T): continue
        # weld by position for smoothing
        _, wid = np.unique(np.round(V, 5), axis=0, return_inverse=True); wid = wid.ravel()
        fnn = nz(fn)
        acc = np.zeros((wid.max() + 1, 3))
        for k in range(3): np.add.at(acc, wid[T[:, k]], fn)
        sn = nz(acc[wid[T]])
        if p.smooth:
            ok = (sn * fnn[:, None]).sum(-1) > .6
            N = np.where(ok[..., None], sn, fnn[:, None])
        else: N = np.repeat(fnn[:, None], 3, 1)
        key = np.column_stack([T.ravel(), np.round(UV.reshape(-1, 2) * 2000), np.round(N.reshape(-1, 3) * 50)])
        _, idx, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        vi = T.ravel()[idx]
        W = MD.wts(p.w, V)
        d = out.setdefault(p.mat, {'P': [], 'N': [], 'UV': [], 'C': [], 'T': [], 'W': [], 'n': 0})
        d['P'].append(V[vi]); d['N'].append(N.reshape(-1, 3)[idx]); d['UV'].append(UV.reshape(-1, 2)[idx])
        d['C'].append(np.repeat(p.col[None], len(vi), 0)); d['T'].append(inv.ravel().reshape(-1, 3) + d['n'])
        d['W'].append({k: v[vi] for k, v in W.items()}); d['n'] += len(vi)
    res = {}
    for m, d in out.items():
        names = sorted({k for w in d['W'] for k in w})
        Wm = np.concatenate([np.stack([w.get(k, np.zeros(len(P))) for k in names], 1) for w, P in zip(d['W'], d['P'])])
        res[m] = {k: np.concatenate(d[k]) for k in ('P', 'N', 'UV', 'C', 'T')}
        res[m]['W'] = Wm; res[m]['bones'] = names
    return res


def bake_ao(meshes):
    Ps, Ts, o = [], [], 0
    body = [m for m in meshes if m in ('Body', 'ArmL', 'ArmR', 'LegL', 'LegR', 'Helmet')]
    for m in body:
        for d in meshes[m].values(): Ps.append(d['P']); Ts.append(d['T'] + o); o += len(d['P'])
    bvh = BVHTree.FromPolygons(np.concatenate(Ps).tolist(), np.concatenate(Ts).tolist())
    rng = np.random.default_rng(0); R = nz(rng.normal(size=(14, 3)))
    cache = {}
    for m in body:
        for d in meshes[m].values():
            ao = np.ones(len(d['P']))
            for i, (p, n) in enumerate(zip(d['P'], d['N'])):
                k = (round(p[0], 3), round(p[1], 3), round(p[2], 3), round(n[0], 1), round(n[1], 1), round(n[2], 1))
                if k not in cache:
                    occ = 0; org = Vector(p + n * .002)
                    for r in R:
                        if r @ n < 0: r = -r
                        r = nz(r + n * .5)
                        h = bvh.ray_cast(org, Vector(r), .12)
                        if h[0] is not None: occ += 1 - h[3] / .12
                    cache[k] = 1 - .75 * occ / len(R)
                ao[i] = cache[k]
            # mild grime toward the boots
            ao = ao * (1 - .12 * np.clip(1 - d['P'][:, 2] / .5, 0, 1))
            d['C'] = d['C'] * ao[:, None]


# ------------------------------------------------------------- skeleton
def qmat(q):
    x, y, z, w = q; return np.array(Quaternion((w, x, y, z)).to_matrix())


def mq(M):
    q = Quaternion(Matrix(M.tolist()).to_quaternion()); return [q.x, q.y, q.z, q.w]


SW = np.array([[1, 0, 0], [0, 0, 1], [0, 1, 0.]])  # ue <-> gltf
def b2g(v): v = np.asarray(v, float); return np.stack([v[..., 0], v[..., 2], -v[..., 1]], -1)
def b2u(v): v = np.asarray(v, float); return np.stack([v[..., 0], -v[..., 1], v[..., 2]], -1)


def skeleton():
    bones = []  # name, parent, ue pos, ue rot
    for b in MD.D['bones']:
        bones.append((b['name'], None if b['parent'] == 'None' else b['parent'], np.array(b['w']['t']), qmat(b['w']['q'])))
    fwd = np.array([[0, -1, 0], [1, 0, 0], [0, 0, 1.]])  # columns: X=+Y(fwd), Y=-X(right), Z=up
    bones += [('helmet', 'head', b2u(MD.HC) * 100, fwd), ('sunshade', 'helmet', b2u(MD.PIV) * 100, fwd), ('camera', 'helmet', b2u(MD.EYE) * 100, fwd)]
    return bones


def write_glb(meshes, bones, path):
    buf = bytearray(); views, accs = [], []
    def acc(a, ct, ty, target=None, mm=False):
        a = np.ascontiguousarray(a)
        while len(buf) % 4: buf.append(0)
        v = {'buffer': 0, 'byteOffset': len(buf), 'byteLength': a.nbytes}
        if target: v['target'] = target
        buf.extend(a.tobytes()); views.append(v)
        d = {'bufferView': len(views) - 1, 'componentType': ct, 'count': len(a), 'type': ty}
        if mm: d['min'] = a.min(0).tolist(); d['max'] = a.max(0).tolist()
        accs.append(d); return len(accs) - 1
    idx = {b[0]: i for i, b in enumerate(bones)}
    G = [(SW @ b[3] @ SW, SW @ b[2] / 100) for b in bones]
    nodes = []
    for i, b in enumerate(bones):
        R, t = G[i]
        if b[1]:
            PR, pt = G[idx[b[1]]]; t = PR.T @ (t - pt); R = PR.T @ R
        nodes.append({'name': b[0], 'translation': t.tolist(), 'rotation': mq(R)})
    for i, b in enumerate(bones):
        if b[1]: nodes[idx[b[1]]].setdefault('children', []).append(i)
    ibm = []
    for R, t in G:
        M = np.eye(4); M[:3, :3] = R; M[:3, 3] = t; ibm.append(np.linalg.inv(M).T.ravel())
    skin = {'joints': list(range(len(bones))), 'inverseBindMatrices': acc(np.array(ibm, 'f4'), 5126, 'MAT4'), 'skeleton': 0}
    mats, gm = [], []
    scene = [0]
    for name, ms in meshes.items():
        prims = []
        for m, d in ms.items():
            if m not in mats: mats.append(m)
            W = d['W']; top = np.argsort(-W, 1)[:, :4]; w = np.take_along_axis(W, top, 1); w /= w.sum(1, keepdims=True)
            J = np.array([idx[b] for b in d['bones']])[top]
            if J.shape[1] < 4:
                pad = 4 - J.shape[1]; J = np.pad(J, ((0, 0), (0, pad))); w = np.pad(w, ((0, 0), (0, pad)))
            J = np.where(w > 0, J, 0)
            uv = d['UV'].copy(); uv[:, 1] = 1 - uv[:, 1]
            col = np.column_stack([d['C'], np.ones(len(uv))])
            at = {'POSITION': acc(b2g(d['P']).astype('f4'), 5126, 'VEC3', 34962, True), 'NORMAL': acc(b2g(d['N']).astype('f4'), 5126, 'VEC3', 34962),
                  'TEXCOORD_0': acc(uv.astype('f4'), 5126, 'VEC2', 34962), 'COLOR_0': acc(col.astype('f4'), 5126, 'VEC4', 34962),
                  'JOINTS_0': acc(J.astype('u1'), 5121, 'VEC4', 34962), 'WEIGHTS_0': acc(w.astype('f4'), 5126, 'VEC4', 34962)}
            prims.append({'attributes': at, 'indices': acc(d['T'].ravel().astype('u4'), 5125, 'SCALAR', 34963), 'material': mats.index(m)})
        gm.append({'name': 'SK_SuitV2_' + name, 'primitives': prims})
        scene.append(len(nodes)); nodes.append({'name': 'SK_SuitV2_' + name, 'mesh': len(gm) - 1, 'skin': 0})
    doc = {'asset': {'version': '2.0', 'generator': 'Astrosol suit v2'}, 'scene': 0, 'scenes': [{'nodes': scene}], 'nodes': nodes, 'meshes': gm,
           'skins': [skin], 'materials': [{'name': m} for m in mats], 'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': len(buf)}]}
    js = json.dumps(doc).encode()
    js += b' ' * (-len(js) % 4); buf += b'\0' * (-len(buf) % 4)
    with open(path, 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, 28 + len(js) + len(buf)))
        f.write(struct.pack('<II', len(js), 0x4E4F534A) + js); f.write(struct.pack('<II', len(buf), 0x004E4942) + bytes(buf))


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    M = {k: assemble(v) for k, v in MD.build().items()}
    tot = 0
    for k, ms in M.items():
        t = sum(len(d['T']) for d in ms.values()); tot += t; print('TRIS', k, t)
    print('TRIS total', tot)
    bake_ao(M)
    pickle.dump({'meshes': M, 'sock': MD.SOCK}, open(os.path.join(C.WORK, 'suit.pkl'), 'wb'))
    write_glb(M, skeleton(), os.path.join(C.MESH, 'suit_v2.glb'))
    json.dump({k: {'bone': b, 'pos': (b2u(p) * 100).tolist(), 'fwd': b2u(f).tolist(), 'up': b2u(u).tolist()} for k, (b, p, f, u) in MD.SOCK.items()},
              open(os.path.join(C.EXTRA, 'suit_v2_sockets.json'), 'w'), indent=1)
    print('BUILD ok')


try: main()
except Exception: C.log_failure('Suit v2 build failed', 'build_suit.py', traceback.format_exc())
