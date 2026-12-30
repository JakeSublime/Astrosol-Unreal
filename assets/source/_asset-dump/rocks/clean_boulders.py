"""Trim spikes and thin flaps off the boulder rims and round the rims slightly.

Works on the signed distance field of each original boulder, so the overall shape stays.
Reads from backup_pre_clean/meshes and writes to clean/meshes.
"""
import glob, json, math, os, struct, sys, traceback
import numpy as np
import bmesh, bpy
import openvdb as vdb

H = r"L:\GitHub Projects\Astrosol Unreal Main\temp\_asset-dump\rocks"
sys.path.insert(0, H)
import inspect_glb as g
import make_moon_rocks as mk

SRC = os.path.join(H, "backup_pre_clean", "meshes")
OUT = os.path.join(H, "clean", "meshes")
RES = 200          # voxels across the longest side
OPEN_R = 0.018     # opening radius near rims, as a fraction of the longest side
GENTLE_R = 0.008   # opening radius elsewhere
CLOSE_R = 0.006
BEVEL = 0.022
RIM = 0.05
MAX_STRETCH = 1.03


def load(path):
    js, buf = g.read_glb(path)
    pr = js["meshes"][0]["primitives"][0]
    p = g.acc(js, buf, pr["attributes"]["POSITION"]).astype(np.float64)
    t = g.acc(js, buf, pr["indices"]).reshape(-1, 3).astype(np.int64)
    u, inv = np.unique(np.round(p * 1e5).astype(np.int64), axis=0, return_inverse=True)
    inv = inv.ravel()
    P = np.zeros((len(u), 3)); P[inv] = p
    return P, inv[t]


def volume(P, T):
    a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    return np.einsum("ij,ij->i", a, np.cross(b, c)).sum() / 6


def find_planes(P, T, size):
    a, b, c = P[T[:, 0]], P[T[:, 1]], P[T[:, 2]]
    fn = np.cross(b - a, c - a)
    area = np.linalg.norm(fn, axis=1) / 2
    fn = fn / np.maximum(area * 2, 1e-20)[:, None]
    ctr = (a + b + c) / 3
    total = area.sum()
    alive = np.ones(len(T), bool)
    rng = np.random.default_rng(1)
    planes = []
    for _ in range(8):
        idx = np.where(alive & (area > 0))[0]
        if len(idx) == 0:
            break
        cand = rng.choice(idx, 300, p=area[idx] / area[idx].sum())
        best, bs = None, 0
        for i in cand:
            n = fn[i]; d = ctr[i] @ n
            m = alive & (fn @ n > 0.985) & (np.abs(ctr @ n - d) < size * 0.006)
            s = area[m].sum()
            if s > bs:
                bs, best = s, m
        if bs < total * 0.025:
            break
        n = (fn[best] * area[best, None]).sum(0); n /= np.linalg.norm(n)
        w = area[best]
        d = np.average(ctr[best] @ n, weights=w)
        alive &= ~((fn @ n > 0.95) & (np.abs(ctr @ n - d) < size * 0.02))
        outside = (P @ n - d) > size * 0.01
        planes.append((n, d, bs / total, outside.mean(), (P @ n - d).max() / size))
    return planes


class Field:
    def __init__(self, P, T, size):
        self.h = size / RES
        self.pad = 16
        self.o = P.min(0) - self.pad * self.h
        self.shape = tuple((np.ceil((P.max(0) - P.min(0)) / self.h) + 2 * self.pad).astype(int))
        self.band = 14.0
        self.xf = vdb.createLinearTransform(voxelSize=self.h)
        self.d = self.sdf(P, T)

    def sdf(self, P, T):
        grid = vdb.FloatGrid.createLevelSetFromPolygons((P - self.o).astype(np.float32), triangles=T.astype(np.uint32), transform=self.xf, halfWidth=self.band)
        arr = np.empty(self.shape, np.float32)
        grid.copyToArray(arr)
        return arr / self.h  # in voxels

    def mesh(self, d, iso=0.0):
        bg = float(self.band)
        grid = vdb.FloatGrid(bg)
        grid.copyFromArray(np.clip(d - iso, -bg, bg).astype(np.float32))
        grid.transform = self.xf
        pts, tris, quads = grid.convertToPolygons(0.0, 0.0)
        T = [tris.reshape(-1, 3).astype(np.int64)]
        q = quads.reshape(-1, 4).astype(np.int64)
        T += [q[:, [0, 1, 2]], q[:, [0, 2, 3]]]
        T = np.concatenate(T)
        P = pts.astype(np.float64) + self.o
        if volume(P, T) < 0:
            T = T[:, ::-1].copy()
        return P, T

    def redist(self, d, iso=0.0):
        return self.sdf(*self.mesh(d, iso))

    def coords(self):
        ax = [self.o[i] + np.arange(self.shape[i]) * self.h for i in range(3)]
        return np.meshgrid(*ax, indexing="ij", sparse=True)


def smax(a, b, k):
    h = np.clip(0.5 - 0.5 * (b - a) / k, 0, 1)
    return b * (1 - h) + a * h + k * h * (1 - h)


def blur(d, r=1):
    for ax in range(3):
        acc = d.copy()
        for s in range(1, r + 1):
            acc += np.roll(d, s, ax) + np.roll(d, -s, ax)
        d = acc / (2 * r + 1)
    return d


def keep_largest(P, T):
    par = np.arange(len(P))
    def f(x):
        while par[x] != x:
            par[x] = par[par[x]]; x = par[x]
        return x
    for a, b, c in T.tolist():
        ra, rb, rc = f(a), f(b), f(c)
        par[rb] = ra; par[f(rc)] = ra
    lab = np.array([f(i) for i in range(len(P))])[T[:, 0]]
    u, cnt = np.unique(lab, return_counts=True)
    T = T[lab == u[cnt.argmax()]]
    used, inv = np.unique(T, return_inverse=True)
    return P[used], inv.reshape(-1, 3), len(u) - 1


def simplify(P, T, target):
    # glTF Y-up -> Blender Z-up
    B = np.column_stack([P[:, 0], -P[:, 2], P[:, 1]])
    o = mk.new_mesh_object("clean", B.tolist(), T.tolist())
    bpy.context.view_layer.objects.active = o
    o.select_set(True)
    m = o.modifiers.new("s", "SMOOTH"); m.factor = 0.5; m.iterations = 2
    bpy.ops.object.modifier_apply(modifier=m.name)
    m = o.modifiers.new("d", "DECIMATE"); m.ratio = min(1.0, target / len(T)); m.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier=m.name)
    bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.verts.index_update()
    V = np.array([v.co[:] for v in bm.verts]); N = np.array([v.normal[:] for v in bm.verts])
    F = np.array([[v.index for v in f.verts] for f in bm.faces])
    bm.free(); bpy.data.objects.remove(o)
    conv = lambda A: np.column_stack([A[:, 0], A[:, 2], -A[:, 1]])
    return conv(V), conv(N), F


def write_glb(path, name, P, N, T):
    uv = np.column_stack([P[:, 0] + 0.37 * P[:, 2], P[:, 1] + 0.21 * P[:, 2]]).astype(np.float32)
    bufs = [P.astype(np.float32).tobytes(), N.astype(np.float32).tobytes(), uv.tobytes(), T.astype(np.uint32).tobytes()]
    views, off = [], 0
    for i, b in enumerate(bufs):
        views.append({"buffer": 0, "byteOffset": off, "byteLength": len(b), "target": 34963 if i == 3 else 34962}); off += len(b)
    Pf = P.astype(np.float32)
    js = {"asset": {"version": "2.0", "generator": "clean_boulders"}, "scene": 0, "scenes": [{"nodes": [0]}],
          "nodes": [{"mesh": 0, "name": name}],
          "meshes": [{"name": name, "primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3}]}],
          "accessors": [
              {"bufferView": 0, "componentType": 5126, "count": len(P), "type": "VEC3", "min": Pf.min(0).tolist(), "max": Pf.max(0).tolist()},
              {"bufferView": 1, "componentType": 5126, "count": len(P), "type": "VEC3"},
              {"bufferView": 2, "componentType": 5126, "count": len(P), "type": "VEC2"},
              {"bufferView": 3, "componentType": 5125, "count": T.size, "type": "SCALAR"}],
          "bufferViews": views, "buffers": [{"byteLength": off}]}
    j = json.dumps(js).encode(); j += b" " * (-len(j) % 4)
    body = b"".join(bufs)
    with open(path, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 28 + len(j) + len(body)))
        f.write(struct.pack("<II", len(j), 0x4E4F534A) + j)
        f.write(struct.pack("<II", len(body), 0x004E4942) + body)


def clean(path):
    name = os.path.basename(path)[:-4]
    P, T = load(path)
    lo, hi = P.min(0), P.max(0)
    size = (hi - lo).max()
    v0 = volume(P, T)
    F = Field(P, T, size)
    X, Y, Z = F.coords()
    planes = find_planes(P, T, size)
    d = F.d.copy()
    hull = None
    k = BEVEL * RES
    near = np.full(F.shape, 1e3, np.float32)
    for n, off, frac, out, mx in planes:
        print("  plane n=%s area=%.3f outside=%.4f max=%.3f" % (np.round(n, 2), frac, out, mx))
        pd = ((X * n[0] + Y * n[1] + Z * n[2] - off) / F.h).astype(np.float32)
        bottom = n[1] < -0.95
        if not bottom:
            near = np.minimum(near, np.abs(pd))
        if out > 0.05 or mx > 0.07:
            continue
        hull = pd if hull is None else smax(hull, pd, k * (0.4 if bottom else 1.0))
    if hull is not None:
        d = smax(d, hull, k * 0.5)
    d = F.redist(d)
    # close pinholes
    rc = CLOSE_R * RES
    d = F.redist(F.redist(d, rc), -rc)
    # gentle opening everywhere, stronger opening near the cut faces
    rg, ro = GENTLE_R * RES, OPEN_R * RES
    gentle = F.redist(F.redist(d, -rg), rg)
    strong = F.redist(F.redist(d, -ro), ro)
    w = np.clip(1.5 - near / (RIM * RES), 0, 1)
    # also treat any spot where the gentle pass had to remove a lot
    lost = blur(blur(((d < 0) & (gentle > 0.5)).astype(np.float32), 4), 4)
    w = np.maximum(w, np.clip(lost * 12, 0, 1))
    d = gentle * (1 - w) + strong * w
    d = blur(d, 1) * 0.6 + d * 0.4
    # shift the surface slightly so volume matches after the bounds are restored
    inside0 = (F.d < 0).sum()
    occ = d < 0
    ext = np.array([np.ptp(np.where(occ.any(axis=tuple(j for j in range(3) if j != i)))[0]) + 1 for i in range(3)]) * F.h
    gain = np.prod(np.clip((hi - lo) / ext, 1.0, MAX_STRETCH))
    grow = 0.0
    for _ in range(8):
        ratio = (d < grow).sum() / inside0 * gain
        grow = float(np.clip(grow + (1 - ratio) * RES * 0.12, -2.5, 2.0))
    Q, U = F.mesh(d, grow)
    Q, U, dropped = keep_largest(Q, U)
    V, N, W = simplify(Q, U, max(len(T), 14000))
    # bring the bounds back toward the original ones, keeping the base on the ground
    nlo, nhi = V.min(0), V.max(0)
    sc = np.clip((hi - lo) / (nhi - nlo), 1.0, MAX_STRETCH)
    print("  raw shrink %% %s scale %s grow %.2f dropped %d" % (np.round(100 * (nhi - nlo) / (hi - lo) - 100, 1), np.round(sc, 3), grow, dropped))
    V = (V - (nlo + nhi) / 2) * sc + (lo + hi) / 2
    V[:, 1] += lo[1] - V[:, 1].min()
    N = N / sc; N /= np.linalg.norm(N, axis=1, keepdims=True)
    v1 = volume(V, W)
    print("CLEAN %s tris %d->%d vol %.2f->%.2f (%+.1f%%)" % (name, len(T), len(W), v0, v1, 100 * (v1 / v0 - 1)), flush=True)
    write_glb(os.path.join(OUT, name + ".glb"), name, V, N, W)


try:
    os.makedirs(OUT, exist_ok=True)
    mk.clear_scene()
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for path in sorted(glob.glob(os.path.join(SRC, "*_boulder_?.glb"))):
        if args and not any(a in path for a in args):
            continue
        print("ROCK", os.path.basename(path), flush=True)
        clean(path)
except Exception:
    mk.log_failure("Boulder cleanup failed", "clean_boulders", traceback.format_exc())
    sys.exit(1)
