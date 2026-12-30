import glob, json, os, struct, sys
from collections import defaultdict
import numpy as np
import bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree

MESH_DIR = r"L:\GitHub Projects\Astrosol Unreal Main\assets\art\terrain\surface_rocks\meshes"
CT = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}
NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def read_glb(path):
    data = open(path, "rb").read()
    jl = struct.unpack_from("<I", data, 12)[0]
    js = json.loads(data[20:20 + jl])
    off = 20 + jl
    bl = struct.unpack_from("<I", data, off)[0]
    return js, bytearray(data[off + 8:off + 8 + bl])


def acc(js, buf, i):
    a = js["accessors"][i]
    v = js["bufferViews"][a["bufferView"]]
    dt = np.dtype(CT[a["componentType"]])
    n = NC[a["type"]]
    assert "byteStride" not in v or v["byteStride"] == dt.itemsize * n
    o = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    return np.frombuffer(buf, dtype=dt, count=a["count"] * n, offset=o).reshape(-1, n)


def analyze(pos, nrm, tri):
    key = np.round(pos.astype(np.float64) * 1e5).astype(np.int64)
    _, weld = np.unique(key, axis=0, return_inverse=True)
    weld = weld.ravel()
    t = weld[tri]
    p = pos.astype(np.float64)
    a, b, c = p[tri[:, 0]], p[tri[:, 1]], p[tri[:, 2]]
    fn = np.cross(b - a, c - a)
    area = np.linalg.norm(fn, axis=1) / 2
    vol = np.einsum("ij,ij->i", a, np.cross(b, c)).sum() / 6
    vn = nrm[tri].sum(1)
    agree = (np.einsum("ij,ij->i", fn, vn) > 0).mean()
    # components
    parent = list(range(weld.max() + 1))
    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x
    edges = defaultdict(int)
    for x, y, z in t.tolist():
        for u, w in ((x, y), (y, z), (z, x)):
            edges[(u, w)] += 1
            ru, rw = find(u), find(w)
            if ru != rw:
                parent[ru] = rw
    comp = np.array([find(x) for x in t[:, 0].tolist()])
    open_e = sum(1 for (u, w) in edges if (w, u) not in edges)
    dup_e = sum(1 for k, n in edges.items() if n > 1)
    vols = defaultdict(float)
    tv = np.einsum("ij,ij->i", a, np.cross(b, c)) / 6
    for k, v in zip(comp.tolist(), tv.tolist()):
        vols[k] += v
    # visibility test: rays from outside, is first hit backfacing
    bvh = BVHTree.FromPolygons(p.tolist(), tri.tolist())
    ctr = (p.min(0) + p.max(0)) / 2
    R = np.linalg.norm(p.max(0) - p.min(0))
    rng = np.random.default_rng(0)
    hits = back = 0
    backset = set()
    for _ in range(3000):
        d = rng.normal(size=3); d /= np.linalg.norm(d)
        target = ctr + rng.uniform(-0.5, 0.5, 3) * (p.max(0) - p.min(0))
        o = target + d * R
        loc, n, idx, dist = bvh.ray_cast(Vector(o), Vector(-d))
        if idx is None:
            continue
        hits += 1
        if fn[idx] @ d < 0:
            back += 1
            backset.add(idx)
    return dict(vol=vol, agree=agree, open=open_e, dup=dup_e, comps=len(vols),
                neg=sum(1 for v in vols.values() if v < 0), back=back / max(hits, 1), comp=comp, vols=vols, fn=fn, area=area, bvh=bvh, weld=weld)


if __name__ == "__main__":
    for path in sorted(glob.glob(os.path.join(MESH_DIR, "*.glb"))):
        js, buf = read_glb(path)
        prims = js["meshes"][0]["primitives"]
        pr = prims[0]
        pos = acc(js, buf, pr["attributes"]["POSITION"])
        nrm = acc(js, buf, pr["attributes"]["NORMAL"])
        uv = acc(js, buf, pr["attributes"]["TEXCOORD_0"])
        tri = acc(js, buf, pr["indices"]).reshape(-1, 3).astype(np.int64)
        r = analyze(pos, nrm, tri)
        u = uv[tri].astype(np.float64)
        e1, e2 = u[:, 1] - u[:, 0], u[:, 2] - u[:, 0]
        ua = np.abs(e1[:, 0] * e2[:, 1] - e1[:, 1] * e2[:, 0]) / 2
        print("ROCK %-28s prims=%d tris=%d vol=%.4f agree=%.3f open=%d dup=%d comps=%d neg=%d back=%.3f uvarea=%.3f uvzero=%.3f" % (
            os.path.basename(path)[10:-4], len(prims), len(tri), r["vol"], r["agree"], r["open"], r["dup"], r["comps"], r["neg"], r["back"], ua.sum(), (ua < 1e-10).mean()), flush=True)
        if r["comps"] > 1:
            print("   ", sorted(round(v, 4) for v in r["vols"].values())[:6])
    print(json.dumps(js["nodes"]), list(pr["attributes"]))
