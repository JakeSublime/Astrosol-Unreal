"""Build the v2 matter converter, bake its textures, and export one mesh per game part.

blender --background --python build_converter.py -- [draft|full|icon]
Model units are centimeters: +X is the muzzle, +Z is up. The player sees the +Y side.
"""
import bpy, bmesh, math, os, sys, json, pickle, traceback
from datetime import datetime
from mathutils import Vector, Matrix
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
OUT = os.path.join(HERE, 'out'); os.makedirs(OUT, exist_ok=True)
ARGS = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
REUSE = 'icon' in ARGS   # re-render the icon from the baked textures
FULL = 'full' in ARGS or REUSE

# Where the barrel axis sits in the hand's tool space.
OX, OZ = 0.0, 5.8
GRIP_BACK, GRIP_DOWN = 11.65, 3.655   # fixed by AstrosolMiningComponent.cpp
PARTS = ['Barrel', 'Body'] + ['Bolt%d' % i for i in range(5)] + ['Bore', 'ChargeWindow'] + \
        ['Fin%d' % i for i in range(5)] + ['Grip', 'GuardBar', 'GuardStem', 'Nozzle', 'NozzleRing', 'Pommel', 'SidePlate', 'Sleeve', 'TopSpine']

PIECES = []   # (part, object)


def log_failure(what, why):
    with open(os.path.join(PROJECT, 'temp', 'game.log'), 'a', encoding='utf-8') as f:
        f.write('{} | {} | where=build_converter.py | why={}\n'.format(datetime.now().strftime('%Y.%m.%d-%H.%M.%S'), what, why))
    print('FAIL', what, why)


# ---------------- geometry helpers ----------------
def obj(bm, name='p'):
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name); bm.to_mesh(me); bm.free()
    o = bpy.data.objects.new(name, me); bpy.context.scene.collection.objects.link(o)
    return o


def prism(pts, a, b, axis='y'):
    """Extrude a 2D outline. axis y: pts=(x,z); axis x: pts=(y,z); axis z: pts=(x,y)."""
    f = {'y': lambda u, v, w: (u, w, v), 'x': lambda u, v, w: (w, u, v), 'z': lambda u, v, w: (u, v, w)}[axis]
    bm = bmesh.new()
    A = [bm.verts.new(f(u, v, a)) for u, v in pts]; B = [bm.verts.new(f(u, v, b)) for u, v in pts]
    n = len(pts)
    bm.faces.new(A); bm.faces.new(B[::-1])
    for i in range(n): bm.faces.new((A[i], A[(i + 1) % n], B[(i + 1) % n], B[i]))
    return obj(bm)


def apply(o, md):
    bpy.context.view_layer.objects.active = o
    with bpy.context.temp_override(object=o, active_object=o, selected_objects=[o]):
        bpy.ops.object.modifier_apply(modifier=md.name)


def boolean(o, c, op='DIFFERENCE'):
    md = o.modifiers.new('b', 'BOOLEAN'); md.operation = op; md.object = c; md.solver = 'EXACT'
    n = len(o.data.vertices); apply(o, md); bpy.data.objects.remove(c)
    if len(o.data.vertices) == 0: raise RuntimeError('boolean emptied ' + o.name)
    return o


def cut(o, c): return boolean(o, c, 'DIFFERENCE')
def keep(o, c): return boolean(o, c, 'INTERSECT')


def sect(w, z0, z1, ct, cb=None, top=None, soft=False):
    """Chamfered cross-section."""
    cb = ct if cb is None else cb; top = w - ct if top is None else top
    r = [(w - cb, z0), (w, z0 + cb), (w, z1 - ct), (top, z1)]
    if soft:
        r = [(w - cb, z0), (w - cb * .3, z0 + cb * .3), (w, z0 + cb), (w, z1 - ct), (w - (w - top) * .3, z1 - ct * .3), (top, z1)]
    return r + [(-y, z) for y, z in r[::-1]]


def body(pts, sec):
    w = max(abs(y) for y, _ in sec) + .5
    return keep(prism(pts, -w, w), prism(sec, -40, 40, 'x'))


def rect(x0, z0, x1, z1, c=0.0):
    if c <= 0: return [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
    return [(x0 + c, z0), (x1 - c, z0), (x1, z0 + c), (x1, z1 - c), (x1 - c, z1), (x0 + c, z1), (x0, z1 - c), (x0, z0 + c)]


def box(x0, x1, y0, y1, z0, z1, c=0.0): return prism(rect(x0, z0, x1, z1, c), y0, y1)


def sides(o, pts, y_in, y_out=8):
    for s in (1, -1): cut(o, prism(pts, s * y_in, s * y_out))
    return o


def line(a, b, w=.14):
    a, b = Vector(a), Vector(b); d = (b - a).normalized(); n = Vector((-d.y, d.x)) * w / 2
    return [tuple(a + n), tuple(b + n), tuple(b - n), tuple(a - n)]


def lathe(prof, seg=40, c=(0, 0, 0), axis='x', a0=0, a1=360):
    """prof = [(along, radius)], closed loop."""
    bm = bmesh.new(); full = abs(a1 - a0) >= 360
    N = seg if full else seg + 1
    rings = []
    for i in range(N):
        t = math.radians(a0 + (a1 - a0) * i / seg); cs, sn = math.cos(t), math.sin(t)
        ring = []
        for a, r in prof:
            p = {'x': (a, r * cs, r * sn), 'y': (r * cs, a, r * sn), 'z': (r * cs, r * sn, a)}[axis]
            ring.append(bm.verts.new(Vector(p) + Vector(c)))
        rings.append(ring)
    m = len(prof)
    for i in range(seg):
        A, B = rings[i], rings[(i + 1) % N]
        for j in range(m): bm.faces.new((A[j], A[(j + 1) % m], B[(j + 1) % m], B[j]))
    if not full: bm.faces.new(rings[0]); bm.faces.new(rings[-1][::-1])
    return obj(bm)


def rod(a, b, r, c=(0, 0, 0), axis='x', seg=32, e=.1):
    return lathe([(a, 0), (a, r - e), (a + e, r), (b - e, r), (b, r - e), (b, 0)], seg, c, axis)


def ring(a, b, r0, r1, c=(0, 0, 0), axis='x', seg=40, e=.08):
    return lathe([(a, r0), (a, r1 - e), (a + e, r1), (b - e, r1), (b, r1 - e), (b, r0)], seg, c, axis)


def spline(pts, n=6):
    P = [Vector(p) for p in pts]; P = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]; out = []
    for i in range(1, len(P) - 2):
        a, b, c, d = P[i - 1:i + 3]
        for k in range(n):
            t = k / n
            out.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    out.append(P[-2]); return out


def sweep(path, w, h, seg=16, sq=2.5, taper=None):
    """Sweep a rounded section along a path in the XZ plane. w = half width in Y, h = half thickness."""
    P = [Vector(p) for p in path]; bm = bmesh.new(); rings = []
    for i, p in enumerate(P):
        d = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized(); n = Vector((-d.y, d.x))
        s = i / (len(P) - 1); kw, kh = taper(s) if taper else (1, 1)
        r = []
        for k in range(seg):
            t = 2 * math.pi * k / seg; cs, sn = math.cos(t), math.sin(t)
            u = math.copysign(abs(cs) ** (2 / sq), cs) * h * kh; v = math.copysign(abs(sn) ** (2 / sq), sn) * w * kw
            q = p + n * u; r.append(bm.verts.new((q.x, v, q.y)))
        rings.append(r)
    for A, B in zip(rings, rings[1:]):
        for k in range(seg): bm.faces.new((A[k], A[(k + 1) % seg], B[(k + 1) % seg], B[k]))
    bm.faces.new(rings[0]); bm.faces.new(rings[-1][::-1])
    return obj(bm)


def move(o, M): o.data.transform(M); return o


def add(part, o, mat, bev=.08, seg=2, ang=35):
    if bev > 0:
        md = o.modifiers.new('v', 'BEVEL'); md.width = bev; md.segments = seg
        md.limit_method = 'ANGLE'; md.angle_limit = math.radians(ang); md.miter_outer = 'MITER_ARC'
        md.harden_normals = False; apply(o, md)
    part = {'Frame': 'SidePlate', 'Handle': 'GuardStem'}.get(part, part)
    o.data.materials.clear(); o.data.materials.append(bpy.data.materials[mat])
    o.data.polygons.foreach_set('material_index', [0] * len(o.data.polygons))
    o.name = part + '_' + mat
    PIECES.append((part, o)); return o


def both(part, make, mat, bev=.08, seg=2):
    for s in (1, -1): add(part, make(s), mat, bev, seg)


def bolt(part, x, y, z, r=.28):
    for s in (1, -1):
        o = lathe([(-.2, 0), (-.2, r), (.06, r), (.12, r * .8), (.12, r * .45), (.02, r * .4), (.02, 0)], 12, (x, 0, z), 'y')
        if s < 0: move(o, Matrix.Scale(-1, 4, (0, 1, 0))); o.data.flip_normals()
        move(o, Matrix.Translation((0, s * y, 0))); add(part, o, 'steel', 0)


# ---------------- materials ----------------
# name: (srgb color, roughness, metallic, wear color, bump)
SURF = {
    'white': ((.82, .81, .78), .40, 0.0, (.30, .30, .31), .06),
    'grey': ((.50, .51, .52), .45, .2, (.18, .18, .19), .10),
    'dark': ((.20, .205, .22), .42, .6, (.42, .43, .45), .12),
    'steel': ((.50, .51, .53), .32, 1.0, (.65, .66, .68), .08),
    'black': ((.07, .07, .075), .55, .2, (.2, .2, .21), .10),
    'rubber': ((.10, .10, .11), .62, 0.0, (.17, .17, .18), .5),
    'blue': ((.10, .38, .85), .4, 0.0, (.2, .2, .21), .1),
}
GLOW = {'glow': ((.02, .32, 1.0), 1.0), 'hot': ((.30, .68, 1.0), 1.0), 'dim': ((.02, .20, .9), .4)}


def lin(c): return tuple(((v + .055) / 1.055) ** 2.4 if v > .04045 else v / 12.92 for v in c) + (1,)


def make_materials():
    for name, (col, rough, metal, wear, bump) in SURF.items():
        m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; N = nt.nodes; L = nt.links.new
        b = N['Principled BSDF']; out = N['Material Output']
        tc = N.new('ShaderNodeTexCoord')
        def noise(scale, det=4, r=.6, vec=None):
            n = N.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value = scale; n.inputs['Detail'].default_value = det
            n.inputs['Roughness'].default_value = r; L(vec or tc.outputs['Object'], n.inputs['Vector']); return n.outputs[0]
        def ramp(src, a, c, lo=0.0, hi=1.0):
            n = N.new('ShaderNodeMapRange'); n.inputs[1].default_value = a; n.inputs[2].default_value = c
            n.inputs[3].default_value = lo; n.inputs[4].default_value = hi; L(src, n.inputs[0]); return n.outputs[0]
        def math_(op, a, c):
            n = N.new('ShaderNodeMath'); n.operation = op
            for i, v in enumerate((a, c)):
                if isinstance(v, (int, float)): n.inputs[i].default_value = v
                else: L(v, n.inputs[i])
            return n.outputs[0]
        def mix(f, a, c, blend='MIX'):
            n = N.new('ShaderNodeMix'); n.data_type = 'RGBA'; n.blend_type = blend
            for i, v in ((0, f), (6, a), (7, c)):
                if isinstance(v, (int, float, tuple)): n.inputs[i].default_value = v
                else: L(v, n.inputs[i])
            return n.outputs[2]
        geo = N.new('ShaderNodeNewGeometry')
        bv = N.new('ShaderNodeBevel'); bv.inputs['Radius'].default_value = .0012; bv.samples = 8
        dp = N.new('ShaderNodeVectorMath'); dp.operation = 'DOT_PRODUCT'; L(bv.outputs[0], dp.inputs[0]); L(geo.outputs['Normal'], dp.inputs[1])
        edge = ramp(dp.outputs['Value'], .995, .93)
        ao = N.new('ShaderNodeAmbientOcclusion'); ao.inputs['Distance'].default_value = .018; ao.samples = 16
        cav = N.new('ShaderNodeAmbientOcclusion'); cav.inputs['Distance'].default_value = .004; cav.samples = 8
        convex = ramp(cav.outputs['AO'], .75, .95)
        chips = noise(4.0, 5, .65)
        w = ramp(math_('MULTIPLY', math_('MULTIPLY', edge, convex), ramp(chips, .45, .65, 0, 1.5)), .55, .8, 0, .8)
        grime = ramp(noise(.6, 5), .3, .7, .93, 1.02)
        fine = noise(9 if name != 'rubber' else 5, 3)
        base = mix(1.0, lin(col), grime, 'MULTIPLY')
        base = mix(w, base, lin(wear))
        base = mix(1.0, base, ramp(ao.outputs['AO'], 0, 1, .6, 1), 'MULTIPLY')
        rg = math_('ADD', ramp(noise(1.2, 4), .3, .7, rough - .05, rough + .07), math_('MULTIPLY', w, -.08))
        mt = math_('ADD', metal, math_('MULTIPLY', w, .6 if name in ('white', 'grey', 'blue') else 0.0))
        cmb = N.new('ShaderNodeCombineColor'); L(ao.outputs['AO'], cmb.inputs[0]); L(rg, cmb.inputs[1]); L(mt, cmb.inputs[2])
        bp = N.new('ShaderNodeBump'); bp.inputs['Strength'].default_value = bump; bp.inputs['Distance'].default_value = .0004 if name != 'rubber' else .0008
        L(fine, bp.inputs['Height'])
        L(base, b.inputs['Base Color']); L(rg, b.inputs['Roughness']); L(mt, b.inputs['Metallic']); L(bp.outputs[0], b.inputs['Normal'])
        em = N.new('ShaderNodeEmission'); em.name = 'BAKE'
        for k, s in (('A', base), ('ORM', cmb.outputs[0])):
            r = N.new('NodeReroute'); r.name = 'S_' + k; L(s, r.inputs[0])
        t = N.new('ShaderNodeTexImage'); t.name = 'TARGET'; N.active = t
    for name, (col, k) in GLOW.items():
        m = bpy.data.materials.new(name); m.use_nodes = True; nt = m.node_tree; N = nt.nodes; L = nt.links.new
        b = N['Principled BSDF']
        c = tuple(v * k for v in lin(col)[:3]) + (1,)
        rgb = N.new('ShaderNodeRGB'); rgb.outputs[0].default_value = c
        b.inputs['Base Color'].default_value = (0, 0, 0, 1); L(rgb.outputs[0], b.inputs['Emission Color']); b.inputs['Emission Strength'].default_value = 2.2
        em = N.new('ShaderNodeEmission'); em.name = 'BAKE'
        r = N.new('NodeReroute'); r.name = 'S_E'; L(rgb.outputs[0], r.inputs[0])
        t = N.new('ShaderNodeTexImage'); t.name = 'TARGET'; N.active = t


# ---------------- the tool ----------------
W = 3.0          # half width of the shell
# grip centerline in design space, top to bottom
GRIP = [(-11.2, -1.5), (-12.1, -3.6), (-13.4, -5.8), (-14.9, -8.2), (-16.2, -10.6), (-17.1, -12.6), (-17.4, -13.6)]


def grip_taper(s):
    kw = .95 + .08 * math.sin(s * 3.1) + (.12 if s > .8 else 0) * (s - .8) * 5
    kh = 1.2 - .25 * min(s / .3, 1) + .15 * max(0, (s - .55) / .45)
    if s > .9: k = (s - .9) / .1; kw *= 1 - .35 * k * k; kh *= 1 - .3 * k * k
    return kw, kh


def build():
    # ---- inner dark frame
    fr = body([(-12.5, -3.0), (-12.5, 3.6), (1.5, 3.8), (3, 2.6), (13.5, 2.6), (13.5, -2.8), (12, -3.9), (-4, -3.9), (-6, -4.6), (-12, -4.6)],
              sect(2.3, -5, 4.2, .8))
    cut(fr, prism([(-5.2, -1.6), (8, -1.6), (8, 2.4), (-4.2, 2.4), (-5.2, 1.4)], -5, 5))
    add('Frame', fr, 'dark', .12)
    # spine under the core and the core's back wall
    add('Frame', box(-5.6, -4.0, -1.9, 1.9, -1.8, 2.6, .3), 'black')

    # ---- rear drum
    add('Pommel', lathe([(-14.6, 0), (-14.6, 1.6), (-14.9, 1.9), (-14.9, 2.7), (-14.5, 3.3), (-14.0, 3.3), (-13.9, 3.05), (-13.5, 3.05),
                         (-13.4, 3.45), (-12.6, 3.45), (-12.4, 3.7), (-11.6, 3.7), (-11.6, 0)], 48), 'dark', .05)
    add('Pommel', ring(-14.95, -14.7, 2.05, 2.5), 'steel', 0)
    add('Pommel', ring(-14.75, -14.5, .7, 1.35), 'glow', 0)
    add('Pommel', rod(-14.85, -14.5, .55), 'steel', 0)
    add('Pommel', ring(-13.95, -13.45, 3.0, 3.15), 'dim', 0)
    for k in range(6):
        o = box(-13.4, -12.6, -.35, .35, 3.3, 3.65); move(o, Matrix.Rotation(math.radians(60 * k + 30), 4, 'X')); add('Pommel', o, 'steel', .06)
    # top block over the drum
    add('TopSpine', body([(-14.2, 2.6), (-14.2, 4.3), (-13.6, 4.9), (-11.0, 4.9), (-11.0, 2.6)], sect(1.5, 2, 5, .5)), 'dark', .1)
    both('TopSpine', lambda s: box(-13.4, -12.4, s * 1.4, s * 1.56, 3.9, 4.3), 'glow', .03)
    add('TopSpine', box(-13.3, -11.6, -.5, .5, 4.8, 5.05), 'black', .05)

    # ---- rear white shell
    sec = sect(W, -4.4, 5.0, 1.5, 1.0, 1.7, True)
    sh = body([(-12.3, -1.2), (-12.3, 3.6), (-11.2, 5.0), (1.6, 5.0), (2.4, 4.2), (2.4, 2.3), (1.6, 1.9), (-3.6, 1.9), (-4.8, .9),
               (-4.8, -1.2), (-4.0, -1.9), (3.5, -1.9), (4.6, -2.6), (3.6, -3.6), (-5.5, -3.6), (-7.5, -3.0), (-10.5, -2.6)], sec)
    # panel seams
    sides(sh, line((-9.6, 5.5), (-9.6, 2.6)), 1.5)
    sides(sh, line((-9.6, 2.65), (-7.4, .45)), W - .18)
    sides(sh, line((-7.4, .5), (-7.4, -4)), 1.5)
    sides(sh, line((-.2, 5.5), (-.2, 3.6)), 1.5)
    sides(sh, line((-.2, 3.65), (1.0, 2.45)), W - .18)
    sides(sh, line((-2.6, -1.5), (-3.6, -4)), 1.5)
    # recessed slots
    sides(sh, [(-8.9, 2.9), (-8.3, 3.5), (-6.9, 3.5), (-7.5, 2.9)], W - .45)
    sides(sh, [(-11.5, .2), (-11.5, 2.2), (-10.7, 2.2), (-10.7, -.4)], W - .3)
    sides(sh, [(-1.6, -2.95), (2.6, -2.95), (3.0, -2.55), (-1.2, -2.55)], W - .25)
    cut(sh, prism(rect(-8.5, -1.0, -1.0, 1.0, .3), 4.75, 6, 'z'))
    add('SidePlate', sh, 'white', .16, 3)
    both('SidePlate', lambda s: prism([(-9.2, 2.8), (-8.4, 3.6), (-6.6, 3.6), (-7.4, 2.8)], s * 2.4, s * 2.62), 'black', 0)
    both('SidePlate', lambda s: prism([(-11.6, .1), (-11.6, 2.3), (-10.6, 2.3), (-10.6, -.5)], s * 2.5, s * 2.76), 'dark', 0)
    both('SidePlate', lambda s: prism([(-1.8, -3.0), (2.7, -3.0), (3.2, -2.5), (-1.3, -2.5)], s * 2.5, s * 2.8), 'dark', 0)
    both('SidePlate', lambda s: prism(rect(-.9, -2.83, 1.6, -2.67), s * 2.7, s * 2.86), 'glow', 0)
    # round emblem
    for s in (1, -1):
        o = ring(W - .1, W + .1, .5, .72, (-2.0, 0, 3.0), 'y', 32, .04); o2 = rod(W - .1, W + .05, .5, (-2.0, 0, 3.0), 'y', 32, .03)
        if s < 0:
            for q in (o, o2): move(q, Matrix.Scale(-1, 4, (0, 1, 0))); q.data.flip_normals()
        add('SidePlate', o, 'grey', 0); add('SidePlate', o2, 'dark', 0)
        add('SidePlate', box(-4.9, -3.9, s * (W - .05), s * (W + .04), 3.0, 3.25), 'blue', 0)
        add('SidePlate', box(-4.9, -4.65, s * (W - .05), s * (W + .04), 2.5, 3.0), 'blue', 0)
        add('SidePlate', box(-4.4, -4.1, s * (W - .05), s * (W + .04), 2.6, 2.85), 'dark', 0)
    # top charge strip
    add('ChargeWindow', prism(rect(-8.6, -1.1, -.9, 1.1, .3), 4.6, 4.82, 'z'), 'black', 0)
    for i in range(6):
        x = -7.9 + i * 1.1
        add('ChargeWindow', prism(rect(x, -.65, x + .8, .65, .1), 4.8, 4.93, 'z'), 'glow' if i < 5 else 'dim', .03, 1)

    # ---- front shroud
    fsec = sect(W + .1, -4.3, 3.3, 1.4, 1.4, None, True)
    fs = body([(7.2, -4.3), (6.2, -3.0), (6.2, -1.4), (7.4, -.6), (7.4, 1.6), (8.4, 3.3), (13.2, 3.3), (14.4, 2.2), (14.4, -2.4), (12.8, -4.3)], fsec)
    cut(fs, rod(12.5, 16, 3.05, seg=48, e=0.01))
    cut(fs, prism(rect(7, -.9, 15, .9), 2.7, 5, 'z'))
    vent = [(9.0, .5), (12.6, .5), (13.1, 1.0), (13.1, 1.6), (9.5, 1.6), (9.0, 1.1)]
    sides(fs, vent, W - .6)
    sides(fs, [(9.4, -2.2), (12.4, -2.2), (13.0, -1.6), (13.0, -1.1), (10.0, -1.1), (9.4, -1.7)], W - .02)
    sides(fs, line((8.4, 4), (8.4, -.4)), 1.2)
    sides(fs, line((8.4, -.35), (9.6, -1.55)), W - .08)
    sides(fs, line((9.0, -2.0), (9.0, -5)), 1.2)
    add('Sleeve', fs, 'white', .16, 3)
    both('Sleeve', lambda s: prism(rect(8.8, .3, 13.3, 1.8), s * 2.2, s * 2.6), 'black', 0)
    for i in range(5):
        x = 9.3 + i * .72
        both('Fin%d' % i, lambda s, x=x: prism([(x, .4), (x + .3, .4), (x + .65, 1.7), (x + .35, 1.7)], s * 2.5, s * 2.95), 'steel', .04, 1)
    both('Sleeve', lambda s: prism([(9.6, -2.05), (12.3, -2.05), (12.8, -1.55), (12.8, -1.25), (10.1, -1.25), (9.6, -1.75)], s * 3.0, s * 3.16), 'grey', .04, 1)
    brow = body([(4.6, 1.9), (5.4, 2.9), (8.6, 3.15), (8.6, 1.9)], sect(2.55, 1.8, 3.2, .7, .1))
    add('Sleeve', brow, 'white', .1)
    # collar between core and shroud
    add('Sleeve', body([(5.6, -3.4), (5.6, 2.2), (6.4, 2.6), (8.6, 2.6), (8.6, -3.4)], sect(2.4, -3.6, 2.7, 1.0)), 'dark', .1)
    # lower bridge
    add('SidePlate', body([(3.0, -3.7), (3.0, -2.4), (4.0, -1.8), (7.0, -1.8), (7.0, -3.9), (3.4, -4.0)], sect(2.75, -4.1, -1.7, .3, .8)), 'grey', .1)
    for i in range(4):
        x = 4.2 + i * 1.9
        add('Frame', box(x, x + 1.0, -1.3, 1.3, -4.6 + (.2 if i > 1 else 0) * 0, -3.6, .15), 'dark', .06)

    # ---- exposed core
    add('Barrel', rod(-4.5, 6.5, 1.2), 'glow', 0)
    add('Barrel', ring(-4.4, -3.4, 1.0, 1.75), 'steel', 0)
    add('Barrel', ring(5.0, 6.0, 1.0, 1.75), 'steel', 0)
    add('Barrel', lathe([(-3.5, 0), (-3.5, 1.4), (-3.1, 1.6), (-.9, 1.6), (-.4, 1.35), (-.4, 0)], 40), 'hot', 0)
    for x in (-2.5, -1.6): add('Barrel', ring(x, x + .25, 1.4, 1.72), 'dark', 0)
    add('Barrel', ring(-.5, 0, 1.0, 1.5), 'steel', 0)
    for i in range(9):
        x = .3 + i * .52; add('Barrel', ring(x, x + .16, 1.1, 1.32, seg=32, e=.04), 'hot', 0)
    for s in (1, -1):
        add('Barrel', rod(-4.2, 6.0, .2, (0, s * 1.75, -1.3), seg=12), 'steel', 0)
        add('Barrel', rod(-4.2, 6.0, .2, (0, s * 1.75, 1.3), seg=12), 'steel', 0)
    add('Frame', body([(1.8, 1.9), (1.8, 3.0), (8.6, 3.0), (8.6, 1.9)], sect(2.0, 1.8, 3.1, .5, .2)), 'dark', .08)
    both('Frame', lambda s: prism([(2.6, 2.2), (4.2, 2.2), (4.5, 2.5), (2.9, 2.5)], s * 1.9, s * 2.06), 'grey', .02, 1)

    # ---- top rail
    tz = 4.0
    add('TopSpine', rod(1.5, 13.6, .62, (0, 0, tz)), 'steel', 0)
    add('TopSpine', rod(1.5, 12.8, .3, (0, 1.05, 3.55), seg=12), 'dark', 0)
    add('TopSpine', rod(1.5, 12.8, .3, (0, -1.05, 3.55), seg=12), 'dark', 0)
    add('TopSpine', body([(1.8, 2.8), (1.8, 4.9), (3.2, 4.9), (3.9, 4.2), (3.9, 2.8)], sect(1.5, 2.5, 5.0, .5)), 'dark', .1)
    add('TopSpine', box(7.6, 8.6, -.8, .8, 2.6, 4.75, .15), 'dark', .08)
    add('TopSpine', prism([(12.6, 2.6), (14.2, 2.6), (14.4, 4.3), (13.8, 5.1), (13.0, 5.1)], -.45, .45), 'dark', .08)
    add('TopSpine', ring(13.5, 14.6, .3, .75, (0, 0, tz), seg=24), 'dark', 0)
    add('TopSpine', rod(13.5, 14.45, .32, (0, 0, tz), seg=16), 'glow', 0)
    add('TopSpine', box(4.6, 6.4, -.4, .4, 4.4, 5.0, .15), 'dark', .06)
    add('TopSpine', box(5.0, 6.0, -.2, .2, 4.95, 5.08), 'glow', .02, 1)

    # ---- muzzle
    add('Nozzle', lathe([(12.0, 0), (12.0, 2.95), (14.3, 2.95), (14.5, 3.2), (15.3, 3.2), (15.8, 2.85), (15.8, 2.45), (15.2, 2.35), (15.2, 0)], 56), 'dark', .04)
    for k in range(4):
        o = box(14.4, 15.5, -.45, .45, 3.0, 3.45, .15); move(o, Matrix.Rotation(math.radians(45 + 90 * k), 4, 'X')); add('Nozzle', o, 'black', .06)
    add('NozzleRing', ring(15.1, 15.55, 1.65, 2.38, seg=56, e=.12), 'glow', 0)
    add('NozzleRing', ring(15.1, 15.7, 1.3, 1.65, seg=48), 'steel', 0)
    add('NozzleRing', ring(15.1, 15.45, .85, 1.3, seg=40), 'dim', 0)
    add('Bore', lathe([(15.1, 0), (15.1, .85), (15.4, .85), (15.65, .6), (15.75, 0)], 32), 'hot', 0)
    # lower nub
    add('Sleeve', rod(11.5, 14.0, .75, (0, 0, -3.75), seg=24), 'dark', 0)
    add('Sleeve', rod(13.9, 14.08, .4, (0, 0, -3.75), seg=16, e=.03), 'dim', 0)

    # ---- bolts
    for i, (x, y, z) in enumerate([(-10.6, W, 2.9), (-6.2, W, -1.6), (0.9, W, 3.1), (8.0, W + .1, -2.2), (12.9, W + .1, -.3)]):
        bolt('Bolt%d' % i, x, y, z)

    # ---- trigger and guard
    add('GuardBar', sweep(spline([(-4.0, -3.6), (-4.9, -5.4), (-5.9, -7.2), (-7.6, -8.0), (-10.8, -7.9), (-14.0, -7.4)], 6), .75, .42, 12, 3.5), 'dark', 0)
    add('GuardStem', sweep(spline([(-7.8, -3.8), (-8.1, -5.3), (-8.7, -6.4), (-9.5, -7.0)], 5), .38, .36, 10, 3, lambda s: (1, 1.2 - .5 * s)), 'steel', 0)
    both('GuardBar', lambda s: move(sweep(spline([(-5.2, -6.0), (-6.0, -7.25), (-7.6, -8.0), (-9.5, -7.95)], 5), .06, .14, 8), Matrix.Translation((0, s * .74, 0))), 'glow', 0)

    # ---- grip
    # heel cap and neck collar
    G = spline(GRIP, 6); n = len(G) - 1
    def band(s0, s1, grow, mat):
        i0, i1 = int(s0 * n), int(s1 * n)
        add('Handle', sweep(G[i0:i1 + 1], 1.65 + grow, 2.5 + grow, 24, 2.6, lambda s: grip_taper((i0 + s * (i1 - i0)) / n)), mat, 0)
    band(.1, .24, .14, 'dark'); band(.78, .9, .14, 'dark'); band(.25, .28, .08, 'black'); band(.74, .77, .08, 'black')
    # side panels and accents follow the grip surface
    def patch(s0, s1, a0, a1, grow, mat):
        i0, i1 = int(s0 * n), int(s1 * n)
        for sd in (1, -1):
            bm = bmesh.new(); outer, inner = [], []
            for i in range(i0, i1 + 1):
                d = (G[min(i + 1, n)] - G[max(i - 1, 0)]).normalized(); nr = Vector((-d.y, d.x)); kw, kh = grip_taper(i / n)
                ro, ri = [], []
                for j in range(9):
                    t = math.radians(a0 + (a1 - a0) * j / 8); cs, sn = math.cos(t), math.sin(t)
                    u = math.copysign(abs(cs) ** (2 / 2.6), cs); v = abs(sn) ** (2 / 2.6)
                    for lst, g in ((ro, grow), (ri, -.3)):
                        q = G[i] + nr * u * (2.5 + g) * kh; lst.append(bm.verts.new((q.x, sd * v * (1.65 + g) * kw, q.y)))
                outer.append(ro); inner.append(ri)
            for L_, f in ((outer, 0), (inner, 1)):
                for A, B in zip(L_, L_[1:]):
                    for j in range(8): bm.faces.new((A[j], A[j + 1], B[j + 1], B[j]))
            for i in range(len(outer) - 1):
                for j in (0, 8): bm.faces.new((outer[i][j], outer[i + 1][j], inner[i + 1][j], inner[i][j]))
            for i in (0, -1):
                for j in range(8): bm.faces.new((outer[i][j], outer[i][j + 1], inner[i][j + 1], inner[i][j]))
            add('Handle', obj(bm), mat, .03, 1)
    patch(.34, .7, 50, 130, .1, 'black')
    patch(.40, .64, 84, 96, .14, 'dark')
    patch(.81, .87, 70, 105, .19, 'glow')
    # neck block joining grip and frame
    add('Frame', body([(-13.8, -2.0), (-14.4, -4.2), (-13.2, -5.6), (-10.0, -5.6), (-9.0, -4.4), (-9.0, -2.0)], sect(2.1, -6, -1, .3, .6)), 'dark', .15)
    both('Frame', lambda s: prism(rect(-12.0, -4.3, -10.8, -3.9, .1), s * 2.0, s * 2.16), 'glow', .02, 1)


def keyed():
    # The game seats SM_Grip 11.65 cm behind and 3.655 cm below the center of SM_Body.
    # SM_Grip takes the upper grip and SM_Body is a block hidden inside the core.
    G = spline(GRIP, 6); n = len(G) - 1; k = 15
    add('Grip', sweep(G[:k + 1], 1.65, 2.5, 24, 2.6, lambda s: grip_taper(s * k / n)), 'rubber', 0)
    add('Handle', sweep(G[k - 1:], 1.64, 2.49, 24, 2.6, lambda s: grip_taper((k - 1 + s * (n - k + 1)) / n)), 'rubber', 0)
    S = 32 / np.ptp(np.concatenate([verts(o) for _, o in PIECES]), 0).max()
    lo, hi = bounds('Grip'); b = (lo + hi) / 2 + [GRIP_BACK / S, 0, GRIP_DOWN / S]
    print('KEY body', b.round(2))
    if abs(b[2]) > .8 or not -12 < b[0] < 6: raise RuntimeError('body key block would show at %s' % b)
    add('Body', box(b[0] - .4, b[0] + .4, -.4, .4, b[2] - .3, b[2] + .3), 'dark', 0)
    return S


# ---------------- assembly ----------------
def verts(o):
    a = np.empty(len(o.data.vertices) * 3); o.data.vertices.foreach_get('co', a); return a.reshape(-1, 3)


def bounds(part):
    V = np.concatenate([verts(o) for p, o in PIECES if p == part]); return V.min(0), V.max(0)


def assemble():
    """The game reads aim, up, and the grip seat from part bounds, so those centers must be exact."""
    # The game scales the tool so its longest side is 32 cm.
    S = keyed()
    print('SCALE', S)
    M = Matrix.Translation((OX, 0, OZ)) @ Matrix.Scale(S, 4)
    for _, o in PIECES: move(o, M)
    ctr = lambda p: sum(bounds(p)) / 2
    for part in ('Nozzle', 'Pommel', 'Barrel'):
        c = ctr(part)
        if abs(c[2] - OZ) > .01 or abs(c[1]) > .01: raise RuntimeError('%s is off the barrel axis: %s' % (part, c))
    d = ctr('Body') - ctr('Grip')
    if np.abs(d - [GRIP_BACK, 0, GRIP_DOWN]).max() > .01: raise RuntimeError('grip seat is off: %s' % d)
    if abs(ctr('Body')[1] - ctr('ChargeWindow')[1]) > .01 or ctr('ChargeWindow')[2] < ctr('Body')[2] + 1: raise RuntimeError('charge window is not above the body')
    for p in PARTS:
        if not any(q == p for q, _ in PIECES): raise RuntimeError('missing part ' + p)


def join():
    """Join everything into one object for baking; a face attribute remembers the part."""
    objs = []
    for p, o in PIECES:
        a = o.data.attributes.new('part', 'INT', 'FACE'); a.data.foreach_set('value', [PARTS.index(p)] * len(o.data.polygons)); objs.append(o)
    with bpy.context.temp_override(active_object=objs[0], selected_editable_objects=objs, selected_objects=objs, object=objs[0]):
        bpy.ops.object.join()
    o = objs[0]; o.name = 'Converter'
    bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-4)
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    for f in bm.faces: f.smooth = True
    for e in bm.edges: e.smooth = len(e.link_faces) == 2 and e.calc_face_angle(0) < math.radians(40)
    bm.to_mesh(o.data); bm.free()
    md = o.modifiers.new('wn', 'WEIGHTED_NORMAL'); md.keep_sharp = True; md.weight = 60; apply(o, md)
    o.data.transform(Matrix.Scale(.01, 4))
    return o


# ---------------- baking ----------------
def unwrap(o):
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True); bpy.context.view_layer.objects.active = o
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=.003, area_weight=0, scale_to_bounds=False)
    bpy.ops.uv.pack_islands(margin=.003, rotate=True)
    bpy.ops.object.mode_set(mode='OBJECT')


def bake(o, res=2048):
    sc = bpy.context.scene; sc.render.bake.margin = 8; sc.render.bake.use_clear = True
    imgs = {}
    for k, spp in (('A', 24), ('ORM', 24), ('E', 4), ('N', 8)):
        im = bpy.data.images.new('T_Converter_' + k, res, res, alpha=False)
        if k in ('ORM', 'N'): im.colorspace_settings.name = 'Non-Color'
        for m in o.data.materials:
            nt = m.node_tree; N = nt.nodes; N['TARGET'].image = im; N.active = N['TARGET']
            out = N['Material Output']; em = N['BAKE']
            if k == 'N': nt.links.new(N['Principled BSDF'].outputs[0], out.inputs[0]); continue
            for l in list(em.inputs[0].links): nt.links.remove(l)
            src = N.get('S_' + k)
            if src: nt.links.new(src.outputs[0], em.inputs[0])
            else: em.inputs[0].default_value = {'A': (.01, .03, .08, 1), 'ORM': (1, .4, 0, 1), 'E': (0, 0, 0, 1)}[k]
            nt.links.new(em.outputs[0], out.inputs[0])
        sc.cycles.samples = spp
        bpy.ops.object.bake(type='NORMAL' if k == 'N' else 'EMIT')
        im.filepath_raw = os.path.join(OUT, im.name + '.png'); im.file_format = 'PNG'; im.save(); imgs[k] = im
        print('BAKED', k, flush=True)
    return imgs


def load():
    imgs = {}
    for k in ('A', 'ORM', 'E', 'N'):
        imgs[k] = bpy.data.images.load(os.path.join(OUT, 'T_Converter_' + k + '.png'))
        if k in ('ORM', 'N'): imgs[k].colorspace_settings.name = 'Non-Color'
    return imgs


def baked_material(imgs):
    m = bpy.data.materials.new('Converter'); m.use_nodes = True; nt = m.node_tree; N = nt.nodes; L = nt.links.new; b = N['Principled BSDF']
    def tx(k):
        n = N.new('ShaderNodeTexImage'); n.image = imgs[k]; return n.outputs[0]
    L(tx('A'), b.inputs['Base Color'])
    sp = N.new('ShaderNodeSeparateColor'); L(tx('ORM'), sp.inputs[0]); L(sp.outputs[1], b.inputs['Roughness']); L(sp.outputs[2], b.inputs['Metallic'])
    nm = N.new('ShaderNodeNormalMap'); L(tx('N'), nm.inputs['Color']); L(nm.outputs[0], b.inputs['Normal'])
    L(tx('E'), b.inputs['Emission Color']); b.inputs['Emission Strength'].default_value = 2.2
    return m


def export(o):
    me = o.data; idx = np.empty(len(me.polygons), int); me.attributes['part'].data.foreach_get('value', idx)
    info = {}
    for i, p in enumerate(PARTS):
        d = me.copy(); bm = bmesh.new(); bm.from_mesh(d); bm.faces.ensure_lookup_table()
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if idx[f.index] != i], context='FACES')
        bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS'); bm.to_mesh(d); bm.free()
        d.attributes.remove(d.attributes['part'])
        q = bpy.data.objects.new('SM_' + p, d); d.name = q.name; bpy.context.scene.collection.objects.link(q)
        V = verts(q) * [100, -100, 100]; info['SM_' + p] = [((V.min(0) + V.max(0)) / 2).round(3).tolist(), ((V.max(0) - V.min(0)) / 2).round(3).tolist()]
        bpy.ops.object.select_all(action='DESELECT'); q.select_set(True); bpy.context.view_layer.objects.active = q
        bpy.ops.export_scene.gltf(filepath=os.path.join(OUT, q.name + '.glb'), export_format='GLB', use_selection=True, export_yup=True,
                                  export_animations=False, export_materials='EXPORT', export_image_format='NONE', export_tangents=False)
        bpy.data.objects.remove(q)
    json.dump(info, open(os.path.join(OUT, 'parts.json'), 'w'), indent=0)


# ---------------- previews ----------------
def setup_render():
    sc = bpy.context.scene; sc.render.engine = 'CYCLES'; sc.cycles.use_denoising = True
    try:
        pr = bpy.context.preferences.addons['cycles'].preferences
        for t in ('OPTIX', 'CUDA'):
            pr.compute_device_type = t; pr.get_devices()
            if any(d.type == t for d in pr.devices):
                for d in pr.devices: d.use = True
                sc.cycles.device = 'GPU'; break
    except Exception as e: print(e)
    sc.view_settings.view_transform = 'AgX'; sc.view_settings.look = 'AgX - Punchy'
    w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True
    bg = w.node_tree.nodes['Background']; bg.inputs[0].default_value = (.55, .58, .62, 1); bg.inputs[1].default_value = .7
    for loc, e, s in (((.3, .5, .6), 14, .5), ((-.5, .3, .2), 5, .4), ((.1, -.5, .5), 12, .5), ((.5, -.2, -.1), 3, .3)):
        l = bpy.data.lights.new('l', 'AREA'); l.energy = e; l.size = s; lo = bpy.data.objects.new('l', l); sc.collection.objects.link(lo)
        lo.location = loc; lo.rotation_euler = (-Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    cd = bpy.data.cameras.new('c'); cd.clip_start = .01; cam = bpy.data.objects.new('c', cd); sc.collection.objects.link(cam); sc.camera = cam
    return cam


def shot(cam, name, loc, at, res=(900, 800), lens=95, alpha=False, spp=32 if FULL else 12):
    sc = bpy.context.scene; cam.location = loc; cam.rotation_euler = (Vector(at) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    cam.data.sensor_fit = 'AUTO'; cam.data.lens = lens
    sc.render.resolution_x, sc.render.resolution_y = res; sc.render.film_transparent = alpha; sc.cycles.samples = spp
    sc.render.filepath = os.path.join(OUT, name + '.png'); bpy.ops.render.render(write_still=True)


def hand():
    f = os.path.join(HERE, 'hand.pkl')
    if not os.path.exists(f): return None
    out, eye, cam = pickle.load(open(f, 'rb'))
    m = bpy.data.materials.new('hand'); m.use_nodes = True; m.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (.25, .25, .27, 1)
    obs = []
    for P, T, _ in out:
        me = bpy.data.meshes.new('h'); me.from_pydata((P * [.01, -.01, .01]).tolist(), [], T[:, ::-1].tolist()); me.update()
        me.polygons.foreach_set('use_smooth', [True] * len(me.polygons)); me.materials.append(m)
        o = bpy.data.objects.new('h', me); bpy.context.scene.collection.objects.link(o); obs.append(o)
    return obs, eye, cam


def previews(cam, o):
    V = verts(o); c = Vector((V.min(0) + V.max(0)) / 2)
    if REUSE: return shot(cam, 'icon', c + Vector((.42, .72, .2)), c, (512, 512), 80, True, 64)
    shot(cam, 'hero', c + Vector((.55, .62, .22)), c)
    if FULL: shot(cam, 'side', c + Vector((0, .9, 0)), c)
    if FULL: shot(cam, 'rear', c + Vector((-.55, .55, .35)), c)
    if FULL: shot(cam, 'icon', c + Vector((.42, .72, .2)), c, (512, 512), 80, True, 64)
    h = hand()
    if h:
        obs, eye, R = h; F = np.array([1, -1, 1])
        right, fwd, up = [Vector(R[i] * F) for i in range(3)]
        M = Matrix((right, up, -fwd)).transposed().to_4x4(); M.translation = Vector(eye * F * .01); cam.matrix_world = M
        cam.data.sensor_fit = 'VERTICAL'; cam.data.angle_y = 2 * math.atan(.5625)
        sc = bpy.context.scene; sc.render.resolution_x, sc.render.resolution_y = 1280, 576; sc.render.film_transparent = False; sc.cycles.samples = 16
        sc.render.filepath = os.path.join(OUT, 'fp.png'); bpy.ops.render.render(write_still=True)
        shot(cam, 'held', c + Vector((.1, .9, .1)), c + Vector((-.05, 0, 0)), lens=70, spp=12)
        for q in obs: bpy.data.objects.remove(q)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.save_version = 0
    make_materials(); build(); assemble()
    for p in ('Body', 'Grip', 'Nozzle', 'Pommel', 'Barrel', 'ChargeWindow'):
        lo, hi = bounds(p); print('PART', p, ((lo + hi) / 2).round(2))
    o = join(); V = verts(o); print('SIZE', (V.min(0) * 100).round(1), (V.max(0) * 100).round(1), 'faces', len(o.data.polygons), flush=True)
    cam = setup_render()
    if FULL:
        unwrap(o); imgs = load() if REUSE else bake(o)
        o.data.materials.clear(); o.data.materials.append(baked_material(imgs))
        o.data.polygons.foreach_set('material_index', [0] * len(o.data.polygons))
        if not REUSE: export(o)
    previews(cam, o)


try: main()
except Exception: log_failure('Matter converter build failed', traceback.format_exc()); raise
