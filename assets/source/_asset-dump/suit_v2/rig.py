"""Pose solver for the v2 suit. Character space: x right, y forward, z up, meters."""
import json, math, os
import numpy as np
import suit_common as C

D = json.load(open(os.path.join(C.WORK, 'manny.json')))
SOCKJ = json.load(open(os.path.join(C.EXTRA, 'suit_v2_sockets.json')))
FLIP = np.diag([-1., -1, 1])  # blender <-> char


def nz(v):
    v = np.asarray(v, float); return v / max(np.linalg.norm(v), 1e-12)


def u2c(v): return np.array([-v[0], v[1], v[2]], float)   # ue -> char
def c2b(v): return np.asarray(v, float) @ FLIP


def q2m(q):
    x, y, z, w = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def m2q(m):
    t = np.trace(m)
    if t > 0:
        s = math.sqrt(t + 1) * 2; q = [(m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, s / 4]
    else:
        i = int(np.argmax(np.diag(m))); j, k = (i + 1) % 3, (i + 2) % 3
        s = math.sqrt(1 + m[i, i] - m[j, j] - m[k, k]) * 2; q = [0, 0, 0, (m[k, j] - m[j, k]) / s]
        q[i] = s / 4; q[j] = (m[j, i] + m[i, j]) / s; q[k] = (m[k, i] + m[i, k]) / s
    return np.array(q)


def slerp(a, b, t):
    qa, qb = m2q(a), m2q(b)
    if qa @ qb < 0: qb = -qb
    d = min(1, qa @ qb)
    if d > .9995: return q2m(nz(qa + (qb - qa) * t))
    th = math.acos(d); return q2m((math.sin((1 - t) * th) * qa + math.sin(t * th) * qb) / math.sin(th))


def R(axis, deg):
    x, y, z = nz(axis); a = math.radians(deg); c, s = math.cos(a), math.sin(a); k = 1 - c
    return np.array([[c + x * x * k, x * y * k - z * s, x * z * k + y * s], [y * x * k + z * s, c + y * y * k, y * z * k - x * s], [z * x * k - y * s, z * y * k + x * s, c + z * z * k]])


def E(p=0, y=0, r=0):
    """pitch +up, yaw +right, roll +right side down."""
    return R((0, 0, 1), -y) @ R((1, 0, 0), p) @ R((0, 1, 0), r)


def frame(a, b):
    """Columns: a, b-ish, a x b."""
    a = nz(a); b = np.asarray(b, float); b = nz(b - a * (a @ b)); return np.column_stack([a, b, np.cross(a, b)])


def align(a0, b0, a1, b1): return frame(a1, b1) @ frame(a0, b0).T


# skeleton
NAMES, PAR, REST, UER = [], {}, {}, {}
for b in D['bones']:
    NAMES.append(b['name']); PAR[b['name']] = None if b['parent'] == 'None' else b['parent']
    REST[b['name']] = u2c(b['w']['t']) / 100; UER[b['name']] = q2m(b['w']['q'])
FWDU = np.array([[0, -1, 0], [1, 0, 0], [0, 0, 1.]])
for n, p, pos in (('helmet', 'head', (0, .03, 1.69)), ('sunshade', 'helmet', (0, .03, 1.69)), ('camera', 'helmet', (0, .045, 1.695))):
    NAMES.append(n); PAR[n] = p; REST[n] = np.array(pos, float); UER[n] = FWDU
ORDER = []
def _add(n):
    if n in ORDER: return
    if PAR[n]: _add(PAR[n])
    ORDER.append(n)
for n in NAMES: _add(n)

SOCK = {k: (v['bone'], u2c(v['pos']) / 100, u2c(v['fwd']), u2c(v['up'])) for k, v in SOCKJ.items()}
FING = ('index', 'middle', 'ring', 'pinky')
SPINE = ['spine_01', 'spine_02', 'spine_03', 'spine_04', 'spine_05']
SHADE = 92.0
MAXPITCH = 80.0
# Moves the eye in every clip from the rest camera bone, in helmet axes. The game turns the helmet
# about the animated camera bone, so the offset has to live in the clips.
EYE_SHIFT = np.array([0, .005, -.010])  # 5 mm toward the visor, 10 mm down, so the top rim is out of view


class Hand:
    def __init__(s, sd):
        s.sd = sd; s.sg = -1 if sd == 'l' else 1
        g = lambda n: REST[n + '_' + sd]
        s.h = g('hand'); s.f = nz(g('middle_01') - s.h)
        k = g('index_01') - g('pinky_01'); s.k = nz(k - s.f * (k @ s.f))
        s.back = np.cross(s.k, s.f) if sd == 'l' else np.cross(s.f, s.k)
        s.ax = np.cross(s.f, -s.back)  # curl axis
        s.palm = SOCK['HandSocket_' + sd.upper()][1]


H = {sd: Hand(sd) for sd in 'lr'}

# Right-hand sockets are fitted here and written to the mesh by update_anims.py.
# Same converter grip as model.py: the handle runs diagonally, so the tool is pitched up in the hand.
TOOL_TILT, GRIP, GRIP_ALONG, GRIP_OUT = 38.0, (-.122, .012), .78, .042
# AstrosolHeldItems centers items 2 cm ahead of and 1.5 cm left of HandSocket_R, with their bases
# about 2.5 cm below it. This offset, in hold_item view axes, seats that base on the middle of the palm.
ITEM_F, ITEM_BACK = (-.6, 1, .12), (.1, .15, -1)
ITEM_SEAT = np.array([.015, -.02, .022])


def fit_sockets():
    h = H['r']; lp = np.linalg.norm(np.mean([REST[x + '_01_r'] for x in FING], 0) - h.h)
    a = math.radians(TOOL_TILT)
    tf = nz(h.f * math.cos(a) + h.k * math.sin(a)); tu = nz(h.k * math.cos(a) - h.f * math.sin(a))
    grip = h.h + h.f * (lp * GRIP_ALONG) - h.back * GRIP_OUT
    SOCK['ToolSocket_R'] = ('hand_r', grip - tf * GRIP[0] - tu * GRIP[1], tf, tu)
    seat = h.h + h.f * (lp * .6) - h.back * .024
    SOCK['HandSocket_R'] = ('hand_r', seat + align(h.f, h.back, ITEM_F, ITEM_BACK).T @ ITEM_SEAT, h.f, h.k)


fit_sockets()


def hand_rot(sd, f, back):
    h = H[sd]; return align(h.f, h.back, f, back)


def ik(a, t, l1, l2, pole):
    d = t - a; L = np.linalg.norm(d); n = d / L
    L2 = min(max(L, abs(l1 - l2) + .01), (l1 + l2) * .999)
    x = (l1 * l1 - l2 * l2 + L2 * L2) / (2 * L2); hgt = math.sqrt(max(l1 * l1 - x * x, 0))
    p = np.asarray(pole, float); p = nz(p - n * (p @ n))
    return a + n * x + p * hgt, a + n * L2


def dist(a, b): return np.linalg.norm(REST[a] - REST[b])


def solve(P):
    """P -> {bone: (delta R, pos)} in char space."""
    G = {}
    def put(n, Rd, pos=None):
        p = PAR[n]
        if pos is None: pos = G[p][1] + G[p][0] @ (REST[n] - REST[p])
        G[n] = (Rd, pos); return pos
    def at(n):
        p = PAR[n]; return G[p][1] + G[p][0] @ (REST[n] - REST[p])
    G['root'] = (np.eye(3), np.zeros(3))
    Rp = E(*P['pel']) @ R((0, 0, 1), P.get('twist', 0)); put('pelvis', Rp, REST['pelvis'] + np.asarray(P['pos']))
    Rc = Rp
    for i, n in enumerate(SPINE):
        Rc = Rp @ E(*(np.asarray(P['spn']) * (i + 1) / 5)); put(n, Rc)
    # look is absolute (pitch, yaw, roll)
    lk = np.array(P['look'], float); lk[0] = np.clip(lk[0], -MAXPITCH, MAXPITCH)
    Rh = E(*lk)
    put('neck_01', slerp(Rc, Rh, .3)); put('neck_02', slerp(Rc, Rh, .6)); put('head', Rh)
    put('helmet', Rh); put('camera', Rh, at('camera') + Rh @ EYE_SHIFT); put('sunshade', Rh @ E(-SHADE * P['shade']))
    for sd in 'lr':
        n = lambda b: b + '_' + sd; h = H[sd]
        cl = P['cl' + sd]  # (raise, forward)
        put(n('clavicle'), Rc @ R((0, 1, 0), -h.sg * cl[0]) @ R((0, 0, 1), h.sg * cl[1]))
        sh = at(n('upperarm'))
        l1, l2 = dist(n('upperarm'), n('lowerarm')), dist(n('lowerarm'), n('hand'))
        # arm target in chest space unless absolute given
        tgt, Rhand, pole = P['arm' + sd](G, sh) if callable(P['arm' + sd]) else P['arm' + sd]
        el, wr = ik(sh, tgt, l1, l2, pole)
        lk_ = P.get('lock' + sd, 0)
        if lk_ > 0 and P.get('elbow' + sd):
            # put the elbow where the forearm lines up with the wanted hand
            want = tgt - (Rhand @ nz(REST[n('hand')] - REST[n('lowerarm')])) * l2
            el2 = sh + nz(want - sh) * l1; wr2 = el2 + nz(tgt - el2) * l2
            el = sh + nz((el + (el2 - el) * lk_) - sh) * l1; wr = el + nz((wr + (wr2 - wr) * lk_) - el) * l2
        d0u, d0l = nz(REST[n('lowerarm')] - REST[n('upperarm')]), nz(REST[n('hand')] - REST[n('lowerarm')])
        ax0 = nz(np.cross(d0u, d0l)); ax1 = nz(np.cross(el - sh, wr - el))
        if np.linalg.norm(np.cross(nz(el - sh), nz(wr - el))) < .05: ax1 = nz(np.cross(el - sh, -np.asarray(pole)))
        Ru = align(d0u, ax0, el - sh, ax1); Rl = align(d0l, ax0, wr - el, ax1)
        if Rhand is None: Rhand = Rl
        if P.get('lock' + sd, 0) > 0: Rl = slerp(Rl, align(d0l, h.back, wr - el, Rhand @ h.back), P['lock' + sd])
        # share twist with the forearm
        fa = nz(wr - el); rel = Rhand @ Rl.T
        q = m2q(rel); tw = np.array([*(fa * (q[:3] @ fa)), q[3]]); tw = q2m(nz(tw)) if np.linalg.norm(tw) > 1e-6 else np.eye(3)
        put(n('upperarm'), Ru); put(n('upperarm_twist_01'), Ru); put(n('upperarm_twist_02'), Ru)
        put(n('lowerarm'), Rl); put(n('lowerarm_twist_02'), slerp(np.eye(3), tw, .4) @ Rl); put(n('lowerarm_twist_01'), slerp(np.eye(3), tw, .8) @ Rl)
        put(n('hand'), Rhand)
        cu = np.broadcast_to(np.asarray(P['cu' + sd], float), (5,))
        for fi, fn in enumerate(FING):
            put(n(fn + '_metacarpal'), Rhand); Rf = Rhand
            for j, m in zip((1, 2, 3), (62, 75, 45)):
                Rf = Rf @ R(Rhand @ h.ax, cu[fi] * m); put(n('%s_0%d' % (fn, j)), Rf)
        t0 = nz(REST[n('thumb_02')] - REST[n('thumb_01')]); tax = nz(np.cross(t0, nz(-h.back - h.k * .8)))
        Rt = Rhand
        for j, m in zip((1, 2, 3), (22, 35, 40)):
            Rt = Rt @ R(Rhand @ tax, cu[4] * m); put(n('thumb_0%d' % j), Rt)
        fp = P.get('fing' + sd)
        if fp and fp[0] > 0:
            # explicit finger pose in hand space (along fingers, toward thumb, out of back of hand)
            w_, bends, spread, thumb = fp
            hs = lambda v: h.f * v[0] + h.k * v[1] + h.back * v[2]
            def chain(fn, dirs):
                prev = None
                for j in (1, 2, 3):
                    b = n('%s_0%d' % (fn, j))
                    d0 = nz(REST[n('%s_0%d' % (fn, j + 1))] - REST[b]) if j < 3 else nz(REST[b] - REST[n('%s_02' % fn)])
                    d1 = nz(hs(dirs[j - 1]))
                    ref = h.k if fn != 'thumb' else h.back
                    Rf = Rhand @ align(d0, ref, d1, ref)
                    put(b, slerp(G[b][0], Rf, w_))
            for fi, fn in enumerate(FING):
                a = 0; dirs = []; sp = math.radians(spread[fi])
                for bd in bends[fi]:
                    a += math.radians(bd); dirs.append((math.cos(a) * math.cos(sp), math.cos(a) * math.sin(sp), -math.sin(a)))
                chain(fn, dirs)
            chain('thumb', thumb)
        # leg
        hp = at(n('thigh')); ft, Rf_, kp = P['leg' + sd]
        l1, l2 = dist(n('thigh'), n('calf')), dist(n('calf'), n('foot'))
        kn, an = ik(hp, np.asarray(ft, float), l1, l2, kp)
        d0u, d0l = nz(REST[n('calf')] - REST[n('thigh')]), nz(REST[n('foot')] - REST[n('calf')])
        ax0 = nz(np.cross(d0u, (0, 1, 0))); ax1 = nz(np.cross(kn - hp, np.asarray(kp)))
        Rt_, Rc_ = align(d0u, ax0, kn - hp, ax1), align(d0l, ax0, an - kn, ax1)
        for b in ('thigh', 'thigh_twist_01', 'thigh_twist_02'): put(n(b), Rt_)
        for b in ('calf', 'calf_twist_01', 'calf_twist_02'): put(n(b), Rc_)
        put(n('foot'), Rf_); put(n('ball'), Rf_ @ R(Rf_ @ np.array([1, 0, 0.]), P.get('toe' + sd, 0)))
    for n in ORDER:
        if n not in G: put(n, G[PAR[n]][0])
    G['ik_foot_l'] = G['foot_l']; G['ik_foot_r'] = G['foot_r']
    G['ik_hand_gun'] = G['hand_r']; G['ik_hand_r'] = G['hand_r']; G['ik_hand_l'] = G['hand_l']
    return G


def xf(G, b, p): return G[b][1] + G[b][0] @ (np.asarray(p) - REST[b])


def blend(A, B, t):
    """Blend two solved poses in local space."""
    if t <= 0: return A
    if t >= 1: return B
    G = {}
    for n in ORDER:
        p = PAR[n]
        if p is None: G[n] = A[n]; continue
        la = A[p][0].T @ A[n][0]; lb = B[p][0].T @ B[n][0]
        ta = A[p][0].T @ (A[n][1] - A[p][1]); tb = B[p][0].T @ (B[n][1] - B[p][1])
        G[n] = (G[p][0] @ slerp(la, lb, t), G[p][1] + G[p][0] @ (ta + (tb - ta) * t))
    return G
