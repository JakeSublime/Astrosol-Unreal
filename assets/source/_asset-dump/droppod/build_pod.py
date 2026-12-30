"""Build the drop pod, hatch, and thruster smoke meshes and export GLBs."""
import os, sys, math, json
import numpy as np
import bpy, bmesh
from mathutils import Vector, Matrix, Euler
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pod_layout as L

MATS = ['Hull', 'Interior', 'Trim', 'Glow', 'Glass', 'Smoke']
OUT = L.outer_profile(); INN = L.inner_profile()
OUT_A = L.arc(OUT); INN_A = L.arc(INN)


def R(z): return float(L.body_r(z))
def RI(z): return float(np.interp(z, INN[:, 1], INN[:, 0]))


def tile_uv(name, u, v):
    if name in L.LIGHTS:
        i, j = L.LIGHTS[name]
        return (0.5 + i * 0.25 + 0.05 + 0.15 * u, 0.5 + j * 0.25 + 0.05 + 0.15 * v)
    if name in L.GLOWS:
        i, j = L.GLOWS[name]
        return (i * 0.5 + 0.005 + 0.49 * u, j * 0.5 + 0.005 + 0.49 * v)
    i, j = L.TILES[name]
    return (i * 0.25 + 0.008 + 0.234 * u, j * 0.25 + 0.008 + 0.234 * v)


def mat_of(name):
    if name in L.LIGHTS or name in L.GLOWS: return 'Glow'
    if name in ('Glass', 'Smoke'): return name
    return 'Trim'


def M(loc=(0, 0, 0), rot=(0, 0, 0)):
    return Matrix.Translation(loc) @ Euler([math.radians(a) for a in rot], 'XYZ').to_matrix().to_4x4()


def polar(deg, r, z):
    a = math.radians(deg); return Vector((r * math.cos(a), r * math.sin(a), z))


def frame(deg, r, z, pitch=0.0):
    """Local +X points radially outward."""
    return M(polar(deg, r, z), (0, 0, deg)) @ M(rot=(0, pitch, 0))


class Geo:
    def __init__(self):
        self.v = []; self.f = []; self.uv = []; self.m = []; self.sm = []

    def add(self, verts, faces, uvs, mat, smooth=True, xf=None):
        o = len(self.v)
        if xf is not None:
            verts = [tuple(xf @ Vector(p)) for p in verts]
        self.v += [tuple(p) for p in verts]
        mi = MATS.index(mat)
        for f, t in zip(faces, uvs):
            self.f.append(tuple(i + o for i in f)); self.uv.append(t); self.m.append(mi); self.sm.append(smooth)

    def extend(self, g):
        o = len(self.v); self.v += g.v
        self.f += [tuple(i + o for i in f) for f in g.f]; self.uv += g.uv; self.m += g.m; self.sm += g.sm

    def to_obj(self, name, sharp=40):
        me = bpy.data.meshes.new(name)
        me.from_pydata(self.v, [], self.f)
        used = sorted(set(self.m))
        for i in used: me.materials.append(bpy.data.materials[MATS[i]])
        remap = {i: k for k, i in enumerate(used)}
        me.polygons.foreach_set('material_index', [remap[i] for i in self.m])
        me.polygons.foreach_set('use_smooth', self.sm)
        uvl = me.uv_layers.new(name='UVMap')
        uvl.data.foreach_set('uv', [c for t in self.uv for p in t for c in p])
        me.update()
        bm = bmesh.new(); bm.from_mesh(me)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
        for e in bm.edges:
            if len(e.link_faces) == 2 and e.calc_face_angle(0) > math.radians(sharp): e.smooth = False
        bm.to_mesh(me); bm.free()
        ob = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(ob)
        return ob


def grid(g, P, tile, xf=None, close=False, flip=False, smooth=True, uvf=None, mat=None):
    """P[i][j] grid; faces wound so normal = d_i x d_j ... (i,j)->(i+1,j)->(i+1,j+1)."""
    P = np.asarray(P, float); n, m = P.shape[:2]
    verts = P.reshape(-1, 3)
    faces, uvs = [], []
    mm = m if close else m - 1
    for i in range(n - 1):
        for j in range(mm):
            j2 = (j + 1) % m
            idx = [(i, j), (i + 1, j), (i + 1, j2), (i, j2)]
            jj = [j, j, j + 1, j + 1]
            f = [a * m + b for a, b in idx]
            if uvf: t = [uvf(a, b, c) for (a, b), c in zip(idx, jj)]
            else: t = [tile_uv(tile, c / mm, a / (n - 1)) for (a, b), c in zip(idx, jj)]
            if flip: f = f[::-1]; t = t[::-1]
            faces.append(f); uvs.append(t)
    g.add(verts, faces, uvs, mat or mat_of(tile), smooth, xf)


def lathe(g, prof, tile, seg=24, xf=None, a0=0, a1=360, smooth=True):
    """prof: list of (r,z) going bottom->top on the outside (outward normals)."""
    full = abs(a1 - a0) >= 360
    cnt = seg if full else seg + 1
    ang = np.radians(np.linspace(a0, a1, seg + 1))[:cnt]
    prof = np.asarray(prof, float)
    P = np.zeros((len(prof), cnt, 3))
    P[..., 0] = prof[:, 0:1] * np.cos(ang); P[..., 1] = prof[:, 0:1] * np.sin(ang); P[..., 2] = prof[:, 1:2]
    grid(g, P, tile, xf, close=full, flip=True, smooth=smooth)


def cyl(g, a, b, r0, r1=None, tile='metal', seg=12, caps=True):
    a, b = Vector(a), Vector(b); r1 = r0 if r1 is None else r1
    d = b - a; ln = d.length
    xf = Matrix.Translation(a) @ d.to_track_quat('Z', 'Y').to_matrix().to_4x4()
    prof = ([(0, 0)] if caps else []) + [(r0, 0), (r1, ln)] + ([(0, ln)] if caps else [])
    lathe(g, prof, tile, seg, xf)


def box(g, size, xf, tile='dark', bev=0.015, seg=2, front=None):
    """Beveled box. front=(axis_sign_key, tile) e.g. ('+x','supplies')."""
    bm = bmesh.new(); bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts: v.co = Vector((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2]))
    b = min(bev, min(size) * 0.45)
    if b > 0:
        bmesh.ops.bevel(bm, geom=bm.edges[:], offset=b, segments=seg, profile=0.5, affect='EDGES')
    bm.verts.index_update(); bm.normal_update()
    verts = [v.co.copy() for v in bm.verts]
    groups = {}
    for f in bm.faces:
        n = f.normal; ax = max(range(3), key=lambda k: abs(n[k])); sg = 1 if n[ax] > 0 else -1
        key = ('+' if sg > 0 else '-') + 'xyz'[ax]
        t = tile
        if front and key in front and abs(n[ax]) > 0.99: t = front[key]
        # u axis to the right when looking at the face
        if ax == 0: ua, us, va = 1, sg, 2
        elif ax == 1: ua, us, va = 0, -sg, 2
        else: ua, us, va = 1, sg, 0
        inset = b if (front and key in front) else 0
        uv = []
        for v in f.verts:
            u = 0.5 + us * v.co[ua] / max(size[ua] - 2 * inset, 1e-4)
            w = 0.5 + v.co[va] / max(size[va] - 2 * inset, 1e-4)
            if ax == 2: w = 1 - w
            uv.append(tile_uv(t, min(max(u, 0), 1), min(max(w, 0), 1)))
        groups.setdefault(mat_of(t), ([], []))
        groups[mat_of(t)][0].append([v.index for v in f.verts]); groups[mat_of(t)][1].append(uv)
    bm.free()
    for mt, (fs, us_) in groups.items(): g.add(verts, fs, us_, mt, True, xf)


def tube(g, pts, r, tile='rubber', seg=8, caps=True):
    pts = [Vector(p) for p in pts]
    P = []
    prev = None
    for i, p in enumerate(pts):
        d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        if prev is None:
            prev = d.orthogonal().normalized()
        n1 = (prev - d * prev.dot(d)).normalized(); prev = n1; n2 = d.cross(n1)
        P.append([tuple(p + r * (math.cos(a) * n1 + math.sin(a) * n2)) for a in np.linspace(0, 2 * math.pi, seg, endpoint=False)])
    grid(g, P, tile, close=True, flip=True)
    if caps:
        for ring, fl in ((P[0], True), (P[-1], False)):
            f = list(range(seg)); f = f[::-1] if fl else f
            g.add(ring, [f], [[tile_uv(tile, 0.5 + 0.3 * math.cos(k), 0.5 + 0.3 * math.sin(k)) for k in f]], mat_of(tile), False)


def bez(p0, p1, p2, p3, n=12):
    p0, p1, p2, p3 = map(Vector, (p0, p1, p2, p3))
    return [tuple((1 - t) ** 3 * p0 + 3 * (1 - t) ** 2 * t * p1 + 3 * (1 - t) * t * t * p2 + t ** 3 * p3) for t in np.linspace(0, 1, n)]


def strap(g, pts, w, side, tile='strap', th=0.012):
    """Flat strap along pts; side is the width direction."""
    pts = [Vector(p) for p in pts]; side = Vector(side)
    P = []
    for i, p in enumerate(pts):
        d = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
        s = (side - d * side.dot(d)).normalized(); n = d.cross(s)
        P.append([tuple(p + s * a * w / 2 + n * b * th / 2) for a, b in ((1, -1), (1, 1), (-1, 1), (-1, -1))])
    # check winding: s x n = d ; (1,-1)->(1,1) is +n ; going around from +s toward +n is ccw about d
    grid(g, P, tile, close=True, flip=True, smooth=False)


# ---------- openings ----------
def outline(hw, z0, z1, r, off=0.0, nc=6, ns=10):
    """Rounded rectangle outline, ccw seen from outside (x right, y up)."""
    hw2, zc, hh, rr = hw + off, (z0 + z1) / 2, (z1 - z0) / 2 + off, max(r + off, 0.01)
    cx, cy = hw2 - rr, hh - rr
    pts = []
    corners = [(cx, -cy, -90), (cx, cy, 0), (-cx, cy, 90), (-cx, -cy, 180)]
    for k, (x, y, a) in enumerate(corners):
        for t in np.linspace(a, a + 90, nc):
            pts.append((x + rr * math.cos(math.radians(t)), zc + y + rr * math.sin(math.radians(t))))
        nx, ny, na = corners[(k + 1) % 4]
        e = np.array(pts[-1]); s = np.array((nx + rr * math.cos(math.radians(na)), zc + ny + rr * math.sin(math.radians(na))))
        for t in np.linspace(0, 1, ns + 2)[1:-1]: pts.append(tuple(e + (s - e) * t))
    return pts


class Opening:
    def __init__(self, deg, hw, z0, z1, r):
        self.deg, self.hw, self.z0, self.z1, self.r = deg, hw, z0, z1, r
        self.rot = Matrix.Rotation(math.radians(deg), 3, 'Z')

    def ol(self, off=0.0): return outline(self.hw, self.z0, self.z1, self.r, off)

    def ang(self, y): return self.deg + math.degrees(y / L.RREF)

    def surf(self, y, z, depth=0.0, inner=False):
        rad = (RI(z) if inner else R(z)) + depth
        return tuple(polar(self.ang(y), rad, z))

    def at(self, y, z, depth=0.0, inner=False):
        """Frame on the hull with +X outward, tilted to follow the taper."""
        slope = math.degrees(math.atan2(R(z + 0.02) - R(z - 0.02), 0.04))
        return M(self.surf(y, z, depth, inner), (0, 0, self.ang(y))) @ M(rot=(0, slope, 0))

    def ring(self, g, section, tile, inner=False):
        """section: list of (off, depth) ordered so that the solid is on the right... """
        P = [[self.surf(y, z, d, inner) for y, z in self.ol(o)] for o, d in section]
        grid(g, P, tile, close=True, flip=inner)

    def glass(self, g):
        ol = self.ol(0.01); zc = (self.z0 + self.z1) / 2
        P = []
        for s in np.linspace(1, 0.0, 6):
            P.append([self.surf(y * s, zc + (z - zc) * s, -L.WALL * 0.5) for y, z in ol])
        grid(g, P, 'Glass', close=True, uvf=lambda a, b, c: (0.5, 0.5), mat='Glass')


DOOR = Opening(0, L.DOOR_HW, L.DOOR_Z0, L.DOOR_Z1, L.DOOR_R)
WIN = Opening(0, L.WIN_HW, L.WIN_Z0, L.WIN_Z1, L.WIN_R)
SIDES = [Opening(s * L.SIDE_ANG, L.SIDE_HW, L.SIDE_Z0, L.SIDE_Z1, L.SIDE_R) for s in (1, -1)]


def frame_out(g, op, w=0.06, h=0.03, tile='dark', o0=0.0):
    # section from outer edge inward over the top gives outward normals with flip=False?
    # grid quad (i,j)->(i+1,j)->(i+1,j+1): d_i x d_j. If i goes inward (-off) and j goes ccw,
    # at the right side d_i = -y, d_j = +z => (-y)x(+z) = -x. So order from inner to outer.
    op.ring(g, [(o0 - 0.004, -0.03), (o0 - 0.004, h * 0.6), (o0 + 0.01, h), (o0 + w - 0.015, h), (o0 + w, h * 0.4), (o0 + w + 0.005, -0.02)], tile)


def frame_in(g, op, w=0.05, h=0.025, tile='dark', o0=0.0):
    op.ring(g, [(o0 - 0.004, 0.03), (o0 - 0.004, -h * 0.6), (o0 + 0.01, -h), (o0 + w - 0.015, -h), (o0 + w, -h * 0.4), (o0 + w + 0.005, 0.02)], tile, inner=True)


# ---------- shell via booleans ----------
def raw_obj(name, verts, faces, mats=None):
    me = bpy.data.meshes.new(name); me.from_pydata(verts, [], faces); me.update()
    for m in ('Hull', 'Interior', 'Trim'): me.materials.append(bpy.data.materials[m])
    if mats is not None: me.polygons.foreach_set('material_index', mats)
    ob = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(ob)
    return ob


def shell_obj(name):
    seg = 128
    ang = np.linspace(-math.pi, math.pi, seg, endpoint=False)
    # closed profile: outer up, inner down, then close at the bottom
    # A narrow vent through the underside joins both surfaces into one closed solid.
    inner = [(0.04, INN[0, 1])] + [tuple(p) for p in INN]
    prof = [(0.04, OUT[0, 1] + 0.001, 0)] + [(r, z, 0) for r, z in OUT[1:]] + [(r, z, 1) for r, z in inner[::-1]]
    verts, rings = [], []
    for r, z, _ in prof:
        if r < 1e-6:
            rings.append([len(verts)]); verts.append((0, 0, z))
        else:
            rings.append(list(range(len(verts), len(verts) + seg)))
            verts += [(r * math.cos(a), r * math.sin(a), z) for a in ang]
    faces, mats = [], []
    for i in range(len(rings)):
        A, B = rings[i], rings[(i + 1) % len(rings)]
        mt = 2 if i == len(rings) - 1 else prof[i][2]
        if len(A) == 1 and len(B) == 1: continue
        for j in range(seg):
            k = (j + 1) % seg
            if len(A) == 1: faces.append((A[0], B[k], B[j]))
            elif len(B) == 1: faces.append((A[j], A[k], B[0]))
            else: faces.append((A[j], A[k], B[k], B[j]))
            mats.append(mt)
    ob = raw_obj(name, verts, faces, mats)
    bm = bmesh.new(); bm.from_mesh(ob.data); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(ob.data); bm.free()
    return ob


def cutter(op, off=0.0):
    ol = op.ol(off); n = len(ol); zc = (op.z0 + op.z1) / 2
    verts = [tuple(polar(op.ang(y), x, z)) for x in (0.3, 2.0) for y, z in ol]
    verts += [tuple(polar(op.deg, x, zc)) for x in (0.3, 2.0)]
    faces = [(j, (j + 1) % n, n + (j + 1) % n, n + j) for j in range(n)]
    faces += [(2 * n, (j + 1) % n, j) for j in range(n)] + [(2 * n + 1, n + j, n + (j + 1) % n) for j in range(n)]
    ob = raw_obj('cut', verts, faces, [2] * len(faces))
    bm = bmesh.new(); bm.from_mesh(ob.data); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(ob.data); bm.free()
    return ob


def boolean(ob, cut, op):
    md = ob.modifiers.new('b', 'BOOLEAN'); md.operation = op; md.object = cut; md.solver = 'EXACT'
    md.material_mode = 'INDEX'
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.modifier_apply(modifier=md.name)
    bpy.data.objects.remove(cut)


def prof_v(prof, arcs, r, z):
    a, b = prof[:-1], prof[1:]; d = b - a
    p = np.array((r, z)); t = np.clip(((p - a) * d).sum(1) / np.maximum((d * d).sum(1), 1e-12), 0, 1)
    q = a + d * t[:, None]; i = np.argmin(((q - p) ** 2).sum(1))
    return (arcs[i] + t[i] * (arcs[i + 1] - arcs[i])) / arcs[-1]


def shell_geo(ob):
    bm = bmesh.new(); bm.from_mesh(ob.data)
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4], quad_method='BEAUTY', ngon_method='BEAUTY')
    bm.verts.index_update()
    g = Geo(); g.v = [tuple(v.co) for v in bm.verts]
    cache = {}
    def vv(v, mt):
        k = (v.index, mt)
        if k not in cache:
            r = math.hypot(v.co.x, v.co.y)
            cache[k] = prof_v(OUT, OUT_A, r, v.co.z) if mt == 0 else prof_v(INN, INN_A, r, v.co.z)
        return cache[k]
    for f in bm.faces:
        mt = min(f.material_index, 2)
        g.f.append(tuple(v.index for v in f.verts)); g.m.append(mt); g.sm.append(mt < 2)
        if mt < 2:
            us = [(math.atan2(v.co.y, v.co.x) / (2 * math.pi) + 0.5) % 1.0 for v in f.verts]
            pole = [math.hypot(v.co.x, v.co.y) < 1e-5 for v in f.verts]
            real = [u for u, p in zip(us, pole) if not p]
            if max(real) - min(real) > 0.5: us = [u + 1 if u < 0.5 else u for u in us]; real = [u for u, p in zip(us, pole) if not p]
            us = [sum(real) / len(real) if p else u for u, p in zip(us, pole)]
            g.uv.append([(u, vv(v, mt)) for u, v in zip(us, f.verts)])
        else:
            g.uv.append([tile_uv('rubber', (v.co.y * 0.7 + v.co.x) % 1, v.co.z % 1) for v in f.verts])
    bm.free(); bpy.data.objects.remove(ob)
    return g


# ---------- parts ----------
THR_R, THR_Z = 1.16, 0.66   # nozzle exit center
SMOKE_PTS = []
SEAT = Vector((-0.22, 0, 1.10))
LOCKER = (102, 0.86, 1.34)


def thruster(g, deg):
    F = frame(deg, 0, 0)
    secs = []
    for z, w, out in [(0.84, 0.14, 1.30), (0.88, 0.165, 1.32), (1.02, 0.16, 1.30), (1.14, 0.13, 1.22),
                      (1.26, 0.09, R(1.26) + 0.06), (1.36, 0.04, R(1.36) - 0.01)]:
        inn = R(z) - 0.05
        ring = []
        for a in np.linspace(0, 2 * math.pi, 20, endpoint=False):
            c, s = math.cos(a), math.sin(a)
            cx = math.copysign(abs(c) ** 0.55, c); sy = math.copysign(abs(s) ** 0.55, s)
            ring.append(((inn + out) / 2 + cx * (out - inn) / 2, sy * w, z))
        secs.append(ring)
    grid(g, secs, 'metal', F, close=True, flip=True)
    g.add(secs[0], [list(range(20))[::-1]], [[tile_uv('dark', 0.5, 0.5)] * 20], 'Trim', False, F)
    box(g, (0.04, 0.17, 0.10), F @ M((1.305, 0, 0.97), (0, -6, 0)), 'dark', 0.01, front={'+x': 'vent'})
    for s in (-1, 1):
        box(g, (0.16, 0.03, 0.05), F @ M((1.17, s * 0.162, 0.95)), 'orange', 0.01)
    N = F @ M((THR_R, 0, THR_Z), (0, -14, 0))
    bell = [(0.125, 0.0), (0.135, 0.012), (0.108, 0.09), (0.075, 0.16), (0.06, 0.20), (0.065, 0.28), (0.0, 0.29)]
    lathe(g, bell, 'nozzle', 24, N)
    lathe(g, [(0.0, 0.18), (0.045, 0.18), (0.065, 0.15), (0.098, 0.09), (0.125, 0.0)], 'rubber', 24, N)
    lathe(g, [(0.07, 0.18), (0.09, 0.185), (0.09, 0.225), (0.07, 0.23)], 'dark', 16, N)
    lathe(g, [(0.0, 0.175), (0.04, 0.175)], 'amber', 12, N)
    for s in (-1, 1):
        tube(g, [tuple(F @ Vector(p)) for p in bez((1.12, s * 0.07, 0.85), (1.14, s * 0.2, 0.74), (0.95, s * 0.24, 0.80), (R(0.88) - 0.04, s * 0.24, 0.88), 8)], 0.016, 'dark', 6)
    SMOKE_PTS.append((deg, tuple(N @ Vector((0, 0, 0)))))


def leg(g, deg):
    F = frame(deg, 0, 0)
    W = lambda p: tuple(F @ Vector(p))
    top = Vector((R(0.62) - 0.02, 0, 0.62)); foot = Vector((1.08, 0, 0.10)); low = (R(0.42) - 0.05, 0, 0.44)
    mid = top.lerp(foot, 0.55)
    box(g, (0.12, 0.20, 0.14), F @ M(top, (0, 30, 0)), 'dark', 0.02)
    cyl(g, W(top), W(mid), 0.058, 0.052, 'white', 12)
    cyl(g, W(mid), W(foot), 0.034, 0.034, 'metal', 10)
    cyl(g, W(top.lerp(foot, 0.5)), W(top.lerp(foot, 0.58)), 0.064, 0.064, 'orange', 12)
    for s in (-1, 1):
        cyl(g, W((low[0], s * 0.14, low[2])), W(top.lerp(foot, 0.85) + Vector((0, s * 0.03, 0))), 0.022, 0.022, 'dark', 8)
    lathe(g, [(0, 0), (0.17, 0), (0.18, 0.02), (0.17, 0.045), (0.08, 0.08), (0.05, 0.12), (0, 0.13)], 'dark', 20, F @ M((foot.x, 0, 0)))
    lathe(g, [(0.172, 0.047), (0.14, 0.062), (0.13, 0.06)], 'orange', 20, F @ M((foot.x, 0, 0)))


def cap_details(g):
    zc = L.CAP_Z
    for k in range(6):
        deg = k * 60 + 30
        P = []
        for z in np.linspace(zc + 0.08, 3.24, 16):
            r = float(L.cap_r(z)); r2 = float(L.cap_r(z + 0.01))
            n = Vector((0.01, 0, r - r2)).normalized()
            c = Vector((r, 0, z))
            P.append([tuple(c + n * h + Vector((0, y, 0))) for y, h in ((-0.045, -0.03), (-0.03, 0.025), (0.03, 0.025), (0.045, -0.03))])
        grid(g, P, 'dark', frame(deg, 0, 0), flip=True, smooth=False)
    for k in range(12):
        deg = k * 30 + 15
        box(g, (0.03, 0.12, 0.03), frame(deg, 1.278, zc + 0.078), 'amber' if k % 2 else 'lamp', 0.008)
    top = float(OUT[-1, 1])
    zb = top - 0.12
    lathe(g, [(0.50, zb - 0.1), (0.50, zb + 0.04), (0.46, zb + 0.09), (0.30, zb + 0.13), (0.27, zb + 0.11), (0.0, zb + 0.11)], 'dark', 40)
    lathe(g, [(0.17, top - 0.03), (0.16, top + 0.08), (0.12, top + 0.13), (0.0, top + 0.14)], 'metal', 24)
    lathe(g, [(0.05, top + 0.13), (0.045, top + 0.18), (0.0, top + 0.20)], 'red', 12)
    for k in range(8):
        box(g, (0.09, 0.05, 0.05), frame(k * 45 + 22, 0.38, zb + 0.12, 14), 'metal', 0.01)
    cyl(g, polar(200, 0.22, top - 0.02), polar(200, 0.24, top + 0.36), 0.012, 0.006, 'metal', 6)
    for k in range(16):
        deg = k * 22.5 + 11.25
        if abs((deg + 180) % 360 - 180) < 40: continue
        box(g, (0.10, 0.22, 0.06), frame(deg, R(zc) + 0.02, zc - 0.02), 'dark', 0.012)
    for deg in (160, 200):
        pts = [tuple(polar(deg, R(z) + 0.03, z)) for z in np.linspace(0.95, zc, 12)]
        tube(g, pts, 0.03, 'metal', 8)
        for z in (1.1, 1.6, 2.2):
            box(g, (0.08, 0.1, 0.05), frame(deg, R(z) + 0.02, z), 'dark', 0.01)


def interior(g):
    fl = L.FLOOR
    rf = RI(fl) + 0.03
    rf = RI(fl) + 0.01
    n, seg = 6, 48
    for i in range(n):
        for j in range(seg):
            q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
            vs = [(rf * a / n * math.cos(2 * math.pi * b / seg), rf * a / n * math.sin(2 * math.pi * b / seg), fl) for a, b in q]
            g.add(vs, [(0, 1, 2, 3)], [[tile_uv('floor', 0.5 + v[0] / (2 * rf), 0.5 + v[1] / (2 * rf)) for v in vs]], 'Trim', False)
    box(g, (0.14, 0.56, 0.02), M((0.56, 0, fl + 0.008)), 'dark', 0.008, front={'+z': 'hazard'})

    cz = float(INN[-1, 1])
    for deg in (118, 145, 180, 215, 242):
        P = []
        for z in np.linspace(fl, cz - 0.06, 24):
            r = RI(z)
            P.append([(r + d, y, z) for y, d in ((0.04, 0.03), (0.03, -0.04), (-0.03, -0.04), (-0.04, 0.03))])
        grid(g, P, 'dark', frame(deg, 0, 0), flip=True, smooth=False)
    rz = 2.40; rr = RI(rz)
    lathe(g, [(rr + 0.03, rz - 0.03), (rr - 0.05, rz - 0.03), (rr - 0.05, rz + 0.03), (rr + 0.03, rz + 0.03)], 'dark', 48, a0=40, a1=320)
    cz = float(INN[-1, 1])
    lathe(g, [(0.0, cz - 0.12), (0.22, cz - 0.12), (0.26, cz - 0.08), (0.34, cz + 0.02)], 'dark', 32)
    lathe(g, [(0.0, cz - 0.135), (0.16, cz - 0.135), (0.17, cz - 0.11)], 'lamp', 32)

    sx, sz = SEAT.x, SEAT.z
    box(g, (0.34, 0.34, sz - fl - 0.1), M((sx - 0.05, 0, (sz + fl) / 2 - 0.05)), 'dark', 0.03)
    box(g, (0.54, 0.62, 0.08), M((sx, 0, sz - 0.08)), 'metal', 0.02)
    box(g, (0.50, 0.46, 0.10), M((sx + 0.01, 0, sz)), 'fabric', 0.04, 3)
    for s in (-1, 1):
        box(g, (0.50, 0.10, 0.16), M((sx, s * 0.28, sz + 0.02)), 'fabric', 0.04, 3)
        box(g, (0.38, 0.08, 0.05), M((sx - 0.02, s * 0.40, sz + 0.24)), 'rubber', 0.02)
        cyl(g, (sx + 0.08, s * 0.30, sz - 0.08), (sx + 0.08, s * 0.40, sz + 0.23), 0.022, 0.022, 'metal', 8)
    B = M((sx - 0.29, 0, sz), (0, -10, 0))
    box(g, (0.08, 0.62, 0.86), B @ M((-0.04, 0, 0.40)), 'dark', 0.03)
    box(g, (0.10, 0.44, 0.70), B @ M((0.04, 0, 0.40)), 'fabric', 0.04, 3)
    for s in (-1, 1):
        box(g, (0.16, 0.10, 0.62), B @ M((0.07, s * 0.28, 0.38)), 'fabric', 0.04, 3)
        cyl(g, B @ Vector((-0.06, s * 0.2, 0.6)), polar(180 - s * 14, RI(1.7) + 0.02, 1.7), 0.025, 0.025, 'metal', 8)
    box(g, (0.14, 0.36, 0.24), B @ M((0.06, 0, 0.90)), 'fabric', 0.05, 3)
    box(g, (0.06, 0.30, 0.30), B @ M((-0.04, 0, 0.88)), 'dark', 0.02)
    W = lambda p: tuple(B @ Vector(p))
    buckle = Vector((sx + 0.06, 0, sz + 0.065))
    for s in (-1, 1):
        pts = bez(W((0.0, s * 0.13, 0.80)), W((0.16, s * 0.13, 0.80)), W((0.10, s * 0.12, 0.70)), W((0.10, s * 0.11, 0.55)), 6)
        pts += bez(W((0.10, s * 0.11, 0.55)), W((0.10, s * 0.10, 0.15)), (sx - 0.15, s * 0.06, sz + 0.06), tuple(buckle + Vector((-0.03, s * 0.03, 0))), 10)[1:]
        strap(g, pts, 0.07, (0, 1, 0))
        strap(g, bez((sx - 0.12, s * 0.24, sz + 0.06), (sx - 0.05, s * 0.2, sz + 0.07), (sx + 0.05, s * 0.1, sz + 0.065), tuple(buckle), 6), 0.07, (1, 0, 0))
        box(g, (0.02, 0.09, 0.05), B @ M((0.105, s * 0.115, 0.62)), 'metal', 0.005)
    strap(g, [(sx + 0.27, 0, sz + 0.03), (sx + 0.22, 0, sz + 0.06), tuple(buckle)], 0.07, (0, 1, 0))
    cyl(g, buckle - Vector((0, 0, 0.01)), buckle + Vector((0, 0, 0.02)), 0.06, 0.055, 'metal', 16)
    cyl(g, buckle, buckle + Vector((0, 0, 0.028)), 0.03, 0.03, 'orange', 12)

    # console on the pilot's right, angled toward the seat
    C = M((0.36, -0.60, 1.30), (0, 0, 135))
    D = C @ M(rot=(0, 20, 0))
    box(g, (0.28, 0.60, 0.08), D, 'dark', 0.02)
    box(g, (0.18, 0.25, 0.02), D @ M((0, -0.13, 0.042)), 'rubber', 0.005, front={'+z': 'buttons'})
    box(g, (0.18, 0.22, 0.02), D @ M((0, 0.14, 0.042)), 'rubber', 0.005, front={'+z': 'pwr'})
    S = C @ M((-0.14, 0, 0.19), (0, -15, 0))
    box(g, (0.06, 0.62, 0.30), S, 'dark', 0.02)
    box(g, (0.02, 0.27, 0.22), S @ M((0.03, 0.145, -0.01)), 'rubber', 0.004, front={'+x': 'nav'})
    box(g, (0.02, 0.27, 0.22), S @ M((0.03, -0.145, -0.01)), 'rubber', 0.004, front={'+x': 'life'})
    for i, c in enumerate(('cyan', 'cyan', 'amber', 'red')):
        box(g, (0.02, 0.03, 0.015), S @ M((0.03, -0.24 + i * 0.05, 0.122)), c, 0.003)
    cyl(g, C @ Vector((-0.05, 0, -0.02)), (0.36, -0.52, fl), 0.045, 0.055, 'metal')
    cyl(g, C @ Vector((-0.12, 0, 0.1)), polar(-58, RI(1.35) + 0.02, 1.35), 0.04, 0.04, 'metal')

    # supply locker on the pilot's left
    K = frame(*LOCKER) @ M(rot=(0, 0, 180))
    box(g, (0.40, 0.52, 0.52), K @ M((-0.04, 0, 0)), 'inner', 0.025)
    box(g, (0.03, 0.44, 0.21), K @ M((0.165, 0, 0.12)), 'white', 0.008, front={'+x': 'supplies'})
    box(g, (0.03, 0.44, 0.21), K @ M((0.165, 0, -0.12)), 'white', 0.008)
    box(g, (0.04, 0.16, 0.025), K @ M((0.195, 0, -0.07)), 'orange', 0.008)
    box(g, (0.02, 0.04, 0.02), K @ M((0.185, 0.16, -0.17)), 'cyan', 0.004)
    box(g, (0.24, 0.36, 0.40), K @ M((0.12, 0, -0.45)), 'dark', 0.02, front={'+x': 'vent'})

    for deg in (150, 210):
        p = polar(deg, 0.80, 1.02)
        T = M(p)
        lathe(g, [(0, 0), (0.08, 0.0), (0.11, 0.05), (0.11, 0.60), (0.08, 0.67), (0.03, 0.70), (0, 0.70)], 'white', 20, T)
        for z in (0.15, 0.48): lathe(g, [(0.11, z), (0.118, z + 0.005), (0.118, z + 0.04), (0.11, z + 0.045)], 'dark', 20, T)
        cyl(g, p + Vector((0, 0, 0.69)), p + Vector((0, 0, 0.76)), 0.025, 0.025, 'metal', 8)
        box(g, (0.03, 0.12, 0.12), frame(deg, 0.80 - 0.105, 1.34) @ M(rot=(0, 0, 180)), 'o2', 0.004, front={'+x': 'o2'})
        tube(g, bez(p + Vector((0, 0, 0.75)), p + Vector((0, 0, 1.1)), polar(deg, rr - 0.1, 2.2), polar(deg, rr - 0.02, rz)), 0.02, 'rubber')
        box(g, (0.2, 0.2, 0.34), frame(deg, 0.76, fl + 0.17), 'dark', 0.02)

    for deg, z, w, h, t in ((131, 1.85, 0.26, 0.36, 'vent'), (229, 1.85, 0.26, 0.40, 'buttons'), (-98, 1.80, 0.34, 0.26, 'pwr'), (102, 1.88, 0.36, 0.22, 'vent'), (180, 2.15, 0.4, 0.2, 'vent')):
        Kx = frame(deg, RI(z) - 0.03, z) @ M(rot=(0, 0, 180))
        box(g, (0.14, w, h), Kx, 'inner' if t != 'pwr' else 'dark', 0.02, front={'+x': t})

    for deg in (90, 130, 180, 230, 270):
        box(g, (0.03, 0.30, 0.03), frame(deg, rr - 0.06, rz), 'lamp', 0.005)
    for s in (-1, 1):
        y = s * (L.DOOR_HW + 0.13)
        tube(g, [DOOR.surf(y, z, -0.012, True) for z in np.linspace(1.25, 1.95, 8)], 0.014, 'amber', 6)
        y = s * (L.DOOR_HW + 0.24)
        a, b = Vector(DOOR.surf(y, 1.15, 0.01, True)), Vector(DOOR.surf(y, 1.55, 0.01, True))
        inn = -Vector((a.x, a.y, 0)).normalized() * 0.09
        tube(g, bez(a, a + inn * 1.3, b + inn * 1.3, b, 10), 0.016, 'orange')
    for k, deg in enumerate((165, 195, 255)):
        tube(g, [tuple(polar(deg + 3 * math.sin(z * 5 + k), RI(z) - 0.03, z)) for z in np.linspace(fl + 0.1, cz - 0.08, 22)], 0.018, 'rubber', 6)


def build_body():
    ob = shell_obj('shell')
    for op in [DOOR] + SIDES: boolean(ob, cutter(op), 'DIFFERENCE')
    g = shell_geo(ob)
    print('SHELL faces', len(g.f), [g.m.count(i) for i in range(3)])
    frame_out(g, DOOR, 0.07, 0.035, 'dark')
    frame_in(g, DOOR, 0.06, 0.03, 'metal')
    for s in (-1, 1):
        for z in (1.10, 1.55, 2.00):
            X = DOOR.at(s * (L.DOOR_HW + 0.035), z, 0.03)
            cyl(g, X @ Vector((0, 0, 0)), X @ Vector((0.03, 0, 0)), 0.026, 0.02, 'orange', 8)
    for op in SIDES:
        frame_out(g, op, 0.05, 0.03, 'dark'); frame_in(g, op, 0.04, 0.02, 'dark'); op.glass(g)
    for d in L.THRUST_ANGS: thruster(g, d)
    for d in L.LEG_ANGS: leg(g, d)
    cap_details(g); interior(g)
    return g


def build_hatch():
    ob = shell_obj('hshell')
    boolean(ob, cutter(DOOR, -0.008), 'INTERSECT')
    boolean(ob, cutter(WIN), 'DIFFERENCE')
    g = shell_geo(ob)
    print('HATCH faces', len(g.f), [g.m.count(i) for i in range(3)])
    frame_out(g, DOOR, 0.05, 0.02, 'metal', o0=-0.058)
    frame_in(g, DOOR, 0.05, 0.02, 'dark', o0=-0.058)
    frame_out(g, WIN, 0.05, 0.03, 'dark'); frame_in(g, WIN, 0.04, 0.025, 'dark'); WIN.glass(g)
    for z in (1.00, 1.34):
        tube(g, [DOOR.surf(y, z, -0.015, True) for y in np.linspace(-0.50, 0.50, 12)], 0.022, 'metal', 8)
    C = DOOR.at(0, 1.17, -0.01, True)
    box(g, (0.06, 0.26, 0.13), C, 'dark', 0.01, front={'-x': 'eject'})
    tube(g, [tuple(C @ Vector(p)) for p in bez((-0.0, -0.24, -0.08), (-0.12, -0.24, -0.08), (-0.12, -0.24, 0.08), (0.0, -0.24, 0.08), 10)], 0.015, 'orange')
    O = DOOR.at(0.40, 1.18, 0.0)
    box(g, (0.05, 0.06, 0.20), O, 'dark', 0.01)
    box(g, (0.05, 0.025, 0.15), O @ M((0.03, 0, 0)), 'orange', 0.008)
    return g


def build_smoke():
    g = Geo(); k = 0
    for deg, p in SMOKE_PTS:
        a = math.radians(deg); out = Vector((math.cos(a), math.sin(a), 0)); side = Vector((-out.y, out.x, 0))
        p = Vector(p)
        for c in range(3):
            ang = math.radians(c * 60 + 30)
            across = out * math.cos(ang) + side * math.sin(ang)
            P = []
            for t in np.linspace(0, 1, 12):
                cen = p + out * (0.06 + 0.40 * (1 - (1 - t) ** 3.0)) + Vector((0, 0, -0.14 + 1.6 * t)) + side * (0.05 * math.sin(t * 5 + k))
                w = 0.14 + 0.32 * t ** 0.8
                P.append([tuple(cen + across * w * s) for s in (-1, 0, 1)])
            grid(g, P, None, uvf=lambda i, j, cc, k=k: (2 * k + j / 2, i / 11), mat='Smoke')
            k += 1
    return g


def make_materials():
    def img(n, data=False):
        im = bpy.data.images.load(os.path.join(L.TEX, n + '.png'), check_existing=True)
        if data: im.colorspace_settings.name = 'Non-Color'
        return im
    for m in MATS:
        mt = bpy.data.materials.new(m); mt.use_nodes = True
        nt = mt.node_tree; b = nt.nodes['Principled BSDF']
        if m in ('Hull', 'Interior', 'Trim'):
            def tx(s, d=False):
                n = nt.nodes.new('ShaderNodeTexImage'); n.image = img(f'T_DropPod_{m}_{s}', d); return n
            nt.links.new(tx('A').outputs[0], b.inputs['Base Color'])
            sp = nt.nodes.new('ShaderNodeSeparateColor'); nt.links.new(tx('ORM', True).outputs[0], sp.inputs[0])
            nt.links.new(sp.outputs[1], b.inputs['Roughness']); nt.links.new(sp.outputs[2], b.inputs['Metallic'])
            nm = nt.nodes.new('ShaderNodeNormalMap'); nt.links.new(tx('N', True).outputs[0], nm.inputs['Color']); nt.links.new(nm.outputs[0], b.inputs['Normal'])
        elif m == 'Glow':
            n = nt.nodes.new('ShaderNodeTexImage'); n.image = img('T_DropPod_Glow_E')
            b.inputs['Base Color'].default_value = (0, 0, 0, 1)
            nt.links.new(n.outputs[0], b.inputs['Emission Color']); b.inputs['Emission Strength'].default_value = 2.0
        elif m == 'Glass':
            b.inputs['Base Color'].default_value = (0.5, 0.6, 0.65, 1); b.inputs['Roughness'].default_value = 0.05
            b.inputs['Alpha'].default_value = 0.15
            mt.surface_render_method = 'BLENDED'
        else:
            b.inputs['Base Color'].default_value = (0.6, 0.6, 0.6, 1); b.inputs['Alpha'].default_value = 0.2
            mt.surface_render_method = 'BLENDED'


def export(ob, name):
    bpy.ops.object.select_all(action='DESELECT'); ob.select_set(True); bpy.context.view_layer.objects.active = ob
    loc = ob.location.copy(); ob.location = (0, 0, 0)
    bpy.ops.export_scene.gltf(filepath=os.path.join(L.MESH, name + '.glb'), export_format='GLB', use_selection=True,
                              export_yup=True, export_animations=False, export_materials='EXPORT', export_image_format='NONE',
                              export_tangents=False)
    ob.location = loc
    print('EXPORT', name, len(ob.data.polygons), [m.name for m in ob.data.materials], tuple(round(d, 2) for d in ob.dimensions))


def ue(p): return [round(p[0] * 100, 1), round(-p[1] * 100, 1), round(p[2] * 100, 1)]


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version = 0
    make_materials()
    body = build_body().to_obj('SM_DropPod_Body')
    hg = build_hatch()
    V = np.array(hg.v); piv = (V.min(0) + V.max(0)) / 2; piv = np.round(piv, 3); piv[1] = 0
    hg.v = [tuple(v) for v in V - piv]
    hatch = hg.to_obj('SM_DropPod_Hatch'); hatch.location = piv
    smoke = build_smoke().to_obj('SM_DropPod_ThrusterSmoke')
    for o in (body, hatch, smoke): export(o, o.name)

    # collision boxes in Unreal cm: center, size(x,y,z), yaw
    cols = []
    def cb(c, s, yaw=0.0): cols.append({'c': ue(c), 's': [round(v * 100, 1) for v in s], 'yaw': round(-yaw, 1)})
    cb((0, 0, L.FLOOR - 0.15), (1.3, 1.3, 0.30)); cb((0, 0, L.FLOOR - 0.15), (1.3, 1.3, 0.30), 45)
    cb((0, 0, 0.34), (0.8, 0.8, 0.2))
    for k in range(14):
        deg = 48 + k * (264 / 13)
        cb(polar(deg, 1.08, 1.75), (0.24, 0.50, 2.0), deg)
    cb((0, 0, 2.98), (1.9, 1.9, 0.5)); cb((0, 0, 2.98), (1.9, 1.9, 0.5), 45)
    cb((-0.40, 0, 1.3), (0.5, 0.6, 1.2))
    for d in L.LEG_ANGS: cb(polar(d, 1.08, 0.5), (0.3, 0.3, 1.0), d)
    sockets = {
        'SeatCamera': ue(L.EYE), 'Seat': ue((-0.22, 0, 1.25)), 'Hatch': ue(piv),
        'ExitPoint': ue((2.2, 0, 0)), 'DoorSill': ue((0.65, 0, L.FLOOR)),
        'InteriorLight': ue((0.1, 0, 2.75)), 'SupplyLocker': ue(polar(LOCKER[0], LOCKER[1] - 0.2, LOCKER[2])),
        'ThrusterSmoke': [0, 0, 0],
    }
    for i, (d, p) in enumerate(SMOKE_PTS): sockets[f'Thruster{i + 1}'] = ue(p)
    info = {'sockets_cm': sockets, 'collision': cols, 'hatch_size_cm': [round(float(v) * 100, 1) for v in V.max(0) - V.min(0)]}
    with open(os.path.join(L.WORK, 'pod_info.json'), 'w') as f: json.dump(info, f, indent=1)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(L.WORK, 'drop_pod.blend'))


try:
    main()
except Exception:
    import traceback; L.log_failure('Drop pod build failed', 'build_pod.py', traceback.format_exc()); raise
