"""Version 2 spacesuit geometry and skin weights."""
import math, json, os
import numpy as np
from geo import *
import suit_common as C

D = json.load(open(os.path.join(C.WORK, 'manny.json')))
B = {b['name']: np.array([b['w']['t'][0], -b['w']['t'][1], b['w']['t'][2]]) / 100 for b in D['bones']}
PI = math.pi
MESHES = {}
SCREEN_W, SCREEN_H = .112, .076
SOCK = {}
TOOL_TILT, GRIP = 38.0, (-.122, .012)  # name -> (bone, pos, fwd, up) in blender space


class Grp(list):
    def __init__(self, name): super().__init__(); MESHES[name] = self; self.w = 'root'
    def __call__(self, *ps, w=None):
        for p in ps:
            if isinstance(p, list): self(*p, w=w); continue
            if w is not None or p.w is None: p.w = w if w is not None else self.w
            self.append(p)
        return ps[0]


def chain(names, pts, blend=.04):
    """Weights along a polyline. names[i] covers pts[i]->pts[i+1]."""
    pts = np.asarray(pts, float); seg = np.diff(pts, axis=0); L = np.linalg.norm(seg, axis=1); U = seg / L[:, None]
    cum = np.concatenate([[0], np.cumsum(L)])
    bl = np.broadcast_to(np.asarray(blend, float), (len(names) - 1,))
    def f(P):
        best = np.full(len(P), 1e9); s = np.zeros(len(P))
        for i in range(len(seg)):
            t = (P - pts[i]) @ U[i]
            tc = np.clip(t, -1e9 if i == 0 else 0, 1e9 if i == len(seg) - 1 else L[i])
            d = np.linalg.norm(P - (pts[i] + U[i] * tc[:, None]), axis=1)
            k = d < best; best[k] = d[k]; s[k] = cum[i] + tc[k]
        W = np.zeros((len(P), len(names))); rem = np.ones(len(P))
        for i in range(len(names) - 1):
            a = sstep(cum[i + 1] - bl[i], cum[i + 1] + bl[i], s)
            W[:, i] = rem * (1 - a); rem = rem * a
        W[:, -1] = rem
        out = {}
        for i, n in enumerate(names): out[n] = out.get(n, 0) + W[:, i]
        return out
    return f


def mixw(a, b, t):
    def f(P):
        A = wts(a, P); Bb = wts(b, P); k = t(P) if callable(t) else np.full(len(P), t)
        return {n: A.get(n, 0) * (1 - k) + Bb.get(n, 0) * k for n in set(A) | set(Bb)}
    return f


def wts(w, P):
    if isinstance(w, str): return {w: np.ones(len(P))}
    if isinstance(w, dict): return {k: np.full(len(P), v) for k, v in w.items()}
    return w(P)


def folds(zones, amp=.004, freq=60, seed=0, base=.0015):
    r = np.random.default_rng(seed).uniform(0, 6, 6)
    def f(t, a):
        env = sum(np.exp(-((t - c) / w) ** 2) for c, w in zones)
        ph = t * freq + 1.3 * np.sin(a * 2 + r[0]) + .8 * np.sin(a * 3 + r[1] + t * 9) + .6 * np.sin(a + r[2])
        w = np.sin(ph); w = np.sign(w) * np.abs(w) ** .7
        br = .6 + .4 * np.sin(a * 3 + r[3] + t * 14)
        return amp * env * w * br + base * np.sin(a * 5 + t * 20 + r[4]) * np.sin(t * 13 + r[5])
    return f


def taper(a=.5, b=.5, k=.25):
    return lambda u: (0, (a + (1 - a) * float(sstep(0, k, u))) * (b + (1 - b) * float(sstep(1, 1 - k, u))))


def decal(L, st, t, a, wt, ha, off, w=None, flipv=False, n=5):
    """Curved decal on a loft. wt = half length in t, ha = half angle."""
    tt = np.linspace(t - wt, t + wt, n); aa = np.linspace(a - ha, a + ha, n + 2)
    P = L.pt(tt[:, None], aa[None], off, False)
    u, v = np.meshgrid(np.linspace(0, 1, n + 2), np.linspace(0, 1, n))
    if flipv: u, v = 1 - u, 1 - v
    return grid_part(P, st, False, w=w, uvs=tile_uv(st, u, v))


def port(M, r, w=None, ring='metal', top='port', h=None):
    h = h or r * .45
    return disc(M, r * 1.25, h * .5, 'dark', 16, w) + disc(M, r, h, ring, 16, w, top=top)


def bolt(M, r=.005, w=None):
    return lathe(M, [(r, -.002), (r, .002), (r * .6, .004), (0, .004)], 'metal', 6, w, False)


def hinge(M, r, w=None, accent='s:orange'):
    return (disc(M, r, r * .45, 'dark', 16, w) + disc(tr(M, z=r * .3), r * .78, r * .3, 'metal', 16, w)
            + disc(tr(M, z=r * .5), r * .42, r * .2, accent, 12, w))


def strut(a, b, n, wd=.022, th=.012, st='s:gray', w=None):
    a, b = np.asarray(a, float), np.asarray(b, float)
    M = basis((a + b) / 2, n, b - a)
    return box(M, (wd, np.linalg.norm(b - a), th), st, .003, 1, w)


def hose(pts, r=.014, w=None, st='rubber'):
    P = spline(pts, 44)
    out = [tube(P, r, st, 8, w, ribs=1)]
    for i, j in ((0, 3), (-1, -4)):
        d = nz(P[j] - P[i])
        out.append(lathe(basis(P[i], d, np.cross(d, [.3, .1, .9])), [(0, -.01), (r * 1.45, -.01), (r * 1.45, .02), (r * 1.2, .026), (0, .026)], 'metal', 12, w))
    return out


def outward(P, ref):
    i, j = P.shape[0] // 2, P.shape[1] // 2
    nn = np.cross(P[i, j + 1] - P[i, j], P[i + 1, j] - P[i, j]); return nn.dot(P[i, j] - ref) > 0


def patch(fn, ref, st, off=.01, th=.014, nu=8, nv=10, w=None, e=.04):
    """Beveled shell over fn(u, v, off) with u, v in 0..1."""
    us = [0, e * .3, e] + list(np.linspace(e, 1 - e, nu)[1:-1]) + [1 - e, 1 - e * .3, 1]; lu = [0, .8, 1] + [1] * (nu - 2) + [1, .8, 0]
    vs = np.array([0, e * .3, e] + list(np.linspace(e, 1 - e, nv)[1:-1]) + [1 - e, 1 - e * .3, 1]); lv = np.array([0, .8, 1] + [1] * (nv - 2) + [1, .8, 0])
    R = np.array([fn(np.full(len(vs), u), vs, off - th * (1 - np.minimum(l, lv))) for u, l in zip(us, lu)])
    return grid_part(R, st, flip=not outward(R, ref), w=w)


def poly(pts):
    """shape from (u, shift, width) keys with crisp corners."""
    a = np.array(pts, float)
    return lambda u: (float(np.interp(u, a[:, 0], a[:, 1])), float(np.interp(u, a[:, 0], a[:, 2])))


# ---------------------------------------------------------------- torso
SP = ['pelvis', 'spine_01', 'spine_02', 'spine_03', 'spine_04', 'spine_05']


def spine_w(P):
    z = P[:, 2]; zs = [B[n][2] for n in SP[1:]]
    out = {}; rem = np.ones(len(P))
    for i, c in enumerate(zs):
        k = sstep(c - .04, c + .04, z) if i < 4 else sstep(c - .08, c + .04, z)
        out[SP[i]] = rem * (1 - k); rem = rem * k
    out[SP[-1]] = rem
    return out


CHEST = {'spine_04': .6, 'spine_05': .4}
TZ0, TZ1 = .83, 1.545
def tz(z): return (z - TZ0) / (TZ1 - TZ0)


def torso():
    g = Grp('Body'); g.w = spine_w
    prof = [(.83, .05, .05, .05), (.86, .12, .10, .11), (.91, .175, .13, .14), (.97, .185, .14, .145), (1.04, .178, .14, .13),
            (1.12, .172, .145, .125), (1.22, .182, .16, .135), (1.32, .198, .17, .15), (1.40, .205, .16, .15), (1.46, .185, .135, .135),
            (1.50, .14, .115, .115), (1.545, .105, .10, .10)]
    path = np.array([(0, -.02, z) for z in np.linspace(TZ0, TZ1, 30)])
    L = Loft(path, [(tz(z), a, b, c) for z, a, b, c in prof], sq=2.5, fold=folds([(tz(1.1), .06), (tz(.93), .05)], .004, 70, 1))
    g(L.skin('f:white', nt=36, na=32, cap0=True, cap1=True))
    for s in (1, -1):
        g(L.plate('f:char', tz(.99), tz(1.42), s * PI / 2, .6, .006, .012, nt=14, na=8, shape=poly([(0, 0, .5), (.3, 0, 1), (1, 0, 1.1)])))
    g(L.plate('f:char', tz(.835), tz(.99), 0, .8, .009, .01, nt=8, na=10, shape=lambda u: (0, 1.4 - .8 * u), w='pelvis'))
    g(L.plate('f:char', tz(.835), tz(.99), PI, .9, .009, .01, nt=8, na=10, shape=lambda u: (0, 1.4 - .6 * u), w='pelvis'))
    g(L.plate('f:char', tz(1.03), tz(1.25), 0, 1.0, .006, .012, nt=10, na=12, shape=poly([(0, 0, .7), (1, 0, 1)])))
    for i, z in enumerate((1.055, 1.112, 1.169)):
        zw = {k: float(v[0]) for k, v in spine_w(np.array([[0, 0, z + .025]])).items() if v[0] > .01}
        for s in (1, -1):
            g(L.plate('s:white' if i != 1 else 's:bone', tz(z), tz(z + .052), s * (.3 + .04 * i), .27 + .04 * i, .016, .018, nt=4, na=8, bulge=.006, bev=.005,
                      shape=poly([(0, -s * .05, .7), (.6, 0, 1), (1, s * .03, .95)]), w=zw))
    # chest shell
    g.w = CHEST
    g(L.plate('s:char', tz(1.225), tz(1.49), 0, 1.4, .012, .02, nt=12, na=18, shape=poly([(0, 0, .6), (.35, 0, 1), (.8, 0, 1), (1, 0, .75)])))
    for s in (1, -1):
        g(L.plate('s:white', tz(1.245), tz(1.475), s * .66, .6, .024, .02, nt=12, na=10, bulge=.012, bev=.008,
                  shape=poly([(0, -s * .1, .55), (.35, 0, 1), (.75, 0, 1), (1, s * .1, .6)])))
        
        g(L.plate('s:white', tz(1.24), tz(1.47), PI + s * .6, .58, .016, .02, nt=8, na=8, shape=taper(.7, .8)))
    g(L.plate('s:bone', tz(1.40), tz(1.485), 0, .3, .026, .02, nt=5, na=6, shape=poly([(0, 0, .6), (1, 0, 1)])))
    # chest pack
    M = basis(V(0, -.215, 1.335), V(0, -1, .08), UP)
    out = rpoly([(-.10, -.065), (.10, -.065), (.135, -.03), (.135, .04), (.115, .065), (-.115, .065), (-.135, .04), (-.135, -.03)], .008)
    g(slab(tr(M, z=-.03), out * 1.05, .03, 's:char', .006))
    g(slab(M, out, .04, 's:white', .01))
    F = tr(M, z=.04)
    g(slab(tr(F, -.045, .005, 0), rpoly([(-.065, -.045), (.06, -.045), (.06, .045), (-.05, .045), (-.065, .03)], .006), .004, 's:char', .003))
    g(box(tr(F, -.06, .008, .004), (.07, .06, .004), 'dark', .0015, 1, top='screen'))
    for i, c in enumerate(('green', 'green', 'amber')):
        g(box(tr(F, -.005, .028 - i * .02, .004), (.014, .01, .006), c, .001, 1))
    g(box(tr(F, .07, .025, 0), (.07, .05, .005), 's:white', .002, 1, top='lexo'))
    g(disc(tr(F, .05, -.028, 0), .014, .012, 'dark', 14, top='port'))
    g(disc(tr(F, .09, -.028, 0), .012, .01, 's:orange', 14))
    g(box(tr(M, 0, .068, .015), (.14, .012, .03), 'dark', .003, 1))
    for s in (1, -1):
        g(box(tr(M, s * .138, .005, .015), (.016, .06, .03), 's:orange' if s > 0 else 'dark', .004, 1))
        g(box(tr(M, s * .08, .075, .0), (.04, .02, .03), 'metal', .004, 1))
        # harness over the shoulder
        pts = [V(s * .085, -.215, 1.40), V(s * .10, -.185, 1.45), V(s * .125, -.12, 1.505), V(s * .135, -.03, 1.53), V(s * .13, .07, 1.515), V(s * .12, .15, 1.46)]
        P = spline(pts, 16); N = nz(P - V(s * .1, -.02, 1.36))
        g(ribbon(P, N, .045, .012, 'strap'))
    g(box(basis(V(.1, -.2, 1.445), V(0, -.8, .6), UP), (.04, .05, .02), 'dark', .005, 2))
    g(box(tr(basis(V(.1, -.2, 1.445), V(0, -.8, .6), UP), z=.01), (.024, .008, .004), 'cyan', .001, 1))
    # round connectors under the pack
    g.w = spine_w
    PORTS = {}
    for s, top in ((1, 'gauge'), (-1, 'port')):
        Mf = L.frame(tz(1.14), s * .95, .01); PORTS[s] = Mf
        g(port(Mf, .026, {'spine_03': .6, 'spine_04': .4}, top=top))
    # neck ring
    g.w = 'spine_05'
    N = basis(V(0, -.02, 1.535), V(0, -.12, 1), FWD)
    g(lathe(N, [(.15, -.035), (.156, -.015), (.15, .005), (.14, .015), (.138, .03), (.125, .035), (.10, .035), (.10, 0)], 's:char', 36))
    g(lathe(N, [(.141, .012), (.144, .016), (.144, .026), (.139, .03)], 'metal', 36))
    g(box(tr(N, 0, .154, -.012), (.04, .014, .016), 's:orange', .004, 1))
    g(lathe(N, [(.105, .0), (.10, .05), (.09, .09)], 'rib', 24))
    # belt
    g.w = 'pelvis'
    g(L.band('strap', tz(.985), tz(1.035), .012, 40, th=.02))
    Mb = L.frame(tz(1.01), 0, .012)
    g(box(Mb, (.08, .065, .025), 'metal', .006, 2))
    g(box(tr(Mb, z=.012), (.05, .04, .008), 'dark', .003, 1))
    g(box(tr(Mb, z=.016), (.03, .006, .004), 'amber', .001, 1))
    for s in (1, -1):
        Mp = L.frame(tz(1.0), s * .95, .02)
        g(box(Mp, (.07, .085, .04), 'f:bone', .012, 2))
        g(box(tr(Mp, 0, .025, .006), (.074, .04, .036), 'f:char', .008, 2))
        g(box(tr(Mp, 0, .0, .024), (.02, .025, .006), 'metal', .002, 1))
        Mh = L.frame(tz(.95), s * PI / 2, .01)
        g(L.plate('s:white', tz(.90), tz(.985), s * PI / 2, .45, .018, .025, nt=6, na=8, shape=taper(.6, 1, .5)))
        g(hinge(tr(Mh, z=.008), .03))
    # groin plate
    g(L.plate('s:white', tz(.865), tz(.978), 0, .42, .016, .02, nt=8, na=8, shape=poly([(0, 0, .35), (.6, 0, 1), (1, 0, .9)]), bulge=.008))
    backpack(g, PORTS)
    return g


def backpack(g, PORTS):
    g.w = CHEST
    M = basis(V(0, .16, 1.30), -FWD, UP)  # local x = -world x
    out = rpoly([(-.15, -.24), (.15, -.24), (.19, -.19), (.19, .17), (.14, .25), (-.14, .25), (-.19, .17), (-.19, -.19)], .025)
    g(slab(tr(M, z=-.04), out * .9, .06, 'dark', .01))
    g(slab(M, out, .15, 's:white', .025))
    F = tr(M, z=.15)
    g(slab(F, rpoly([(-.12, -.2), (.12, -.2), (.15, -.16), (.15, .13), (.11, .2), (-.11, .2), (-.15, .13), (-.15, -.16)], .02), .02, 's:bone', .008))
    F = tr(F, z=.02)
    g(slab(F, rpoly([(-.05, -.17), (.05, -.17), (.06, .16), (-.06, .16)], .01), .012, 's:char', .005))
    for i in range(5):
        g(box(tr(F, 0, .10 - i * .035, .012), (.06, .022, .008), 'green' if i > 1 else ('amber' if i == 1 else 'dark'), .002, 1))
    g(box(tr(F, 0, -.12, .012), (.07, .05, .008), 'dark', .002, 1, top='hazard'))
    for s in (1, -1):
        g(box(tr(F, s * .1, .04, 0), (.055, .13, .01), 'dark', .003, 1, top='vent'))
        g(port(tr(F, s * .1, -.1, 0), .024))
        for y in (.15, -.17): g(bolt(tr(F, s * .115, y, 0)))
        # side tanks
        T = basis(V(s * .215, .25, 1.12), UP, FWD)
        g(lathe(T, [(0, 0), (.025, .005), (.042, .025), (.045, .05), (.045, .30), (.04, .325), (.02, .34), (0, .342)], 's:white', 16))
        for z in (.08, .25): g(lathe(tr(T, z=z), [(.045, 0), (.049, .004), (.049, .026), (.045, .03)], 'dark', 16))
        g(lathe(tr(T, z=.15), [(.045, 0), (.0465, .002), (.0465, .04), (.045, .042)], 's:orange', 16))
        g(box(basis(V(s * .19, .25, 1.29), V(s, 0, 0), UP), (.06, .26, .05), 'dark', .008, 1))
        # thrusters
        Th = basis(V(s * .12, .25, 1.07), V(s * .25, .15, -1), FWD)
        g(lathe(Th, [(.03, -.03), (.035, 0), (.028, .02), (.022, .03)], 'dark', 16))
        g(lathe(Th, [(.022, .03), (.03, .05), (.042, .08), (.038, .08), (.026, .05), (.015, .035), (0, .035)], 'metal', 16))
        g(disc(tr(Th, z=.036), .016, .003, 'cyan', 12))
        SOCK['Thruster_' + ('L' if s > 0 else 'R')] = ('spine_04', X(Th, [0, 0, .08]), Th[:3, 2], FWD)
        # upper rcs
        R = basis(V(s * .165, .24, 1.515), V(s, 0, .8), FWD)
        g(box(R, (.05, .05, .04), 'dark', .008, 2))
        g(disc(tr(R, z=.02), .014, .012, 'metal', 12, top='rubber'))
    g(box(basis(V(0, .24, 1.55), UP, FWD), (.16, .08, .03), 's:char', .008, 2, top='vent'))
    # antenna
    A = V(-.13, .27, 1.53)
    g(cyl(A, A + V(0, 0, .04), .012, .009, 'dark'))
    g(cyl(A, A + V(0, .01, .30), .004, .002, 'dark', 6))
    g(disc(basis(A + V(0, .01, .30), UP, FWD), .006, .008, 'red', 8))
    g(box(basis(V(.0, .24, 1.06), -UP, FWD), (.12, .08, .03), 'dark', .006, 1))
    # hoses from pack to chest
    for s in (1, -1):
        Mf = PORTS[s]; end = X(Mf, [0, 0, .012]); pre = X(Mf, [0, 0, .06])
        if s < 0: pts = [V(s * .17, .2, 1.12), V(s * .235, .12, 1.08), V(s * .245, .0, 1.075), pre + V(-.02, .02, -.03), end]
        else:
            end = V(.2, -.06, 1.01); pts = [V(.17, .2, 1.12), V(.23, .13, 1.09), V(.24, .04, 1.05), end]
            g(port(basis(end, V(1, -.3, 0), UP), .02, 'pelvis'))
        g(hose(pts, .014, mixw(CHEST, spine_w, lambda P: sstep(.18, -.05, P[:, 1]))))


# ---------------------------------------------------------------- arms
def hand_frame(sd):
    h = B['hand_' + sd]; f = nz(B['middle_01_' + sd] - h)
    k = nz(B['index_01_' + sd] - B['pinky_01_' + sd])  # toward thumb
    k = nz(k - f * k.dot(f))
    back = np.cross(k, f) if sd == 'l' else np.cross(f, k)
    return h, f, k, back


def arm(sd):
    s = 1 if sd == 'l' else -1
    g = Grp('Arm' + sd.upper())
    n = lambda b: b + '_' + sd
    sh, el, wr = B[n('upperarm')], B[n('lowerarm')], B[n('hand')]
    h, f, k, back = hand_frame(sd)
    du, dl = nz(el - sh), nz(wr - el)
    W = chain([n('upperarm'), n('lowerarm'), n('hand')], [sh, el, wr, wr + f * .1], [.045, .02])
    W0 = mixw(W, n('clavicle'), lambda P: .5 * sstep(.02, -.06, (P - sh) @ du))
    g.w = W0
    path = spline([sh - du * .07, sh, lerp(sh, el, .5), el, lerp(el, wr, .5), wr + dl * .005], 40)
    tot = .07 + np.linalg.norm(el - sh) + np.linalg.norm(wr - el)
    te = (.07 + np.linalg.norm(el - sh)) / tot
    ua = lambda u: (.07 + u * np.linalg.norm(el - sh)) / tot
    la = lambda u: te + u * (1 - te)
    L = Loft(path, [(0, .03, .03, .03), (.05, .065, .068, .068), (ua(0), .078, .08, .08), (ua(.4), .07, .072, .072), (ua(.85), .06, .062, .062),
                    (te, .058, .06, .06), (la(.25), .06, .062, .062), (la(.7), .05, .052, .052), (1, .042, .044, .044)],
             fold=folds([(te, .08), (ua(.5), .06)], .004, 75, 3))
    out = -s * PI / 2
    g(L.skin('f:white', 0, te - .07, 18, 20, cap0=True))
    g(L.skin('rib', te - .07, te + .07, 6, 20, off=-.002))
    g(L.skin('f:char', te + .07, 1, 10, 20, cap1=True))
    # pauldron
    PW = {n('upperarm'): .75, n('clavicle'): .25}
    g.w = PW
    ax = nz(du + V(s * .1, 0, 0)); ox = nz(np.cross(ax, FWD)) * (1 if np.cross(ax, FWD)[0] * s > 0 else -1); fy = FWD
    cc = sh + V(s * .005, 0, -.005)
    def dome(p0, p1, span, rad=(.10, .108, .10), sh_=None):
        def fn(u, v, off):
            k = sh_(u[0]) if sh_ else 1
            a = (v * 2 - 1) * span * k; p = np.radians(p0 + (p1 - p0) * u)
            d = np.cos(p)[:, None] * (np.cos(a)[:, None] * ox + np.sin(a)[:, None] * fy) - np.sin(p)[:, None] * ax
            loc = np.stack([d @ ox, d @ fy, d @ ax], 1) * np.array(rad)
            return cc + loc[:, :1] * ox + loc[:, 1:2] * fy + loc[:, 2:] * ax + d * off[:, None]
        return fn
    g(patch(dome(-70, 80, 2.0, (.098, .104, .095)), cc, 's:char', .0, .02, 10, 14))
    g(patch(dome(-35, 75, 1.75, (.10, .106, .10), lambda u: .75 + .25 * min(1, u / .35) - .3 * max(0, u - .7) / .3), cc, 's:white', .013, .02, 10, 14))
    g(patch(dome(-58, -38, 1.35, (.108, .11, .125), lambda u: .7 + .3 * u), cc, 's:white', .01, .016, 5, 12))
    g(patch(dome(-18, -8, 1.1, (.10, .106, .10)), cc, 's:orange' if s < 0 else 's:char', .017, .008, 3, 10))
    g(patch(dome(12, 45, .35, (.10, .106, .10), lambda u: 1 - .4 * u), cc, 's:bone', .018, .008, 5, 5))
    g.w = n('upperarm')
    
    g(disc(tr(L.frame(ua(.68), out * .6, .003), rz=180), .024, .004, 'dark', 16, top='patch'))
    # elbow
    EW = {n('upperarm'): .5, n('lowerarm'): .5}
    g(L.plate('s:white', te - .07, te + .07, PI, .9, .014, .02, nt=8, na=10, bulge=.01, shape=taper(.5, .5, .4), w=EW))
    # forearm gauntlet
    g.w = n('lowerarm')
    g(L.plate('s:char', la(.12), la(.9), out, 2.3, .006, .012, nt=10, na=18, shape=taper(.8, .9)))
    g(L.plate('s:white', la(.14), la(.86), out * .8, 1.5, .015, .015, nt=10, na=14, bulge=.006, shape=poly([(0, 0, .7), (.25, 0, 1), (.8, 0, .95), (1, 0, .75)])))
    g(L.plate('s:bone', la(.2), la(.75), -out * .8, .7, .012, .015, nt=6, na=8, shape=taper(.7, .7)))
    # exo brace
    ba = out * 1.45
    p0, p1 = L.pt(te, ba, .024, False), L.pt(la(.85), ba, .024, False)
    n0 = L.normal(la(.5), ba)
    g(strut(p0, p1, n0, .026, .012, 'metal'))
    g(strut(lerp(p0, p1, .2) + n0 * .007, lerp(p0, p1, .7) + n0 * .007, n0, .012, .006, 'dark'))
    g(hinge(basis(p0, L.normal(te, ba), dl), .03, EW))
    g(hinge(basis(p1, n0, dl), .02, accent='s:white'))
    q0 = L.pt(ua(.55), ba, .015, False)
    g(strut(q0, p0, L.normal(ua(.75), ba), .022, .01, 'dark', n('upperarm')))
    g(hinge(basis(q0, L.normal(ua(.55), ba), du), .018, n('upperarm'), 's:white'))
    # wrist ring
    g(L.band('metal', la(.9), 1.0, .008, 20, th=.015))
    g(L.band('dark', la(.935), la(.96), .010, 20, th=.005))
    if s > 0:
        # display on the back of the wrist; its top points to the thumb side and its right to the hand
        c0 = L.center(la(.6)); nb = nz(back - dl * back.dot(dl))
        ang = min(np.linspace(-PI, PI, 360), key=lambda a: -L.normal(la(.6), a).dot(nb))
        o = L.pt(la(.6), ang, .024, False)
        Mw = basis(o, nb, np.cross(nb, dl))
        g(box(Mw, (.135, .098, .03), 's:char', .008, 2))
        g(box(tr(Mw, 0, 0, .012), (.128, .091, .01), 'metal', .003, 1))
        for sx in (1, -1):
            for sy in (1, -1): g(box(tr(Mw, sx * .058, sy * .04, .017), (.012, .012, .006), 's:orange' if sx == sy else 's:char', .002, 1))
        g(box(tr(Mw, -.07, 0, 0), (.01, .05, .016), 'dark', .003, 1))
        g(box(tr(Mw, -.071, 0, .008), (.004, .03, .004), 'green', .001, 1))
        for t in (.42, .78): g(L.band('s:char', la(t) - .015, la(t) + .015, .02, 20, th=.02))
        hw, hh, zz = SCREEN_W / 2, SCREEN_H / 2, .0175
        q = np.array([[-hw, -hh, zz], [hw, -hh, zz], [hw, hh, zz], [-hw, hh, zz]])
        g(Part(X(Mw, q), [(0, 1, 2, 3)], [[(0, 0), (1, 0), (1, 1), (0, 1)]], 'WristScreen', None, False))
        SOCK['WristDisplay_L'] = (n('lowerarm'), X(Mw, [0, 0, zz + .001]), Mw[:3, 2], Mw[:3, 1])
    else:
        Mw = L.frame(la(.5), out * .4, .018)
        g(box(Mw, (.05, .09, .016), 's:bone', .005, 2))
        g(box(tr(Mw, 0, .0, .008), (.03, .06, .005), 'dark', .002, 1, top='vent'))
        g(box(tr(Mw, 0, .055, 0), (.03, .012, .012), 's:orange', .003, 1))
    hand(g, sd)


def hand(g, sd):
    s = 1 if sd == 'l' else -1
    n = lambda b: b + '_' + sd
    h, f, k, back = hand_frame(sd)
    g.w = n('hand')
    kn = np.mean([B[n(x + '_01')] for x in ('index', 'middle', 'ring', 'pinky')], 0)
    Lp = np.linalg.norm(kn - h)
    path = np.array([h + f * t for t in np.linspace(-.02, Lp + .012, 8)])
    path = path + (kn - h - f * (kn - h).dot(f)) * np.linspace(0, 1, 8)[:, None]
    P = Loft(path, [(0, .038, .03, .03), (.2, .04, .025, .025), (.5, .046, .021, .022), (.85, .048, .017, .018), (1, .041, .009, .009)], ref=back, sq=2.6)
    g(P.skin('f:char', nt=10, na=16, cap0=True, cap1=True))
    g(P.plate('s:white', .25, .82, 0, 1.0, .006, .01, nt=6, na=8, shape=taper(.7, 1, .4), bev=.003))
    g(P.plate('rubber', .3, .85, PI, .9, .003, .006, nt=4, na=6, bev=.002))
    g(P.band('rubber', .0, .18, .004, 16, th=.008))
    for fn, r in (('thumb', .0135), ('index', .0115), ('middle', .0118), ('ring', .0113), ('pinky', .0105)):
        j = [B[n('%s_0%d' % (fn, i))] for i in (1, 2, 3)]
        tip = j[2] + (j[2] - j[1]) * (1.0 if fn != 'thumb' else 1.1)
        d0 = nz(j[1] - j[0])
        st = j[0] - d0 * (.012 if fn != 'thumb' else .01)
        W = chain([n('hand'), n(fn + '_01'), n(fn + '_02'), n(fn + '_03')], [st - d0 * .02, j[0], j[1], j[2], tip], .006)
        pth = spline([st, j[0], j[1], j[2], tip], 12)
        rr = r * (1.5 if fn == 'thumb' else 1.1)
        F = Loft(pth, [(0, rr, rr, rr), (.25, r * 1.05, r * 1.05, r * 1.05), (.6, r, r, r), (.88, r * .92, r * .92, r * .92), (.96, r * .65, r * .65, r * .65), (1, r * .2, r * .2, r * .2)], ref=back)
        g(F.skin('f:char', nt=12, na=8, cap1=True, w=W))
        g(F.skin('f:bone' if fn != 'thumb' else 'f:char', .2, .7, 6, 8, off=.0008, w=W))
        g(F.skin('rubber', .72, 1, 5, 8, off=.0012, cap1=True, w=W))
        if fn != 'thumb':
            g(F.plate('s:white', .25, .45, 0, 1.0, .003, .005, nt=3, na=5, bev=.0015, w=n(fn + '_01')))
    # sockets
    palm = h + f * (Lp * .72) - back * .04
    up = nz(k); fwd = nz(f - up * f.dot(up))
    S = sd.upper()
    SOCK['HandSocket_' + S] = (n('hand'), palm, fwd, up)
    if sd == 'r':
        # The converter handle runs diagonally in tool space, so the tool is pitched up in the hand.
        a = math.radians(TOOL_TILT)
        tf = nz(fwd * math.cos(a) + up * math.sin(a)); tu = nz(up * math.cos(a) - fwd * math.sin(a))
        grip = h + f * (Lp * .78) - back * .042
        SOCK['ToolSocket_R'] = (n('hand'), grip - tf * GRIP[0] - tu * GRIP[1], tf, tu)


# ---------------------------------------------------------------- legs
def leg(sd):
    s = 1 if sd == 'l' else -1
    g = Grp('Leg' + sd.upper()); n = lambda b: b + '_' + sd
    hp, kn, an, ba = B[n('thigh')], B[n('calf')], B[n('foot')], B[n('ball')]
    W = chain([n('thigh'), n('calf'), n('foot')], [hp, kn, an, an - UP * .1], [.05, .03])
    W0 = mixw(W, 'pelvis', lambda P: .6 * sstep(.86, .97, P[:, 2]))
    g.w = W0
    Z0, Z1 = .99, .10
    t_ = lambda z: (Z0 - z) / (Z0 - Z1)
    def c(z):
        if z > kn[2]: p = lerp(kn, hp, (z - kn[2]) / (hp[2] - kn[2]))
        else: p = lerp(an, kn, (z - an[2]) / (kn[2] - an[2]))
        return V(p[0] + s * .008 * float(sstep(.5, .8, z)), p[1] - .012 * float(sstep(.5, .7, z)), z)
    path = np.array([c(z) for z in np.linspace(Z0, Z1, 40)])
    pr = [(.99, .07, .09, .09), (.93, .10, .125, .125), (.84, .103, .122, .118), (.72, .095, .11, .10), (.60, .08, .09, .085), (.52, .074, .08, .076),
          (.46, .074, .076, .08), (.38, .078, .076, .095), (.26, .064, .064, .07), (.16, .058, .06, .06), (.10, .056, .06, .06)]
    L = Loft(path, [(t_(z), a, b, d) for z, a, b, d in pr], fold=folds([(t_(.52), .07), (t_(.2), .06), (t_(.8), .06)], .005, 95, 7))
    out = -s * PI / 2
    g(L.skin('f:white', 0, t_(.6), 24, 24, cap0=True))
    g(L.skin('f:char', t_(.6), t_(.44), 10, 24))
    g(L.skin('f:white', t_(.44), 1, 16, 24))
    g(L.plate('f:char', t_(.9), t_(.59), -out, .6, .008, .012, nt=12, na=6))
    # thigh armor
    g.w = n('thigh')
    shp = poly([(0, 0, .7), (.15, 0, 1), (.6, -out * .1, 1), (1, -out * .25, .5)])
    g(L.plate('s:char', t_(.87), t_(.605), out * .6, 1.3, .008, .015, nt=12, na=14, shape=shp))
    g(L.plate('s:white', t_(.855), t_(.62), out * .6, 1.15, .018, .016, nt=12, na=14, bulge=.01, bev=.007, shape=shp))
    g(L.plate('s:char', t_(.80), t_(.69), out * 1.0, .3, .026, .012, nt=6, na=5, shape=poly([(0, 0, .6), (.3, 0, 1), (1, 0, .8)])))
    g(L.plate('s:orange', t_(.815), t_(.80), out * .35, .4, .028, .01, nt=3, na=6, bev=.003))
    g(L.band('strap', t_(.70), t_(.675), .006, 24))
    if s < 0:
        Mp = L.frame(t_(.73), out * .25, .032)
        Mp = basis(Mp[:3, 3], Mp[:3, 2], UP)
        g(box(Mp, (.075, .095, .03), 'f:bone', .01, 2))
        g(box(tr(Mp, 0, .03, .006), (.079, .04, .026), 'f:char', .008, 2))
        g(box(tr(Mp, 0, .005, .02), (.02, .028, .006), 'metal', .002, 1))
    else:
        g(decal(L, 'lexo', t_(.73), out * .3, .035, .3, .028, flipv=True))
    # knee
    KW = {n('thigh'): .25, n('calf'): .75}
    g.w = KW
    ks = poly([(0, 0, .55), (.3, 0, 1), (.65, 0, .95), (1, 0, .45)])
    g(L.plate('s:char', t_(.59), t_(.425), 0, 1.2, .012, .02, nt=10, na=12, shape=ks))
    g(L.plate('s:white', t_(.575), t_(.44), 0, .9, .026, .02, nt=10, na=10, bulge=.014, shape=ks, bev=.007))
    g(L.plate('s:char', t_(.535), t_(.48), 0, .3, .041, .012, nt=5, na=6, bev=.004, shape=ks))
    # shin
    g.w = n('calf')
    ss_ = poly([(0, 0, .7), (.2, 0, 1), (.6, 0, .85), (1, 0, .6)])
    g(L.plate('s:char', t_(.425), t_(.215), 0, 1.35, .008, .015, nt=10, na=14, shape=ss_))
    g(L.plate('s:white', t_(.415), t_(.225), 0, 1.2, .017, .015, nt=10, na=14, bulge=.01, bev=.006, shape=ss_))
    g(L.plate('s:bone', t_(.38), t_(.27), 0, .35, .028, .01, nt=5, na=5, shape=poly([(0, 0, 1), (1, 0, .5)])))
    g(L.plate('s:char', t_(.40), t_(.27), PI, .8, .012, .015, nt=6, na=8, shape=ss_))
    # leg exo
    a = out * 1.2
    p0, p1, p2 = L.pt(t_(.84), a, .03, False), L.pt(t_(.503), a, .02, False), L.pt(t_(.17), a, .03, False)
    nn = V(s, 0, 0)
    g(strut(p0, p1, nn, .03, .014, 's:char', n('thigh')))
    g(strut(lerp(p0, p1, .15) + nn * .008, lerp(p0, p1, .8) + nn * .008, nn, .014, .006, 's:gray', n('thigh')))
    g(strut(p1, p2, nn, .028, .014, 'metal'))
    g(cyl(lerp(p1, p2, .1) + V(0, .028, 0), lerp(p1, p2, .5) + V(0, .028, 0), .011, .011, 's:char'))
    g(cyl(lerp(p1, p2, .5) + V(0, .028, 0), lerp(p1, p2, .85) + V(0, .02, 0), .006, .006, 'metal'))
    g(hinge(basis(p1, nn, UP), .036, {n('thigh'): .5, n('calf'): .5}))
    g(hinge(basis(p0, nn, UP), .026, n('thigh'), 's:white'))
    g(hinge(basis(p2, nn, UP), .024, accent='s:white'))
    boot(g, sd, s)


def boot(g, sd, s):
    n = lambda b: b + '_' + sd
    an, ba = B[n('foot')], B[n('ball')]
    fw = nz(V(ba[0] - an[0], ba[1] - an[1], 0)); sd_ = np.cross(fw, UP)
    o = V(an[0], an[1], 0)
    W = mixw(n('foot'), n('ball'), lambda P: sstep(.11, .17, (P - o) @ fw))
    g.w = W
    # footprint sections along forward: d, half width, top
    sec = [(-.10, .004, .04), (-.097, .03, .08), (-.085, .048, .12), (-.05, .057, .16), (.01, .06, .17), (.06, .063, .135), (.11, .066, .105), (.16, .065, .09), (.20, .058, .08), (.222, .045, .07), (.234, .025, .058), (.238, .004, .04)]
    sec = spline(sec, 24); sec[:, 1] = np.maximum(sec[:, 1], .002)
    def sect(d, w, top, z0=.03, grow=0, m=18, a0=-PI / 2, a1=PI / 2):
        a = np.linspace(a0, a1, m)
        x = np.sin(a); z = np.cos(a)
        x = np.sign(x) * np.abs(x) ** .75; z = np.maximum(z, 0) ** .8
        return o + fw * d + sd_[None] * (x * (w + grow))[:, None] + UP * (z0 + z * (top - z0 + grow))[:, None]
    g(grid_part(np.array([sect(*q) for q in sec]), 'f:white'))
    def shellp(d0, d1, st, grow, a0=-1.5, a1=1.5, w=None, m=14, k=None):
        ds = np.linspace(d0, d1, 10); R = []
        for i, d in enumerate(ds):
            wd, tp = np.interp(d, sec[:, 0], sec[:, 1]), np.interp(d, sec[:, 0], sec[:, 2])
            e = grow if (0 < i or d0 < -.099) and (i < 9 or d1 > .237) else -.004; q = k(i / 9) if k else 1
            dd = d + (grow * .6 if d > .2 else -grow * .6 if d < -.08 else 0)
            R.append(sect(dd, wd, tp, .03, e, m, a0 * q, a1 * q))
        g(grid_part(np.array(R), st, w=w))
    shellp(.16, .238, 's:white', .006, -1.57, 1.57)
    shellp(.03, .15, 's:white', .007, -1.1, 1.1, n('foot'), k=lambda u: .75 + .25 * u)
    shellp(.075, .098, 's:char', .011, -1.57, 1.57, n('foot'))
    shellp(-.10, -.045, 's:char', .006, -1.57, 1.57, n('foot'))
    ol = [(d, w + .008) for d, w, _ in sec]
    ol = np.array([(w, d) for d, w in ol] + [(-w, d) for d, w in ol[::-1]]); ol[:, 1] = .07 + (ol[:, 1] - .07) * 1.04
    Md = np.eye(4); Md[:3, 0] = -sd_; Md[:3, 1] = fw; Md[:3, 2] = -UP; Md[:3, 3] = o + UP * .034
    g(slab(Md, ol * [-1, 1], .034, 'rubber', .008, rings=1))
    Md2 = Md.copy(); Md2[:3, 3] = o + UP * .04
    g(slab(Md2, ol * [-1.03, 1.003], .012, 's:char', .003, rings=1))
    path = np.array([V(an[0], an[1], z) for z in np.linspace(.07, .215, 6)])
    A = Loft(path, [(0, .064, .07, .08), (.4, .068, .072, .072), (1, .072, .076, .075)])
    AW = mixw(n('foot'), n('calf'), lambda P: sstep(.09, .17, P[:, 2]))
    g(A.skin('f:char', nt=6, na=20, w=AW))
    g(A.plate('s:char', .2, .6, s * PI / 2, .5, .008, .01, nt=4, na=5, w=n('foot')))
    g(A.band('s:white', .62, 1.0, .007, 20, th=.015, w=n('calf')))
    g(A.band('s:orange', .7, .77, .0095, 20, th=.005, w=n('calf')))


# ---------------------------------------------------------------- helmet
HC = V(0, -.03, 1.69)          # helmet center
HR = V(.146, .168, .162)
EYE = V(0, -.045, 1.695)
PIV = V(0, -.03, 1.69)
SHADE_UP = 92.0
YW, PT, PB = 62, 36, 40


def hdir(yaw, pit):
    """yaw +right (=-X), degrees."""
    y, p = np.radians(yaw), np.radians(pit)
    return np.stack([-np.sin(y) * np.cos(p), -np.cos(y) * np.cos(p), np.sin(p) + 0 * y], -1)


def hsurf(d, off=0.0):
    d = nz(d); e = 2.15
    r = (np.abs(d / HR) ** e).sum(-1) ** (-1 / e)
    chin = .02 * sstep(-.1, -.75, d[..., 2]) * sstep(-.2, .8, -d[..., 1])
    return HC + d * (r + chin + off)[..., None]


def win(c, s_, grow=0.0):
    """Window coords in the unit disc-like squircle -> yaw, pitch."""
    yaw = (YW + grow) * c * (1 - .18 * np.maximum(-s_, 0) ** 2)
    pit = np.where(s_ > 0, PT + grow, PB + grow) * s_ - 3
    return yaw, pit


EX = 2.8
def opening(th, grow=0.0):
    c, s_ = np.cos(th), np.sin(th); e = 2 / EX
    return hdir(*win(np.sign(c) * np.abs(c) ** e, np.sign(s_) * np.abs(s_) ** e, grow))


def slerp(a, b, t):
    om = np.arccos(np.clip((a * b).sum(-1, keepdims=True), -1, 1)); t = np.asarray(t)
    return (np.sin((1 - t) * om) * a + np.sin(t * om) * b) / np.maximum(np.sin(om), 1e-6)


def helmet():
    g = Grp('Helmet'); g.w = 'helmet'
    th = np.linspace(0, 2 * PI, 56, endpoint=False)
    E = opening(th); back = nz(V(0, 1, -.1))
    def shell(off, n=18, zcut=1.56):
        P = np.array([hsurf(slerp(E, np.broadcast_to(back, E.shape), t), off) for t in np.linspace(0, 1, n) ** 1.3])
        P[..., 2] = np.maximum(P[..., 2], zcut); return P
    P = shell(0, 20); fl = not outward(P, HC)
    g(grid_part(P, 's:white', True, flip=fl))
    g(grid_part(shell(-.03, 12, 1.565), 's:char', True, flip=not fl))
    rim = np.array([hsurf(opening(th, a), o) for a, o in ((3, -.032), (-6, -.034), (-9, -.031), (-9, -.027), (-1.5, -.025), (-1.5, -.008), (0, .003), (2, .005), (4, .003), (5, -.003))])
    g(grid_part(rim, 's:gray', True, flip=fl))

    def hp(st, y0, y1, p0, p1, off=.008, th_=.012, ny=12, npit=6, shape=None):
        def fn(u, v, o):
            k = shape(u[0]) if shape else 1
            c, hw = (y0 + y1) / 2, (y1 - y0) / 2 * k
            return hsurf(hdir(c - hw + 2 * hw * v, p0 + (p1 - p0) * u), o)
        g(patch(fn, HC, st, off, min(th_, off + .006), npit, ny))
    hp('s:char', -58, 58, 40, 57, .01, .014, 16, 5, lambda u: 1 - .3 * u)
    hp('s:white', -44, 44, 44, 59, .017, .012, 14, 5, lambda u: 1 - .3 * u)
    hp('s:orange', -26, 26, 48, 51, .02, .006, 10, 3)
    # crown spine
    def spine(u, v, o):
        a = np.radians(62 + 150 * u); x = (v * 2 - 1) * .22
        d = np.stack([x, -np.cos(a), np.sin(a)], -1); return hsurf(d, o)
    g(patch(spine, HC, 's:bone', .008, .012, 14, 4))
    for s in (1, -1):
        a, b = sorted((s * 70, s * 130))
        hp('s:char', a, b, -42, -18, .006, .01, 10, 5, lambda u: .7 + .3 * u)
        a, b = sorted((s * 76, s * 122))
        hp('s:white', a, b, -38, -22, .012, .01, 8, 4, lambda u: .75 + .25 * u)
        d = hdir(s * 95, 2); M = basis(hsurf(d, -.006), d, UP)
        g(disc(M, .045, .014, 's:bone', 20))
        g(hinge(tr(M, z=.012), .032))
    hp('s:char', 145, 215, -35, 5, .01, .014, 10, 6, lambda u: 1 - .25 * u)
    d = hdir(180, -14); g(box(basis(hsurf(d, .01), d, UP), (.08, .04, .01), 'dark', .003, 1, top='vent'))
    d = hdir(180, 25); g(box(basis(hsurf(d, .009), d, UP), (.05, .045, .008), 's:white', .002, 1, top='l07'))
    # chin guard
    hp('s:char', -30, 30, -62, -49, .008, .012, 10, 4, lambda u: .7 + .3 * u)
    # lamp on the right
    d = hdir(84, 28); p = hsurf(d, .008)
    g(box(basis(p, V(-1, 0, .4), UP), (.065, .03, .028), 'dark', .007, 2))
    Lm = basis(p + V(-.012, -.032, .005), FWD, UP)
    g(disc(Lm, .013, .008, 'metal', 14, top='cyan'))
    SOCK['FlashlightSocket'] = ('helmet', X(Lm, [0, 0, .015]), FWD, UP)
    N = basis(V(0, -.02, 1.55), V(0, -.12, 1), FWD)
    g(lathe(N, [(.118, -.01), (.124, .0), (.126, .025), (.115, .04)], 'dark', 32))
    g(lathe(N, [(.125, .02), (.0, .02)], 'rubber', 24))
    for s in (1, -1):
        d = hdir(s * 22, -38); p = hsurf(d, -.036)
        g(box(basis(p, EYE - p, UP), (.03, .008, .006), 'dark', .002, 1, top='cyan' if s > 0 else 'amber'))
    SOCK['CameraSocket'] = ('camera', EYE, FWD, UP)

    def layer(name, off, rot=0, bone='helmet', grow=1.5, kw=1.0, kh=1.0):
        gg = Grp(name); gg.w = bone
        ny, nx = 15, 23
        v, u = np.meshgrid(np.linspace(-1, 1, ny), np.linspace(-1, 1, nx), indexing='ij')
        m = np.maximum(abs(u), abs(v)); r = (abs(u) ** EX + abs(v) ** EX) ** (1 / EX)
        k = np.where(r > 0, m / np.maximum(r, 1e-9), 0)
        P = hsurf(hdir(*win(u * k * kw, v * k * kh, grow)), off)
        Q = P - EYE
        ey = np.degrees(np.arctan2(-Q[..., 0], -Q[..., 1])); ep = np.degrees(np.arctan2(Q[..., 2], np.hypot(Q[..., 0], Q[..., 1])))
        uv = np.stack([.5 + ey / 2 / abs(ey).max(), (ep - ep.min()) / np.ptp(ep)], -1).clip(0, 1)
        if name == 'CrackHeavy':
            i = np.unravel_index(np.argmin(((uv - [.47, .51]) ** 2).sum(-1)), uv.shape[:2])
            SOCK['LeakSocket'] = ('helmet', P[i], nz(EYE - P[i]), UP)
        if name == 'VisorGlass': print('VISOR yaw', ey.min(), ey.max(), 'pit', ep.min(), ep.max(), 'dist', np.linalg.norm(Q, axis=-1).min())
        if rot:
            a = math.radians(rot); R = np.array([[1, 0, 0], [0, math.cos(a), math.sin(a)], [0, -math.sin(a), math.cos(a)]])
            P = (P - PIV) @ R.T + PIV
        gg(grid_part(P, name, uvs=uv, flip=outward(P, HC) != (name == 'VisorOuter')))
        return P
    layer('VisorGlass', -.012)
    layer('CrackLight', -.0135)
    layer('CrackHeavy', -.015)
    S = layer('VisorShade', -.021, SHADE_UP, 'sunshade', 0, .92, 1.0)
    Q = S.reshape(-1, 3) - EYE; Q = Q[(Q[:, 1] < 0) & (abs(Q[:, 0]) < -Q[:, 1] * 1.4)]
    print('SHADE lowest front pitch', np.degrees(np.arctan2(Q[:, 2], np.hypot(Q[:, 0], Q[:, 1]))).min())
    layer('VisorOuter', -.010)


def build():
    torso(); arm('l'); arm('r'); leg('l'); leg('r'); helmet()
    return MESHES
