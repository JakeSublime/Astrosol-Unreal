"""All v2 suit clips."""
import math, copy, pickle, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rig import *

FPS = 30
A = lambda *v: np.array(v, float)


def ss(x): x = min(max(x, 0.), 1.); return x * x * (3 - 2 * x)
def sm(x): x = min(max(x, 0.), 1.); return x * x * x * (x * (6 * x - 15) + 10)
def ramp(t, a, b): return sm((t - a) / (b - a))
def mix(a, b, t): return np.asarray(a, float) + (np.asarray(b, float) - np.asarray(a, float)) * t


class Arm:
    """Wrist target. space 'c' = rest coords carried by the chest, 'w' = world, 'h' = carried by the head."""
    def __init__(s, p, pole, f=None, back=None, space='c', rot=None):
        s.p, s.pole, s.space = np.asarray(p, float), np.asarray(pole, float), space
        s.f, s.back, s.rot = f, back, rot
    def world(s, G, sd):
        M, tr = {'c': (G['spine_05'][0], lambda p: xf(G, 'spine_05', p)), 'h': (G['head'][0], lambda p: xf(G, 'head', p)),
                 'w': (np.eye(3), lambda p: p)}[s.space]
        rot = s.rot if s.rot is not None else (hand_rot(sd, s.f, s.back) if s.f is not None else None)
        return tr(s.p), (M @ rot if rot is not None else None), M @ s.pole


class ArmMix:
    def __init__(s, a, b, t, lift=(0, 0, 0)): s.a, s.b, s.t, s.lift = a, b, t, np.asarray(lift, float)
    def world(s, G, sd):
        pa, ra, qa = s.a.world(G, sd); pb, rb, qb = s.b.world(G, sd)
        if ra is None: ra = rb
        if rb is None: rb = ra
        r = slerp(ra, rb, s.t) if ra is not None else None
        return mix(pa, pb, s.t) + s.lift * math.sin(math.pi * s.t), r, nz(mix(nz(qa), nz(qb), s.t))


def S(sd): return -1 if sd == 'l' else 1
def mx(sd, v): return A(v[0] * S(sd), v[1], v[2])


def hang(sd, sw=0., out=0., up=0., fwd=0.):
    """Relaxed arm. sw swings forward in meters."""
    p = mx(sd, (.29 + out, .07 + sw + fwd, .95 + up + abs(sw) * .25))
    f = mx(sd, (.05, .25 + sw * 2 + fwd * 2, -1)); b = mx(sd, (1, -.25, 0))
    return Arm(p, mx(sd, (.35, -1, 0)), f, b)


def foot(sd, d=(0, 0, 0), pitch=0., yaw=0., knee=None, roll=0.):
    p = REST['foot_' + sd] + A(*d)
    return (p, E(pitch, yaw, roll), np.asarray(knee if knee is not None else mx(sd, (.12, 1, 0)), float))


def base():
    return dict(pos=A(0, 0, -.015), pel=A(0, 0, 0), spn=A(-2, 0, 0), look=A(0, 0, 0), shade=0., cll=A(0, 0), clr=A(0, 0),
                al=hang('l'), ar=hang('r'), cul=np.array([.25, .3, .35, .4, .2]), cur=np.array([.25, .3, .35, .4, .2]),
                legl=foot('l'), legr=foot('r'), toel=0., toer=0., twist=0.)


def P_(**kw):
    p = base(); p.update(kw); return p


lay = set()


def run(p):
    if '_wrist' in p: return carry_wrist(run(p['_wrist'][0]), *p['_wrist'][1:])
    if '_layer' in p:
        G, W = run(p['_layer'][0]), run(p['_layer'][1])
        # keep the screen steady in view: follow the camera, easing the shoulder back toward the chest
        d = G['camera'][1] - W['camera'][1]; fix = (G['spine_05'][1] - W['spine_05'][1] - d) * .5
        for n in ORDER:
            if n == 'clavicle_l': lay.clear()
            if n == 'clavicle_l' or PAR[n] in lay:
                lay.add(n); k = 1 if n == 'clavicle_l' else .6 if n.startswith('upperarm') else 0
                G[n] = (W[n][0], W[n][1] + d + fix * k)
        G['ik_hand_l'] = G['hand_l']; return G
    if '_blend' in p: return blend(run(p['_blend'][0]), run(p['_blend'][1]), p['_blend'][2])
    q = dict(p)
    for sd in 'lr':
        a = p['a' + sd]; q['arm' + sd] = lambda G, sh, a=a, sd=sd: a.world(G, sd)
    return solve(q)


def mixp(a, b, t):
    if t <= 0: return a
    if t >= 1: return b
    o = {}
    for k in a:
        if k in ('al', 'ar'): o[k] = ArmMix(a[k], b[k], t)
        elif k in ('legl', 'legr'): o[k] = (mix(a[k][0], b[k][0], t), slerp(a[k][1], b[k][1], t), mix(a[k][2], b[k][2], t))
        else: o[k] = mix(a[k], b[k], t) if np.ndim(a[k]) else a[k] + (b[k] - a[k]) * t
    return o


def keys(K):
    """Catmull-rom style track over [(t, pose)]."""
    T = [k[0] for k in K]; Q = [k[1] for k in K]
    def cr(get, i, u):
        i0, i3 = max(i - 1, 0), min(i + 2, len(Q) - 1)
        p0, p1, p2, p3 = (np.asarray(get(Q[j]), float) for j in (i0, i, i + 1, i3))
        dt = T[i + 1] - T[i]
        m1 = (p2 - p0) / (T[i + 1] - T[i0]) * dt if i > 0 else 0 * p1
        m2 = (p3 - p1) / (T[i3] - T[i]) * dt if i + 2 < len(Q) else 0 * p1
        return (2 * u ** 3 - 3 * u ** 2 + 1) * p1 + (u ** 3 - 2 * u ** 2 + u) * m1 + (-2 * u ** 3 + 3 * u ** 2) * p2 + (u ** 3 - u ** 2) * m2
    def f(t):
        if t <= T[0]: return Q[0]
        if t >= T[-1]: return Q[-1]
        i = max(j for j in range(len(T) - 1) if T[j] <= t); u = (t - T[i]) / (T[i + 1] - T[i])
        o = mixp(Q[i], Q[i + 1], ss(u))
        for k in ('pos', 'pel', 'spn', 'look', 'cll', 'clr', 'twist'): o[k] = cr(lambda q: q[k], i, u)
        for k in ('legl', 'legr'): o[k] = (cr(lambda q: q[k][0], i, u), o[k][1], o[k][2])
        return o
    return f


# ------------------------------------------------------------------ locomotion
def idle(t, T=4.0):
    w = math.sin(2 * math.pi * t / T); b = (1 - math.cos(2 * math.pi * t / T)) / 2
    return P_(pos=A(.004 * w, 0, -.015 - .004 * b), spn=A(-2 + 1.0 * b, 0, 0), cll=A(1.2 * b, 0), clr=A(1.2 * b, 0),
              al=hang('l', .006 * w, .004 * b), ar=hang('r', -.006 * w, .004 * b))


# Low-gravity lope: a short push off one foot, then a long float to the next.
# The game plays these at suit_jog_rate 1.3, so a 1.8 s cycle lasts about 1.4 s in game.
GT = 1.8
ST = 1.5          # sprint cycle, about 1.15 s in game at the same 1.3 rate
DUTY = .15        # share of the cycle each foot is on the ground; shared so the loops blend cleanly
# dir, reach ahead, reach behind, lift, hop height, lean, swing path
GAIT = {'forward': (A(0, 1, 0), .30, .40, .24, .07, -7),
        'back': (A(0, -1, 0), .26, .28, .17, .06, 3),
        'left': (A(-1, 0, 0), .17, .17, .15, .06, -3),
        'right': (A(1, 0, 0), .17, .17, .15, .06, -3)}
SPRINT = (A(0, 1, 0), .34, .46, .36, .09, -17)


def hop(ph, duty=DUTY):
    """Body height over one step: 0 at touchdown and takeoff, up to 1 mid-flight, negative while the knee gives."""
    u = (ph * 2) % 1; c = duty * 2
    if u < c: return -.45 * math.sin(math.pi * u / c)
    k = (u - c) / (1 - c); return 4 * k * (1 - k)


def track(K, t):
    """Smooth curve through [(t, value)], flat at both ends."""
    T = [k[0] for k in K]; V = [k[1] for k in K]
    i = min(max(j for j in range(len(T) - 1) if T[j] <= t or j == 0), len(T) - 2)
    m = lambda j: 0. if j in (0, len(T) - 1) else (V[j + 1] - V[j - 1]) / (T[j + 1] - T[j - 1])
    h = T[i + 1] - T[i]; u = min(max((t - T[i]) / h, 0.), 1.)
    return (2 * u ** 3 - 3 * u ** 2 + 1) * V[i] + (u ** 3 - 2 * u ** 2 + u) * h * m(i) + (-2 * u ** 3 + 3 * u ** 2) * V[i + 1] + (u ** 3 - u ** 2) * h * m(i + 1)


def gait(name, ph, amp=1.0):
    run_ = name == 'sprint'
    d, fwd, bck, lift, rise, lean = SPRINT if run_ else GAIT[name]; side = abs(d[0]) > 0; back = name == 'back'
    p = base(); ph = ph % 1
    c = math.cos(2 * math.pi * (ph - .05)); s_ = math.sin(2 * math.pi * ph)
    h = hop(ph); lag = hop(ph - .06); give = max(0, -h) / .45; air_ = max(0, h)
    bz = rise * h
    for sd, off in (('l', 0.), ('r', .5)):   # footsteps() relies on these
        u = (ph + off) % 1
        if u < DUTY:
            k = u / DUTY; x = fwd - (fwd + bck) * k; z = 0
            pt = track([(0, 6), (.4, 0), (1, -28)], k); toe = max(0, -pt) * .8
        else:
            k = (u - DUTY) / (1 - DUTY)
            # trail behind after the push, drift through, hang in front, then reach down
            w = track([(0, 0), (.15, -.08), (.5, .45), (.78, 1.08), (.9, 1.05), (1, 1)], k)
            x = -bck + (fwd + bck) * w
            z = lift * track([(0, 0), (.22, .8), (.5, 1), (.75, .8), (.92, .28), (1, 0)], k) + max(0, bz) * .6 * math.sin(math.pi * k)
            pt = track([(0, -28), (.25, -38), (.6, -12), (.85, 4), (1, 6)], k); toe = 22 * (1 - ss(k / .2))
        if side: pt *= .35; toe *= .35
        if back: pt = pt * .5 - (8 if u >= DUTY else 8 * math.sin(math.pi * u / DUTY)); toe *= .5
        off3 = d * x * amp + A(0, 0, (z + max(0, -pt) * .0024) * amp)
        if side: off3 = off3 + A(S(sd) * .08 * amp, (.06 if sd == 'l' else -.06) * amp, 0)
        else: off3 = off3 + A(-S(sd) * .03 * amp, 0, 0)
        p['leg' + sd] = foot(sd, off3, pt * amp, knee=mx(sd, (.2 if side else .12, 1, 0)))
        p['toe' + sd] = toe * amp
    p['pos'] = A(-.012 * s_ * amp, (.04 if run_ else 0) * amp, -.015 - (.09 if run_ else .06) * amp + bz * amp)
    tw = 0 if side else (9 if run_ else 5) * c * amp * (-1 if back else 1)
    nod = -2.5 * give * amp + 1.5 * air_ * amp
    p['pel'] = A(lean * .4 * amp, tw, -2 * s_ * amp)
    p['spn'] = A(-2 + lean * .6 * amp + nod, -tw * 1.3, 2 * s_ * amp + d[0] * 5 * amp)
    for sd in 'lr':
        sw = S(sd) * math.cos(2 * math.pi * (ph - .1))
        if run_:
            sw *= amp
            # bent arms pumping opposite the legs
            q = mx(sd, (.27 - .03 * sw, .16 + .24 * sw, 1.08 + .13 * sw + .02 * lag * amp))
            arm = Arm(q, mx(sd, (.3, -1, -.3)), mx(sd, (-.15, .9 + .3 * sw, -.5 + .5 * sw)), mx(sd, (1, -.2, 0)))
            p['a' + sd] = ArmMix(hang(sd), arm, amp) if amp < 1 else arm
            p['cu' + sd] = mix(p['cu' + sd], [.7, .75, .8, .85, .5], amp)
            p['cl' + sd] = A(2 * amp, 6 * sw)
        else:
            # arms held out for balance, floating up a moment after each push
            sw *= (.03 if side else .09) * amp * (-1 if back else 1)
            fl = lag * amp
            p['a' + sd] = hang(sd, sw, (.09 + .025 * fl) * amp, (.08 + .05 * fl) * amp, .08 * amp)
            p['cu' + sd] = mix(p['cu' + sd], [.3, .35, .4, .45, .25], amp)
            p['cl' + sd] = A(2.5 * fl, 0)
    return p


# ------------------------------------------------------------------ air
def air(t=0.):
    w = math.sin(2 * math.pi * t); c = math.cos(2 * math.pi * t)
    return P_(pos=A(0, 0, -.01), pel=A(-3, 0, 0), spn=A(-3 + w, 0, 0),
              legl=foot('l', (0, .16, .22 + .015 * w), -15), legr=foot('r', (0, -.08, .10 - .015 * w), -25),
              al=hang('l', .02 * w, .12, .14 + .01 * c, .12), ar=hang('r', -.02 * w, .12, .14 - .01 * c, .12),
              cul=np.full(5, .15), cur=np.full(5, .15))


def jump(t, T=.4):
    crouch = P_(pos=A(0, 0, -.09), spn=A(-10, 0, 0), al=hang('l', -.1), ar=hang('r', -.1))
    push = P_(pos=A(0, 0, .03), spn=A(2, 0, 0), legl=foot('l', (0, 0, .06), -30), legr=foot('r', (0, 0, .06), -30),
              al=hang('l', .1, .08, .12), ar=hang('r', .1, .08, .12))
    return keys([(0, base()), (.1, crouch), (.22, push), (T, air())])(t)


def land(t, T=.5):
    dip = P_(pos=A(0, .01, -.14), pel=A(-5, 0, 0), spn=A(-10, 0, 0), al=hang('l', .05, .1, .06, .05), ar=hang('r', .05, .1, .06, .05))
    return keys([(0, air()), (.07, P_(pos=A(0, 0, -.05))), (.16, dip), (T, base())])(t)


# ------------------------------------------------------------------ holds
def tool_arm(at, fwd=(0, 1, 0), up=(0, 0, 1), pole=(.5, -.3, -1)):
    b, p, f, u = SOCK['ToolSocket_R']
    r = align(f, u, fwd, up)
    return Arm(np.asarray(at) - r @ (p - REST['hand_r']), pole, rot=r)


GRIPC = np.array([.55, .95, 1.0, 1.0, .7])


TOOL_HAND = (.395, .24, -.186) # right wrist from the eye while holding the converter: right, forward, up
TOOL_AIM = 2.7                 # meters ahead of the eye that the barrel points at
TOOL_ELBOW = (0, -.56, -.83)   # from the wrist back to the elbow, so the forearm drops out of view
TOOL_CL = (0, 15)


def reach(sd, at, rot, back, cl):
    """World-space arm whose forearm runs from the wrist toward `back`."""
    q = P_(**{'cl' + sd: A(*cl)}); q['arml'] = q['armr'] = (A(0, .3, 1.2), None, (0, 0, -1))
    sh = solve(q)['upperarm_' + sd][1]
    el = at + nz(back) * dist('lowerarm_' + sd, 'hand_' + sd)
    return Arm(at, nz(el - (sh + at) / 2), space='w', rot=rot)


def hold_tool(t=0.):
    # The game turns the whole arm from the shoulder to aim the barrel. Pointing it near that
    # target here keeps the turn small, so the converter stays in the corner of the view.
    eye = run(base())['camera'][1]; at = eye + A(*TOOL_HAND)
    b, p, f, u = SOCK['ToolSocket_R']; off = p - REST['hand_r']; r = np.eye(3)
    for _ in range(6): r = align(f, u, nz(eye + A(0, TOOL_AIM, 0) - (at + r @ off)), (0, 0, 1))
    return P_(ar=reach('r', at, r, TOOL_ELBOW, TOOL_CL), cur=GRIPC, clr=A(*TOOL_CL), lockr=.6)


ITEM = (.32, .42, -.17)  # palm socket from the eye: right, forward, up
ITEM_ELBOW = (.6, -.8, -.5)
ITEM_CL = (2, 6)
FLAT = ([(0, 0, 0)] * 4, (4, 0, -3, -7), ((.6, .8, -.1), (.85, .5, -.05), (.95, .3, 0)))


def hold_item(t=0.):
    """Open hand, palm up, with the item standing on it."""
    r = hand_rot('r', ITEM_F, ITEM_BACK); p = SOCK['HandSocket_R'][1]
    at = run(base())['camera'][1] + A(*ITEM) - r @ (p - REST['hand_r'])
    return P_(ar=reach('r', at, r, ITEM_ELBOW, ITEM_CL), fingr=(1, *FLAT), clr=A(*ITEM_CL), lockr=.6)


# ------------------------------------------------------------------ wrist display
def wrist_arm(at, tilt=12):
    b, p, n, u = SOCK['WristDisplay_L']
    at = np.asarray(at, float); eye = REST['camera'] + EYE_SHIFT
    nn = nz(eye - at); uu = nz(A(0, 0, 1) - nn * nn[2])
    uu = R(nn, tilt) @ uu
    r = align(n, u, nn, uu)
    return Arm(at - r @ (p - REST['hand_l']), (-1, .2, -.7), rot=r, space='w')


# Held relative to the eye, high enough that the display clears the hotbar.
WRIST = tuple(A(-.06, .31, 1.639) + EYE_SHIFT)
FIST = ([(82, 95, 45)] * 4, (-4, -1, 3, 7), ((.75, .45, -.5), (.8, -.35, -.5), (.45, -.85, -.2)))
GRAB = ([(8, 28, 18), (8, 30, 18), (11, 32, 20), (15, 34, 22)], (3, 0, -3, -7), ((.8, .5, -.3), (.95, .2, -.25), (.95, .05, -.3)))


def wrist(t, k=1., w=0.):
    # blend joint rotations so the forearm twist never flips partway up
    if k < 1: return {'_blend': (base(), wrist(t, 1, w), k)}
    p = base(); tgt = wrist_arm((WRIST[0], WRIST[1], WRIST[2] + .003 * w)); p['lockl'] = k; p['elbowl'] = True
    p['al'] = ArmMix(p['al'], tgt, k, (-.02, .14, .04)) if k < 1 else tgt
    p['fingl'] = (k, *FIST); p['cll'] = A(14, 24) * k
    return p


# ------------------------------------------------------------------ visor
def shade_hand(k):
    """Left hand on the outside of the shade's lower edge."""
    ang = math.radians(22 - 40 * k); piv = REST['sunshade']
    yaw = math.radians(-24)
    d = A(math.sin(yaw) * math.cos(ang), math.cos(yaw) * math.cos(ang), math.sin(ang))
    tip = piv + d * .27
    f = nz(A(.45, .25, .85))
    return Arm(tip - f * .12, (-.6, .1, -1), f, (-.45, .85, .1), space='h')


def visor(t, down=True, T=1.2):
    k = ramp(t, .35, .85); k = k if down else 1 - k
    reach = ramp(t, 0, .35) * (1 - ramp(t, .85, T))
    p = base(); p['shade'] = k
    h = shade_hand(k)
    p['al'] = ArmMix(p['al'], h, reach, (-.04, .15, 0)) if reach < 1 else h
    p['fingl'] = (reach, *GRAB); p['cll'] = A(12, 14) * reach
    return p


# ------------------------------------------------------------------ falls
def flat(sd, at, f=(0, 1, 0), pole=None):
    return Arm(at, pole if pole is not None else mx(sd, (1, -.5, .1)), f, (0, 0, 1), 'w')


def light_fall(t, T=.8):
    out = lambda sd, o, u, f: Arm(mx(sd, (.24 + o * .4, .22 + f * 1.1, 1.22 + u * 1.6)), mx(sd, (.6, -.5, -.6)), mx(sd, (-.1, 1, .3)), mx(sd, (.6, 0, .8)))
    K = [(0, base()),
         (.12, P_(pos=A(0, .06, -.13), pel=A(-8, 0, 0), spn=A(-14, 0, 3), look=A(-14, 0, 3), al=out('l', .15, .15, .2), ar=out('r', .12, .1, .15))),
         (.22, P_(pos=A(.03, .16, -.10), pel=A(-8, -5, 3), spn=A(-12, 4, 4), look=A(-16, -3, 5), legl=foot('l', (0, .22, .1), 5), legr=foot('r', (0, 0, .03), -15),
                  al=out('l', .2, .2, .25), ar=out('r', .18, .15, .05))),
         (.32, P_(pos=A(.0, .22, -.12), pel=A(-6, -4, 0), spn=A(-10, 3, -2), look=A(-12, 2, -3), legl=foot('l', (0, .36, 0)), legr=foot('r', (0, .08, .08), -25),
                  al=out('l', .18, .15, .15), ar=out('r', .18, .18, .2))),
         (.44, P_(pos=A(-.02, .16, -.09), pel=A(-4, 4, -2), spn=A(-7, -3, -3), look=A(-8, 2, -4), legl=foot('l', (0, .36, 0)), legr=foot('r', (0, .30, .07), 5),
                  al=out('l', .12, .1, .1), ar=out('r', .12, .12, .18))),
         (.54, P_(pos=A(0, .12, -.07), pel=A(-3, 2, 0), spn=A(-5, 0, 0), look=A(-5, 0, -1), legl=foot('l', (0, .36, 0)), legr=foot('r', (0, .22, 0)),
                  al=out('l', .08, .06, .08), ar=out('r', .08, .06, .1))),
         (.66, P_(pos=A(0, .05, -.04), spn=A(-3, 0, 0), look=A(-2, 0, 0), legl=foot('l', (0, .15, .06)), legr=foot('r', (0, .12, .03)))),
         (T, base())]
    p = dict(keys(K)(t))
    if t > .54:
        for sd in 'lr': p['a' + sd] = ArmMix(K[-3][1]['a' + sd], hang(sd), sm((t - .54) / (T - .54)))
    return p


def kneel_leg(p, sd):
    Rp = E(*p['pel']); hp = REST['pelvis'] + p['pos'] + Rp @ (REST['thigh_' + sd] - REST['pelvis'])
    l1, l2 = dist('thigh_' + sd, 'calf_' + sd), dist('calf_' + sd, 'foot_' + sd)
    dz = hp[2] - .10; dy = math.sqrt(max(l1 * l1 - dz * dz, .01))
    kn = hp + A(S(sd) * .02, dy, -dz); kn = hp + nz(kn - hp) * l1
    an = kn + nz(A(0, -1, .03)) * l2
    mid = (hp + an) / 2
    return (an, E(-75), nz(kn - mid))


def kneel(y=.0, drop=-.50, lean=-62, look=(-62, 0, 0), hands=.62, hz=.05, hx=.2, spread=0.):
    """On knees and hands."""
    p = P_(pos=A(0, y, drop), pel=A(lean * .6, 0, 0), spn=A(lean * .4, 0, 0), look=A(*look), toel=60, toer=60,
              al=flat('l', (-hx, y + hands, hz), (.2, 1, -.15)), ar=flat('r', (hx, y + hands, hz), (-.2, 1, -.15)),
              cul=np.full(5, .05), cur=np.full(5, .05), cll=A(0, 18), clr=A(0, 18))
    for sd in 'lr': p['leg' + sd] = kneel_leg(p, sd)
    return p


def heavy_fall(t, T=.95):
    K = [(0, base()),
         (.08, P_(pos=A(0, .04, -.22), pel=A(-15, 0, 0), spn=A(-15, 0, 0), look=A(-25, 0, 0), al=hang('l', 0, .1, .15, .25), ar=hang('r', 0, .1, .15, .25))),
         (.22, kneel(.0, -.52, -92, (-70, 0, 0), .86, .05, .16)),
         (.29, kneel(.01, -.54, -97, (-75, 0, 2), .85, .05, .16)),
         (.46, kneel(.0, -.52, -92, (-70, 0, 0), .86, .05, .16)),
         (.62, P_(pos=A(0, .06, -.42), pel=A(-28, 0, 0), spn=A(-15, 0, 0), look=A(-35, 0, 0),
                  legl=foot('l', (0, .22, 0)), legr=foot('r', (0, -.25, .05), -55, knee=(0, .5, -1)), toer=40,
                  al=Arm((-.18, .45, .62), (-.8, -.5, 0), (.1, 1, -.6), (0, .5, 1), 'w'), ar=hang('r', 0, .08, .1, .2))),
         (.79, P_(pos=A(0, .03, -.14), pel=A(-8, 0, 0), spn=A(-8, 0, 0), look=A(-10, 0, 0), legl=foot('l', (0, .12, .03)), legr=foot('r', (0, -.05, .02)))),
         (T, base())]
    return keys(K)(t)


def side_lie(look=(0, 0, 55), br=0.):
    """Lying on the left side, head forward."""
    return P_(pos=A(-.05, .1, -.74 + br), pel=A(-80, 0, 0), spn=A(0, 0, 0), look=A(*look),
              legl=foot('l', (0, 0, 0)), legr=foot('r', (0, 0, 0)))


POD_T = 8.0
# Where the sun sits from the pod exit about 40 s into a run (drop_pod_sun_angle_deg 110, day_start_fraction 0.6667).
POD_SUN = (30, -90)     # pitch, yaw
POD_AWAY = (22, 70)
POD_SCREEN = (4.6, 6.7)  # seconds the wrist screen is lit; game code reads these markers


def pod_fall(t, T=POD_T):
    def recline(look, yaw, br=0.):
        # propped on the elbows, facing `yaw`
        M = E(0, yaw, 0); L = E(0, yaw * .5, 0); o = A(0, .1, 0)
        w = lambda v: o + M @ A(*v); g = lambda v: o + L @ A(*v)
        p = P_(pos=o + A(0, 0, -.78 + br), pel=A(68, yaw, 0), spn=A(-22 + br * 150, 0, 0), look=A(*look),
               legl=(g((-.18, .78, .11)), E(55, yaw * .5 - 8), L @ A(-.1, .3, 1)), legr=(g((.2, .62, .11)), E(40, yaw * .5 + 10), L @ A(.2, .4, 1)),
               al=flat('l', w((-.42, -.3, .06)), M @ A(-.4, 1, 0), M @ A(-.6, -1, .2)), ar=flat('r', w((.42, -.3, .06)), M @ A(.4, 1, 0), M @ A(.6, -1, .2)),
               cul=np.full(5, .2), cur=np.full(5, .2))
        return p
    def prop(look, br=0.):
        # sitting low, weight on the right hand
        yaw = -15; M = E(0, yaw, 0); o = A(0, .1, 0); w = lambda v: o + M @ A(*v)
        return P_(pos=o + M @ A(.04, 0, -.72 + br), pel=A(14, yaw, 16), spn=A(-26 + br * 150, 0, 12), look=A(*look),
                  legl=(w((-.2, .62, .1)), E(30, yaw - 10), M @ A(-.2, .4, 1)), legr=(w((.2, .55, .1)), E(20, yaw + 10), M @ A(.3, .4, 1)),
                  al=Arm(w((-.3, .3, .35)), M @ A(-1, -.3, -.5), M @ A(.2, 1, -.3), M @ A(-.5, 0, 1), 'w'),
                  ar=flat('r', w((.42, .02, .06)), M @ A(.5, 1, -.1), M @ A(.6, -1, 0)), cul=np.full(5, .3), cur=np.full(5, .05))
    sp, sy = POD_SUN; ap, ay = POD_AWAY; chk = (-38, -25, 0)
    K = [(0, base()),
         (.18, P_(pos=A(0, .12, -.08), pel=A(-22, 0, 0), spn=A(-15, 0, 0), look=A(-30, 4, 6), legl=foot('l', (0, .25, .08), 5), legr=foot('r', (0, -.05, .05), -30),
                  al=hang('l', 0, .12, .3, .35), ar=hang('r', 0, .12, .3, .35), cul=np.full(5, .05), cur=np.full(5, .05))),
         (.45, kneel(.1, -.52, -92, (-70, 0, 0), .86, .05, .2)),
         (.6, kneel(.12, -.56, -98, (-76, 6, 8), .84, .05, .21)),
         (1.15, recline((-5, ay - 30, 40), ay - 45)),
         (1.5, recline((6, ay - 18, 28), ay - 45, -.005)),
         (2.3, recline((ap, ay, 8), ay - 40, .006)),
         (2.9, recline((ap + 3, ay - 6, 5), ay - 40)),
         (3.4, recline((ap + 12, (ay + sy) / 2, 0), (ay + sy) / 2)),
         (3.95, recline((sp, sy, -3), sy + 50, .005)),
         (4.45, recline((sp + 1, sy + 2, -2), sy + 50)),
         (5.1, prop(chk)),
         (5.8, prop((chk[0] - 1, chk[1] + 1, 1), .006)),
         (6.45, prop(chk)),
         (7.0, P_(pos=A(0, .1, -.45), pel=A(-28, -5, 0), spn=A(-15, 0, 0), look=A(-18, -8, 2),
                  legl=foot('l', (0, .22, 0)), legr=foot('r', (0, -.25, .05), -55, knee=(0, .5, -1)), toer=40,
                  al=Arm((-.25, .45, .55), (-.8, -.5, 0), (.1, 1, -.6), (0, .5, 1), 'w'), ar=hang('r', 0, .08, .1, .2))),
         (7.55, P_(pos=A(0, .04, -.12), pel=A(-8, 0, 0), spn=A(-8, 0, 0), look=A(-4, 0, 0), legl=foot('l', (0, .1, .03)), legr=foot('r', (0, -.04, .02)),
                   al=hang('l', 0, .05, .04, .08), ar=hang('r', 0, .05, .04, .08))),
         (T, base())]
    return {'_wrist': (keys(K)(t), ramp(t, 4.55, 5.2) * (1 - ramp(t, 6.4, 6.95)), t)}


_WR = []
def carry_wrist(G, k, t):
    """Lay the raised-wrist arm from wrist() over a pose, held in the same place in view."""
    if k <= 0: return G
    if not _WR:
        W = run(wrist(0)); ch = []
        for n in ORDER:
            if n == 'clavicle_l' or PAR[n] in ch: ch.append(n)
        _WR.extend([W, ch])
    W, ch = _WR; Rc, pc = G['camera']; Rw, pw = W['camera']; M = Rc @ Rw.T
    sway = Rc @ A(.01, .03, .035 + .004 * math.sin(t * 5))
    fix = (G['clavicle_l'][1] - (pc + M @ (W['clavicle_l'][1] - pw))) * .5
    H_ = dict(G)
    for n in ch:
        f = 1 if n == 'clavicle_l' else .6 if n.startswith('upperarm') else 0
        H_[n] = (M @ W[n][0], pc + M @ (W[n][1] - pw) + fix * f + sway)
    H_['ik_hand_l'] = H_['hand_l']
    return blend(G, H_, k)


# ------------------------------------------------------------------ transitions
def start(name, t, T=.35):
    return gait(name, (t - T) / GT, sm(t / T))


def stop(name, t, T=.4):
    return gait(name, t / GT * (1 - .4 * t / T), 1 - sm(t / T))


def turn(a, b, t, T=.4):
    u = sm(t / T)
    pa = gait(a, t / GT * (1 - .5 * u), 1 - .55 * math.sin(math.pi * u)); pb = gait(b, (t - T) / GT, 1 - .55 * math.sin(math.pi * u))
    return mixp(pa, pb, u)


CLIPS = {}
def clip(name, T, f, loop=False): CLIPS[name] = (T, f, loop)


clip('idle', 4.0, idle, True)
for g in GAIT:
    clip('jog_' + g, GT, lambda t, g=g: gait(g, t / GT), True)
    clip('jog_%s_start' % g, .4, lambda t, g=g: start(g, t, .4))
    clip('jog_%s_stop' % g, .4, lambda t, g=g: stop(g, t, .4))
clip('sprint_forward', ST, lambda t: gait('sprint', t / ST), True)
clip('jog_forward_to_back', .4, lambda t: turn('forward', 'back', t))
clip('jog_back_to_forward', .4, lambda t: turn('back', 'forward', t))
clip('jump', .4, jump)
clip('float', 1.2, lambda t: air(t / 1.2), True)
clip('land', .5, land)
clip('hold_tool', .2, hold_tool, True)
clip('hold_item', .2, hold_item, True)
clip('fall_damage_light', .8, light_fall)
clip('fall_damage_heavy', 1.0 - 1 / FPS * 1, lambda t: heavy_fall(t, 29 / 30))
clip('pod_fall', POD_T, pod_fall)
clip('wrist_raise', .4, lambda t: wrist(t, sm(t / .4)))
clip('wrist_hold', 3.0, lambda t: wrist(t, 1, math.sin(2 * math.pi * t / 3)), True)
clip('wrist_lower', 11 / 30, lambda t: wrist(t, 1 - sm(t / (11 / 30))))
def wrist_gait(g, t):
    """Jog with the left arm held up relative to the chest."""
    return {'_layer': (gait(g, t / GT), wrist(0))}


for g in GAIT: clip('wrist_jog_' + g, GT, lambda t, g=g: wrist_gait(g, t), True)
clip('wrist_sprint_forward', ST, lambda t: {'_layer': (gait('sprint', t / ST), wrist(0))}, True)
clip('visor_down', 1.2, lambda t: visor(t, True))
clip('visor_up', 1.2, lambda t: visor(t, False))


def footsteps(name):
    """[(marker, phase)] where each foot lands in a locomotion loop. Must match the offsets in gait()."""
    if name == 'pod_fall': return [('WristScreenOn', POD_SCREEN[0] / POD_T), ('WristScreenOff', POD_SCREEN[1] / POD_T)]
    if not CLIPS[name][2] or not name.startswith(('jog_', 'wrist_jog_', 'sprint_', 'wrist_sprint_')): return []
    return [('Footstep_L', 0.0), ('Footstep_R', .5)]


def bake():
    out = {}
    for n, (T, f, loop) in CLIPS.items():
        N = round(T * FPS)
        fr = [run(f(i / FPS)) for i in range(N + 1)]
        if loop: fr[-1] = fr[0]
        out[n] = (fr, loop)
        pit = [math.degrees(math.asin(np.clip((g['camera'][0] @ A(0, 1, 0))[2], -1, 1))) for g in fr]
        low = min(g['camera'][1][2] for g in fr)
        print('CLIP %-22s %.2fs pitch %.0f..%.0f cam min z %.2f' % (n, N / FPS, min(pit), max(pit), low))
    pickle.dump(out, open(os.path.join(C.WORK, 'clips.pkl'), 'wb'))


if __name__ == '__main__':
    bake()
