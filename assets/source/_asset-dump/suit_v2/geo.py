"""Small procedural modeling kit. Blender space: meters, character faces -Y, left is +X."""
import math, json, os
import numpy as np
import bpy, bmesh
from mathutils import Vector, Matrix, Quaternion
import suit_common as C

V = lambda *a: np.array(a if len(a) > 1 else a[0], float)
FWD, UP, LEFT = V(0, -1, 0), V(0, 0, 1), V(1, 0, 0)


def nz(v):
    v = np.asarray(v, float); return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def sstep(a, b, x):
    t = np.clip((np.asarray(x, float) - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)


def lerp(a, b, t): return a + (b - a) * t


# palette in sRGB
PAL = {'white': (.82, .81, .77), 'bone': (.66, .64, .59), 'gray': (.45, .46, .47), 'char': (.15, .155, .165),
       'black': (.09, .09, .10), 'orange': (.80, .36, .09), 'navy': (.20, .23, .27), 'tan': (.66, .62, .52)}
MATS = ['Fabric', 'Shell', 'Trim', 'Glass']


def lin(c):
    c = np.asarray(c, float); return np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4)


def tile_uv(name, u, v):
    u = np.clip(u, 0, 1); v = np.clip(v, 0, 1)
    if name in C.LIGHTS:
        i, j = C.TILES['lights']; a, b = C.LIGHTS[name]
        return np.stack([i / 4 + a / 8 + .03 + .06 * u, j / 4 + b / 8 + .03 + .06 * v], -1)
    i, j = C.TILES[name]
    return np.stack([i / 4 + .012 + .226 * u, j / 4 + .012 + .226 * v], -1)


def style(s):
    """'f:white' fabric, 's:white' shell, 'metal' trim."""
    if ':' in s:
        k, c = s.split(':'); return ('Fabric' if k == 'f' else 'Shell'), lin(PAL[c]), None
    return 'Trim', np.ones(3), s


class Part:
    def __init__(self, verts, faces, uv, st, w=None, smooth=True):
        self.v = np.asarray(verts, float); self.f = [tuple(f) for f in faces]; self.uv = uv
        self.mat, self.col, self.tile = style(st) if st in C.TILES or st in C.LIGHTS or ':' in st else (st, np.ones(3), None)
        self.w = w; self.smooth = smooth; self.ao = np.ones(len(self.v))


def grid_part(P, st, close=False, flip=False, w=None, scale=None, smooth=True, uvs=None):
    """P[i,j,3]. Normal = d_j x d_i."""
    P = np.asarray(P, float); n, m = P.shape[:2]
    mm = m if close else m - 1
    if uvs is None:
        Q = np.concatenate([P, P[:, :1]], 1) if close else P
        du = np.concatenate([np.zeros((n, 1)), np.cumsum(np.linalg.norm(np.diff(Q, axis=1), axis=2), 1)], 1)
        dv = np.concatenate([np.zeros((1, m)), np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=2), 0)], 0)
        if close: dv = np.concatenate([dv, dv[:, :1]], 1)
        if ':' in st:
            sc = scale or (.6 if st[0] == 'f' else .35)
            U = du.mean(0) / sc; Vv = dv.mean(1) / sc
            if close: U = U / max(U[-1], 1e-6) * max(1, round(U[-1]))
            G = np.stack(np.meshgrid(U, Vv), -1)
        elif st in C.TILES or st in C.LIGHTS:
            U = du.mean(0) / max(du.mean(0)[-1], 1e-9); Vv = dv.mean(1) / max(dv.mean(1)[-1], 1e-9)
            a, b = np.meshgrid(U, Vv); G = tile_uv(st, a, b)
        else:
            G = np.zeros((n, mm + 1, 2))
    else:
        G = uvs
    F, T = [], []
    for i in range(n - 1):
        for j in range(mm):
            j2 = (j + 1) % m
            f = [i * m + j, i * m + j2, (i + 1) * m + j2, (i + 1) * m + j]
            t = [G[i, j], G[i, j + 1], G[i + 1, j + 1], G[i + 1, j]]
            if flip: f.reverse(); t.reverse()
            F.append(f); T.append(t)
    return Part(P.reshape(-1, 3), F, T, st, w, smooth)


def merge(parts):
    p0 = parts[0]; off = 0; vs, fs, ts = [], [], []
    for p in parts:
        vs.append(p.v); fs += [tuple(i + off for i in f) for f in p.f]; ts += p.uv; off += len(p.v)
    q = Part(np.concatenate(vs), fs, ts, 'x', p0.w, p0.smooth)
    q.mat, q.col, q.tile = p0.mat, p0.col, p0.tile
    return q


def frames(path, ref):
    """Tangent, side, front along a path. front ~ ref."""
    path = np.asarray(path, float)
    T = nz(np.gradient(path, axis=0))
    Fr = nz(ref - T * (T @ ref)[:, None]); S = np.cross(T, Fr)
    return T, S, Fr


def spline(pts, n):
    pts = np.asarray(pts, float)
    P = np.vstack([2 * pts[0] - pts[1], pts, 2 * pts[-1] - pts[-2]])
    out = []
    for t in np.linspace(0, len(pts) - 1, n):
        i = min(int(t), len(pts) - 2); u = t - i
        a, b, c, d = P[i:i + 4]
        out.append(.5 * (2 * b + (c - a) * u + (2 * a - 5 * b + 4 * c - d) * u * u + (3 * b - a - 3 * c + d) * u ** 3))
    return np.array(out)


class Loft:
    """Parametric surface along a path. t in 0..1, a in radians (0 = front, +pi/2 = side)."""
    def __init__(self, path, prof, ref=FWD, sq=2.0, fold=None):
        self.path = np.asarray(path, float)
        self.prof = np.asarray(prof, float)  # t, half width, front depth, back depth
        self.T, self.S, self.F = frames(self.path, np.asarray(ref, float))
        self.sq = sq; self.fold = fold
        self.k = np.linspace(0, 1, len(self.path))
        self.length = np.linalg.norm(np.diff(self.path, axis=0), axis=1).sum()

    def at(self, arr, t):
        return np.stack([np.interp(t, self.k, arr[:, i]) for i in range(3)], -1)

    def center(self, t): return self.at(self.path, t)

    def pt(self, t, a, off=0.0, folds=True):
        t, a = np.broadcast_arrays(np.asarray(t, float), np.asarray(a, float))
        c = self.at(self.path, t); S = nz(self.at(self.S, t)); F = nz(self.at(self.F, t))
        pr = [np.interp(t, self.prof[:, 0], self.prof[:, i]) for i in (1, 2, 3)]
        s, f = np.sin(a), np.cos(a)
        e = 2 / self.sq
        s2 = np.sign(s) * np.abs(s) ** e; f2 = np.sign(f) * np.abs(f) ** e
        d = np.where(f > 0, pr[1], pr[2])
        d = lerp(pr[2], pr[1], sstep(-.3, .3, f))
        r = S * (s2 * pr[0])[..., None] + F * (f2 * d)[..., None]
        n = nz(S * (s / np.maximum(pr[0], 1e-4))[..., None] + F * (f / np.maximum(d, 1e-4))[..., None])
        o = off + (self.fold(t, a) if (folds and self.fold) else 0)
        return c + r + n * np.asarray(o)[..., None] if np.ndim(o) else c + r + n * o

    def normal(self, t, a):
        e = 1e-3
        return nz(np.cross(self.pt(t, a + e, folds=False) - self.pt(t, a - e, folds=False), self.pt(t + e, a, folds=False) - self.pt(t - e, a, folds=False)))

    def frame(self, t, a, off=0.0):
        """Matrix with Z out of the surface, Y along the path."""
        n = self.normal(t, a); y = nz(self.at(self.T, t)); return basis(self.pt(t, a, off, False), n, y)

    def skin(self, st, t0=0, t1=1, nt=20, na=24, off=0.0, w=None, cap0=False, cap1=False):
        t = np.linspace(t0, t1, nt); a = np.linspace(-np.pi, np.pi, na, endpoint=False)
        P = self.pt(t[:, None], a[None], off)
        rows = list(P)
        if cap0: rows.insert(0, np.repeat(self.center(t0)[None], na, 0))
        if cap1: rows.append(np.repeat(self.center(t1)[None], na, 0))
        return grid_part(np.array(rows), st, True, w=w)

    def band(self, st, t0, t1, off=.006, na=24, w=None, th=.012, a0=None, a1=None):
        e = min(.004 / self.length, (t1 - t0) / 4)
        ts = [t0, t0 + e * .3, t0 + e, t1 - e, t1 - e * .3, t1]
        os_ = [off - th, off - .002, off, off, off - .002, off - th]
        full = a0 is None
        a = np.linspace(-np.pi, np.pi, na, endpoint=False) if full else np.linspace(a0, a1, na)
        P = np.array([self.pt(np.full(na, t), a, o, False) for t, o in zip(ts, os_)])
        return grid_part(P, st, full, w=w)

    def plate(self, st, t0, t1, ac, aw, off=.012, th=.014, w=None, nt=10, na=12, shape=None, bulge=0.0, bev=.006):
        """Curved armor plate. shape(u)->(center shift, width scale) with u 0..1 along t."""
        u = np.linspace(0, 1, nt); s = np.linspace(-1, 1, na)
        rows = []
        rad = np.interp((t0 + t1) / 2, self.prof[:, 0], self.prof[:, 1]) + off
        bt = bev / self.length / (t1 - t0); ba = bev / rad / aw
        nt = max(4, int(nt * .8)); na = max(4, int(na * .8))
        uu = np.concatenate([[0, bt * .25, bt], np.linspace(bt, 1 - bt, nt)[1:-1], [1 - bt, 1 - bt * .25, 1]])
        lu = np.array([0, .8, 1] + [1] * (nt - 2) + [1, .8, 0])
        ss_ = np.concatenate([[-1, -1 + ba * .25, -1 + ba], np.linspace(-1 + ba, 1 - ba, na)[1:-1], [1 - ba, 1 - ba * .25, 1]])
        ls = np.array([0, .8, 1] + [1] * (na - 2) + [1, .8, 0])
        for U, L in zip(uu, lu):
            sh, ws = shape(U) if shape else (0, 1)
            lift = np.minimum(L, ls)
            o = off - th * (1 - lift) + bulge * (1 - np.abs(ss_) ** 1.5) * (.5 + .5 * math.sin(math.pi * U)) * lift
            rows.append(self.pt(np.full(len(ss_), t0 + (t1 - t0) * U), ac + sh + ss_ * aw * ws, o, False))
        return grid_part(np.array(rows), st, False, w=w)


def basis(o, z, y):
    z = nz(z); y = nz(np.asarray(y, float) - z * np.dot(y, z)); x = np.cross(y, z)
    M = np.eye(4); M[:3, 0] = x; M[:3, 1] = y; M[:3, 2] = z; M[:3, 3] = o; return M


def X(M, P):
    P = np.asarray(P, float); return P @ M[:3, :3].T + M[:3, 3]


def tr(M, x=0, y=0, z=0, rx=0, ry=0, rz=0):
    R = np.array(Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rz), 4, 'Z') @ Matrix.Rotation(math.radians(ry), 4, 'Y') @ Matrix.Rotation(math.radians(rx), 4, 'X'))
    return M @ R


def lathe(M, prof, st, seg=16, w=None, smooth=True):
    """prof (r,z) bottom to top, around local Z."""
    prof = np.asarray(prof, float); a = np.linspace(0, 2 * np.pi, seg, endpoint=False)
    P = np.stack([prof[:, :1] * np.cos(a), prof[:, :1] * np.sin(a), np.repeat(prof[:, 1:], seg, 1)], -1)
    return grid_part(X(M, P), st, True, w=w, smooth=smooth)


def disc(M, r, h, st, seg=16, w=None, top=None, bev=None):
    b = bev if bev is not None else min(r, h) * .25
    parts = [lathe(M, [(r, -h * .5), (r, h - b), (r - b, h)] + ([] if top else [(0, h)]), st, seg, w)]
    if top:
        a = np.linspace(0, 2 * np.pi, seg, endpoint=False); rr = r - b
        P = np.stack([rr * np.cos(a), rr * np.sin(a), np.full(seg, h)], -1)
        uv = tile_uv(top, .5 + .5 * np.cos(a), .5 + .5 * np.sin(a))
        parts.append(Part(X(M, P), [tuple(range(seg))], [list(uv)], top, w, False))
    return parts


def cyl(a, b, r0, r1=None, st='metal', seg=10, w=None):
    a, b = np.asarray(a, float), np.asarray(b, float); d = b - a; L = np.linalg.norm(d); r1 = r0 if r1 is None else r1
    z = d / L; y = np.cross(z, [0.3, 0.5, 0.8])
    return lathe(basis(a, z, y), [(0, 0), (r0, 0), (r1, L), (0, L)], st, seg, w)


def box(M, size, st, bev=.006, seg=2, w=None, top=None, taper=1.0):
    """Beveled box centered at M origin; top = trim tile on +Z face."""
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1)
    for v in bm.verts:
        k = taper if v.co.z > 0 else 1
        v.co = Vector((v.co.x * size[0] * k, v.co.y * size[1] * k, v.co.z * size[2]))
    b = min(bev, min(size) * .45)
    if b > 0: bmesh.ops.bevel(bm, geom=bm.edges[:], offset=b, segments=seg, profile=.5, affect='EDGES')
    bm.verts.index_update(); bm.normal_update()
    vs = np.array([v.co[:] for v in bm.verts])
    out = {}
    for f in bm.faces:
        n = np.array(f.normal); ax = int(np.argmax(abs(n))); sg = 1 if n[ax] > 0 else -1
        s = top if (top and ax == 2 and n[2] > .99) else st
        ua, va = {2: (0, 1), 0: (1, 2), 1: (0, 2)}[ax]
        us = sg if ax != 1 else -sg
        ins = b if s is top else 0
        k = taper if (s is top) else 1
        idx = [v.index for v in f.verts]; q = vs[idx]
        u = us * q[:, ua]; v = q[:, va]
        if ':' in s: t = np.stack([u, v], 1) / .35
        else: t = tile_uv(s, .5 + u / max(size[ua] * k - 2 * ins, 1e-5), .5 + v / max(size[va] * k - 2 * ins, 1e-5))
        out.setdefault(s, ([], []))
        out[s][0].append(idx); out[s][1].append(list(t))
    bm.free()
    W = X(M, vs); res = []
    for s, (fs, ts) in out.items():
        used = sorted({i for f in fs for i in f}); rm = {i: k for k, i in enumerate(used)}
        res.append(Part(W[used], [[rm[i] for i in f] for f in fs], ts, s, w))
    return res


def slab(M, outline, h, st, bev=.005, w=None, dome=0.0, rings=3):
    """Extruded 2D outline (ccw) in local XY, from z=0 to h, with beveled top."""
    o = np.asarray(outline, float); c = o.mean(0)
    area = np.sum(o[:, 0] * np.roll(o[:, 1], -1) - np.roll(o[:, 0], -1) * o[:, 1])
    if area < 0: o = o[::-1]
    d = o - c; L = np.linalg.norm(d, axis=1, keepdims=True)
    def ring(inset, z):
        q = c + d * np.maximum(1 - inset / L, 0) if np.ndim(inset) or inset < 50 else c + d * 0
        return np.column_stack([q, np.full(len(o), z)])
    R = [ring(0, -h * .3), ring(0, h - bev), ring(bev * .3, h - bev * .3), ring(bev, h)]
    for k in np.linspace(1, 0, rings + 1)[1:]:
        R.append(np.column_stack([c + d * np.maximum(1 - bev / L, 0) * k, np.full(len(o), h + dome * (1 - k * k))]))
    p = grid_part(X(M, np.array(R)), st, True, w=w)
    if ':' in st:
        loc = np.array(R).reshape(-1, 3)
        p.uv = [[(loc[i, 0] / .35, loc[i, 1] / .35 + loc[i, 2] / .35) for i in f] for f in p.f]
    return p


def rpoly(pts, r=.01, n=3):
    """Round the corners of a polygon."""
    pts = np.asarray(pts, float); out = []
    for i in range(len(pts)):
        a, b, c = pts[i - 1], pts[i], pts[(i + 1) % len(pts)]
        da, dc = a - b, c - b
        ra = min(r, np.linalg.norm(da) * .45); rc = min(r, np.linalg.norm(dc) * .45)
        p, q = b + nz(da) * ra, b + nz(dc) * rc
        for t in np.linspace(0, 1, n): out.append((1 - t) ** 2 * p + 2 * t * (1 - t) * b + t * t * q)
    return np.array(out)


def tube(pts, r, st='rubber', seg=8, w=None, n=None, ribs=0, cap=True):
    pts = spline(pts, n) if n else np.asarray(pts, float)
    T = nz(np.gradient(pts, axis=0))
    ref = np.cross(T[0], [.3, .5, .8]); ref = nz(ref); P = []
    a = np.linspace(0, 2 * np.pi, seg, endpoint=False)
    for i, (p, t) in enumerate(zip(pts, T)):
        ref = nz(ref - t * ref.dot(t)); b = np.cross(t, ref)
        rr = r(i / (len(pts) - 1)) if callable(r) else r
        if ribs: rr = rr * (1 + .12 * (i % 2))
        P.append(p + rr * (np.cos(a)[:, None] * ref + np.sin(a)[:, None] * b))
    P = list(P)
    if cap:
        P.insert(0, np.repeat(pts[:1], seg, 0)); P.append(np.repeat(pts[-1:], seg, 0))
    return grid_part(np.array(P), st, True, w=w)


def ribbon(pts, nrm_, width, th, st='strap', w=None):
    pts = np.asarray(pts, float); N = nz(np.broadcast_to(nrm_, pts.shape))
    T = nz(np.gradient(pts, axis=0)); S = nz(np.cross(T, N)); N = np.cross(S, T)
    sec = [(-1, 0), (-1, .7), (-.9, 1), (.9, 1), (1, .7), (1, 0)]
    P = np.array([[p + s * a * width / 2 + n * b * th for a, b in sec] for p, s, n in zip(pts, S, N)])
    # check winding: d_j ~ +S then ; d_i = T ; S x T = N
    return grid_part(P, st, False, w=w)
