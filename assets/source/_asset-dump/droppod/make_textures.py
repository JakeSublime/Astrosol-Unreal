"""Generate drop pod textures. Arrays are bottom-up: row 0 is v=0."""
import os, sys, math
import numpy as np
import bpy
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pod_layout as L

F = np.float32


def load(path):
    img = bpy.data.images.load(path)
    w, h = img.size
    px = np.empty(w * h * 4, F); img.pixels.foreach_get(px)
    bpy.data.images.remove(img)
    return px.reshape(h, w, 4)[..., :3]


def save(name, arr):
    arr = np.asarray(arr, F)
    if arr.ndim == 2:
        arr = np.repeat(arr[..., None], 3, 2)
    h, w, _ = arr.shape
    buf = np.ones((h, w, 4), F); buf[..., :3] = np.clip(arr, 0, 1)
    img = bpy.data.images.new(name, w, h, alpha=False)
    img.pixels.foreach_set(buf.ravel())
    img.filepath_raw = os.path.join(L.TEX, name + ".png"); img.file_format = "PNG"
    img.save(); bpy.data.images.remove(img)
    print("TEX", name)


def noise(h, w, cy, cx, seed):
    g = np.random.default_rng(seed).random((cy, cx)).astype(F)
    y = np.arange(h, dtype=F) * cy / h; x = np.arange(w, dtype=F) * cx / w
    y0 = y.astype(int); x0 = x.astype(int)
    fy = y - y0; fx = x - x0
    fy = (fy * fy * (3 - 2 * fy))[:, None]; fx = (fx * fx * (3 - 2 * fx))[None, :]
    y1 = (y0 + 1) % cy; x1 = (x0 + 1) % cx
    a = g[y0][:, x0]; b = g[y0][:, x1]; c = g[y1][:, x0]; d = g[y1][:, x1]
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy


def fbm(h, w, cy, cx, seed, oct=5):
    out = np.zeros((h, w), F); amp = 1; tot = 0
    for i in range(oct):
        if cy > h // 2 or cx > w // 2: break
        out += amp * noise(h, w, cy, cx, seed + i * 17); tot += amp
        amp *= 0.55; cy *= 2; cx *= 2
    return out / tot


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)


def normal_from(hgt, strength):
    dx = (np.roll(hgt, -1, 1) - np.roll(hgt, 1, 1)) * strength
    dy = (np.roll(hgt, -1, 0) - np.roll(hgt, 1, 0)) * strength
    n = np.stack([-dx, -dy, np.ones_like(hgt)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 0.5 + 0.5  # OpenGL; flipped on Unreal import


def col(c): return np.array(c, F)


def mix(a, b, t):
    t = t[..., None] if np.ndim(t) == 2 else t
    return a * (1 - t) + b * t


# ---------- labels ----------
LAB = load(os.path.join(L.WORK, "labels.png"))[::-1, :, 0]
BOX = {"07": (0, 0, 780, 470), "ESCAPE": (0, 470, 1000, 640), "RESCUE": (790, 0, 1600, 150),
       "HOT": (790, 155, 1700, 275), "EJECT": (790, 280, 1500, 450), "SUPPLIES": (0, 650, 780, 820),
       "O2": (790, 650, 1080, 820), "NOSTEP": (1090, 650, 1800, 820), "PWR": (0, 830, 290, 1000),
       "NAV": (290, 830, 590, 1000), "LIFE": (590, 830, 890, 1000), "WARN": (890, 830, 1400, 1000)}


def label(name):
    x0, y0, x1, y1 = BOX[name]
    m = LAB[y0:y1, x0:x1]
    ys, xs = np.where(m > 0.3)
    return m[ys.min():ys.max() + 1, xs.min():xs.max() + 1][::-1]


def resize(m, h, w):
    # box-ish supersample
    acc = np.zeros((h, w), F)
    for oy in (0.25, 0.75):
        for ox in (0.25, 0.75):
            yy = np.clip(((np.arange(h) + oy) * m.shape[0] / h).astype(int), 0, m.shape[0] - 1)
            xx = np.clip(((np.arange(w) + ox) * m.shape[1] / w).astype(int), 0, m.shape[1] - 1)
            acc += m[yy][:, xx]
    return acc / 4


def stamp(dst, name, cx, cy, h, w=None):
    m = label(name); h = int(h)
    w = int(w or h * m.shape[1] / m.shape[0])
    r = resize(m, h, w)
    ys = np.clip(np.arange(h) + int(cy - h / 2), 0, dst.shape[0] - 1)
    xs = (np.arange(w) + int(cx - w / 2)) % dst.shape[1]
    dst[np.ix_(ys, xs)] = np.maximum(dst[np.ix_(ys, xs)], r)


def rrect(x, y, hw, hh, r):
    qx = np.abs(x) - (hw - r); qy = np.abs(y) - (hh - r)
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


GRAY = col((0.40, 0.41, 0.42))
DARK = col((0.20, 0.205, 0.215))
WHITE = col((0.70, 0.69, 0.65))
ORANGE = col((0.78, 0.40, 0.12))


def hull():
    W, H = 4096, 2048
    prof = L.outer_profile(); a = L.arc(prof); tot = a[-1]
    s = (np.arange(H) + 0.5) / H * tot
    Z = np.interp(s, a, prof[:, 1]).astype(F)[:, None]
    R = np.interp(s, a, prof[:, 0]).astype(F)[:, None]
    S = s.astype(F)[:, None]
    U = ((np.arange(W) + 0.5) / W).astype(F)[None, :]
    A = (U - 0.5) * 2 * np.pi  # angle
    circ = 2 * np.pi * np.maximum(R, 0.05)
    px_m = tot / H

    def vrow(z): return float(L.hull_v(z)) * H
    def ucol(deg): return (deg / 360 + 0.5) * W
    def dang(deg):
        return (A - math.radians(deg) + np.pi) % (2 * np.pi) - np.pi
    def put(dst, name, deg, z, hm):
        r = float(L.body_r(z)) if z < L.CAP_Z else float(L.cap_r(z))
        m = label(name); wm = hm * m.shape[1] / m.shape[0]
        stamp(dst, name, ucol(deg), vrow(z), hm / px_m, wm / (2 * np.pi * r) * W)

    big = fbm(H, W, 4, 8, 1); mid = fbm(H, W, 16, 32, 2); fine = fbm(H, W, 128, 256, 3, 3)
    streak = fbm(H, W, 3, 160, 4, 3)
    rng = np.random.default_rng(7)

    alb = np.zeros((H, W, 3), F) + GRAY
    rough = np.full((H, W), 0.5, F); metal = np.full((H, W), 0.25, F)
    hgt = np.zeros((H, W), F); edge = np.full((H, W), 9.0, F)
    paint = np.zeros((H, W), F)

    def panels(z0, z1, n, off, colors, seed):
        s0, s1 = float(L.hull_v(z0)) * tot, float(L.hull_v(z1)) * tot
        rows = np.where((s >= s0) & (s < s1))[0]
        if not len(rows): return
        sl = slice(rows[0], rows[-1] + 1)
        k = (U * n + off) % n
        idx = np.floor(k).astype(int); fu = k - idx
        c = circ[sl]
        dx = np.minimum(fu, 1 - fu) / n * c
        dy = np.minimum(S[sl] - s0, s1 - S[sl])
        d = np.minimum(dx, dy)
        rr = np.random.default_rng(seed)
        table = np.array([colors[i % len(colors)] for i in range(n)], F) * rr.uniform(0.92, 1.06, (n, 1)).astype(F)
        isp = np.array([1.0 if colors[i % len(colors)] is WHITE else 0.0 for i in range(n)], F)
        alb[sl] = table[idx[0]][None]
        paint[sl] = isp[idx[0]][None]
        edge[sl] = d
        # rivets
        pitch = 0.09
        along = (fu / n * c) % pitch - pitch / 2
        along2 = (S[sl] - s0) % pitch - pitch / 2
        rv = np.minimum(np.hypot(along, dy - 0.025), np.hypot(dx - 0.025, along2))
        hgt[sl] += 0.6 * ss(0.008, 0.003, rv) * (d > 0.012)

    panels(0.72, 1.02, 12, 0.5, [GRAY, DARK], 1)
    panels(1.02, 1.55, 8, 0.5, [GRAY, GRAY, WHITE, WHITE, WHITE, WHITE, WHITE, GRAY], 2)
    panels(1.55, L.CAP_Z, 8, 0.5, [GRAY, WHITE, GRAY, WHITE, WHITE, WHITE, GRAY, WHITE], 3)
    panels(L.CAP_Z + 0.10, 2.80, 12, 0.0, [GRAY * 1.0, GRAY * 0.92], 4)
    panels(2.80, 3.08, 12, 0.5, [GRAY * 0.92, GRAY * 1.0], 5)
    panels(3.08, 3.32, 12, 0.0, [GRAY * 1.0, GRAY * 0.92], 6)
    # cap lip
    lip = (Z >= L.CAP_Z) & (Z < L.CAP_Z + 0.10)
    lip = np.broadcast_to(lip, (H, W))
    alb[lip] = DARK
    # heat shield tiles
    hs = np.where(Z[:, 0] < 0.72)[0]; sl = slice(0, hs[-1] + 1)
    rowi = np.floor(S[sl] / 0.13)
    k = U * 36 + (rowi % 2) * 0.5
    fu = k % 1; fv = (S[sl] / 0.13) % 1
    d = np.minimum(np.minimum(fu, 1 - fu) / 36 * circ[sl], np.minimum(fv, 1 - fv) * 0.13)
    tone = (np.sin(np.floor(k) * 12.9 + rowi * 78.2) * 437.5) % 1
    alb[sl] = (col((0.17, 0.15, 0.14)) * (0.8 + 0.4 * tone[..., None]))
    edge[sl] = d

    def rect(deg, z, hw, hh, r=0.02):
        return rrect(dang(deg) * np.maximum(R, 0.05), Z - z, hw, hh, r)

    def fill(d, c, p=1.0, lift=0.0, seam=False):
        m = ss(0.003, -0.003, d)
        alb[:] = mix(alb, c, m); paint[:] = paint * (1 - m) + p * m
        hgt[:] += lift * m
        if seam: edge[:] = np.minimum(edge, np.abs(d))

    # orange band under the cap and on the lower body
    band = np.abs(Z - 1.06) - 0.035
    fill(np.where(np.abs(A) < 0.6, 1.0, band).astype(F), ORANGE)
    band = np.abs(Z - 2.58) - 0.03
    fill(np.broadcast_to(band, (H, W)), ORANGE)
    # cap chevrons
    for i in range(3):
        deg = i * 120 + 60
        x = dang(deg) * R
        chev = np.maximum(np.abs(x) - (0.13 - (Z - 2.63) * 0.6), np.abs(Z - 2.70) - 0.065)
        fill(chev, ORANGE)

    # access hatches and vents
    for deg, z, hw, hh in [(92, 1.95, 0.18, 0.24), (-92, 1.95, 0.18, 0.24), (140, 1.34, 0.2, 0.12),
                           (-140, 1.34, 0.2, 0.12), (180, 1.98, 0.26, 0.28), (180, 1.34, 0.22, 0.12),
                           (95, 1.34, 0.16, 0.12), (-95, 1.34, 0.16, 0.12)]:
        d = rect(deg, z, hw, hh, 0.03)
        fill(d, GRAY * 0.9, 0.0, 0.5, True)
        x = dang(deg) * R
        inner = rrect(x, Z - z, hw - 0.04, hh - 0.04, 0.01)
        if abs(deg) in (92, 140) or deg == 180 and z < 1.5:
            slot = (np.sin((Z - z) * 2 * np.pi / 0.035) > 0.2).astype(F) * (inner < 0)
            alb[:] = mix(alb, DARK * 0.5, slot); hgt[:] -= slot * 1.2
        else:
            fill(rrect(x, Z - (z - hh + 0.06), 0.05, 0.015, 0.005), DARK, 0, -0.8)
            for sx in (-1, 1):
                for sz in (-1, 1):
                    b = np.hypot(x - sx * (hw - 0.025), Z - z - sz * (hh - 0.025))
                    hgt[:] += 0.8 * ss(0.012, 0.006, b)

    # hazard stripes around the door
    X = A * L.RREF + 0 * Z
    dd = rrect(X, Z - (L.DOOR_Z0 + L.DOOR_Z1) / 2, L.DOOR_HW, (L.DOOR_Z1 - L.DOOR_Z0) / 2, L.DOOR_R)
    stripe = ((np.floor((A * 1.1 + Z) / 0.06) % 2) == 0).astype(F)
    hz = ss(0.003, -0.003, np.abs(dd - 0.11) - 0.03) * (Z < L.CAP_Z - 0.005)
    alb[:] = mix(alb, mix(np.zeros_like(alb) + DARK * 0.8, ORANGE, stripe), hz)
    paint[:] = np.maximum(paint, hz)
    # hatch lower stripe
    fill(rrect(X, Z - 0.98, 0.40, 0.025, 0.01), ORANGE)

    # lettering
    dark_t = np.zeros((H, W), F); light_t = np.zeros((H, W), F); org_t = np.zeros((H, W), F)
    put(dark_t, "07", 0, 1.15, 0.20)
    put(dark_t, "ESCAPE", 0, 1.34, 0.055)
    for sg in (1, -1):
        put(dark_t, "07", sg * 135, 2.02, 0.34)
        put(dark_t, "ESCAPE", sg * 135, 1.72, 0.07)
        put(dark_t, "RESCUE", sg * 68, 1.44, 0.05)
    for deg in L.THRUST_ANGS:
        put(light_t, "HOT", deg if deg < 180 else deg - 360, 1.15, 0.035)
    for deg in (0, 120, -120):
        put(light_t, "NOSTEP", deg, 2.70, 0.05)
    alb[:] = mix(alb, DARK * 0.8, dark_t); alb[:] = mix(alb, WHITE, light_t); alb[:] = mix(alb, ORANGE, org_t)

    # seams
    groove = ss(0.007, 0.002, edge)
    hgt += -1.5 * groove + 0.8 * ss(0.0, 0.015, edge)
    rough = 0.48 + 0.12 * paint
    metal = 0.30 * (1 - paint)
    metal[:hs[-1] + 1] = 0.0; rough[:hs[-1] + 1] = 0.85

    # wear
    chipn = 0.6 * mid + 0.4 * fine
    chips = ss(0.56, 0.60, chipn + 0.25 * ss(0.05, 0.0, edge) - 0.10) * paint
    chips = np.maximum(chips, ss(0.70, 0.73, chipn) * paint * 0.8)
    alb[:] = mix(alb, GRAY * 0.85, chips)
    metal = metal + chips * 0.3; hgt -= chips * 0.4
    grime = ss(0.45, 0.75, big * 0.6 + mid * 0.4) * 0.35 + ss(0.08, 0.0, edge) * 0.25
    alb *= (1 - grime * 0.6)[..., None]
    alb *= (0.93 + 0.14 * fine)[..., None]
    alb *= (1 - 0.6 * groove)[..., None]
    # scorch from the bottom and above thrusters
    scorch = ss(1.15, 0.6, Z + (streak - 0.5) * 0.5 + (big - 0.5) * 0.4)
    for deg in L.THRUST_ANGS:
        x = np.abs(dang(deg) * R)
        scorch = np.maximum(scorch, ss(0.30, 0.05, x + (mid - 0.5) * 0.2) * ss(1.6, 1.0, Z + (streak - 0.5) * 0.5) * (Z > 0.6))
    scorch = np.clip(scorch, 0, 1) * (Z < L.CAP_Z)
    alb[:] = mix(alb, col((0.13, 0.11, 0.10)), scorch * 0.75)
    rough = np.clip(rough + (mid - 0.5) * 0.25 + grime * 0.3 + scorch * 0.3, 0.2, 1)
    metal = metal * (1 - scorch)
    hgt += (fine - 0.5) * 0.25 + (mid - 0.5) * 0.4
    ao = 1 - 0.5 * groove - 0.15 * ss(0.05, 0, edge)
    save("T_DropPod_Hull_A", alb)
    save("T_DropPod_Hull_N", normal_from(hgt, 0.9))
    save("T_DropPod_Hull_ORM", np.stack([ao, rough, metal], -1))


def interior():
    W, H = 2048, 1024
    prof = L.inner_profile(); a = L.arc(prof); tot = a[-1]
    S = ((np.arange(H) + 0.5) / H * tot).astype(F)[:, None]
    U = ((np.arange(W) + 0.5) / W).astype(F)[None, :]
    n, rh = 10, 0.55
    row = np.floor(S / rh); k = U * n + 0.5
    fu = k % 1; fv = (S / rh) % 1
    pw = 6.6 / n
    d = np.minimum(np.minimum(fu, 1 - fu) * pw, np.minimum(fv, 1 - fv) * rh)
    tone = (np.sin(np.floor(k) % n * 12.9 + row * 78.2) * 437.5) % 1
    mid = fbm(H, W, 8, 16, 11); fine = fbm(H, W, 64, 128, 12, 3)
    alb = np.zeros((H, W, 3), F) + col((0.40, 0.41, 0.41))
    alb *= (0.9 + 0.15 * tone)[..., None]
    x = (fu - 0.5) * pw; y = (fv - 0.5) * rh
    ins = rrect(x, y, pw / 2 - 0.06, rh / 2 - 0.06, 0.04)
    pad = (tone > 0.45).astype(F)
    quilt = (np.abs(np.sin((x + y) * 30)) * np.abs(np.sin((x - y) * 30)))
    inm = ss(0.004, -0.004, ins)
    alb = mix(alb, col((0.31, 0.32, 0.33)), inm * pad)
    hgt = ss(0, 0.012, d) * 1.0 + inm * (0.6 + pad * quilt * 1.2) - (1 - pad) * inm * 1.0
    slot = ((np.sin(y * 2 * np.pi / 0.04) > 0.3) & (tone < 0.2) & (np.abs(x) < 0.15) & (np.abs(y) < 0.1)).astype(F)
    alb = mix(alb, DARK * 0.6, slot); hgt -= slot
    b = np.hypot(np.abs(x) - (pw / 2 - 0.03), np.abs(y) - (rh / 2 - 0.03))
    hgt += ss(0.012, 0.006, b)
    g = ss(0.008, 0.002, d)
    alb *= ((1 - 0.6 * g) * (0.9 + 0.15 * mid) * (0.95 + 0.1 * fine))[..., None]
    rough = 0.55 + 0.3 * pad * inm + (mid - 0.5) * 0.2
    save("T_DropPod_Interior_A", alb)
    save("T_DropPod_Interior_N", normal_from(hgt + fine * 0.2, 0.8))
    save("T_DropPod_Interior_ORM", np.stack([1 - 0.5 * g, np.clip(rough, 0, 1), 0.1 * (1 - pad * inm)], -1))


def trim():
    T = 512; N = T * 4
    A = np.zeros((N, N, 3), F); Hh = np.zeros((N, N), F); O = np.zeros((N, N, 3), F)
    y, x = np.mgrid[0:T, 0:T].astype(F) / T
    e = np.minimum(np.minimum(x, 1 - x), np.minimum(y, 1 - y))
    for i, (name, (cx, cy)) in enumerate(L.TILES.items()):
        mid = fbm(T, T, 4, 4, 100 + i); fine = fbm(T, T, 64, 64, 200 + i, 3)
        h = (fine - 0.5) * 0.3; r = np.full((T, T), 0.5, F); m = np.zeros((T, T), F); ao = np.ones((T, T), F)
        def base(c): return np.zeros((T, T, 3), F) + c
        wear = ss(0.58, 0.62, mid * 0.6 + fine * 0.4 + 0.25 * ss(0.08, 0.03, e) - 0.10)
        if name == 'metal':
            br = fbm(T, T, 128, 4, 5, 2)
            a = base(GRAY * 1.1) * (0.85 + 0.3 * br)[..., None]; r[:] = 0.42; m[:] = 0.35; h += br * 0.3
        elif name == 'dark':
            a = mix(base(DARK * 1.15), GRAY, wear * 0.6); r[:] = 0.55; m[:] = 0.2
        elif name == 'white':
            a = mix(base(WHITE), GRAY * 0.8, wear); r[:] = 0.55
        elif name == 'orange':
            a = mix(base(ORANGE), GRAY * 0.8, wear); r[:] = 0.55
        elif name == 'fabric':
            q = np.abs(np.sin(y * np.pi * 5)) ** 0.5
            wv = np.sin(x * 600) * np.sin(y * 600)
            a = base(col((0.27, 0.28, 0.30))) * (0.7 + 0.3 * q + 0.05 * wv)[..., None]
            h = q * 4 + wv * 0.2; r[:] = 0.9; ao = 0.6 + 0.4 * q
        elif name == 'strap':
            wv = np.sin(y * 300 + np.sin(x * 80)) * 0.5 + 0.5
            a = base(col((0.62, 0.33, 0.12))) * (0.8 + 0.25 * wv)[..., None]
            st = ((np.abs(np.abs(x - 0.5) - 0.38) < 0.012) & ((y * 30) % 1 < 0.6)).astype(F)
            a = mix(a, WHITE, st); h = wv * 0.8; r[:] = 0.85
        elif name == 'rubber':
            a = base(col((0.12, 0.12, 0.125))); r[:] = 0.8; h = fine * 0.6
        elif name == 'hazard':
            st = (((x + y) * 5) % 1 < 0.5).astype(F)
            a = mix(mix(base(DARK * 0.8), ORANGE, st), GRAY * 0.8, wear); r[:] = 0.55
        elif name == 'floor':
            gx, gy = (x * 16) % 1 - 0.5, (y * 16) % 1 - 0.5
            sg = np.where((np.floor(x * 16) + np.floor(y * 16)) % 2 == 0, 1, -1)
            u = (gx + sg * gy) * 0.707; v = (gx - sg * gy) * 0.707
            t = ss(0.0, -0.05, rrect(u, v, 0.35, 0.08, 0.08))
            a = base(DARK * 1.3) * (1 + 0.5 * t)[..., None]; h = t * 2; r[:] = 0.6 - 0.15 * t; m[:] = 0.3
        elif name == 'vent':
            sl = ss(0.2, 0.5, np.sin(y * np.pi * 2 * 10)) * (e > 0.1)
            a = mix(base(GRAY * 0.9), DARK * 0.4, sl); h = -sl * 2; ao = 1 - 0.6 * sl; m[:] = 0.2
        elif name == 'nozzle':
            # heat tint along v
            tint = mix(base(col((0.30, 0.27, 0.30))), col((0.42, 0.32, 0.22)), ss(0.3, 0.6, y))
            tint = mix(tint, col((0.22, 0.24, 0.34)), ss(0.55, 0.8, y))
            a = mix(tint, col((0.10, 0.09, 0.09)), ss(0.75, 1.0, y) * 0.8 + 0.2 * mid)
            ribs = np.sin(x * np.pi * 2 * 24) * 0.5 + 0.5
            a *= (0.8 + 0.25 * ribs)[..., None]; h = ribs * 1.5; r[:] = 0.5; m[:] = 0.35
        elif name == 'inner':
            a = base(col((0.50, 0.51, 0.51))); r[:] = 0.55; m[:] = 0.05
            a = mix(a, GRAY * 0.8, wear * 0.5)
        elif name == 'buttons':
            a = base(DARK); r[:] = 0.5
            gx, gy = (x * 6) % 1 - 0.5, (y * 6) % 1 - 0.5
            idn = (np.floor(x * 6) * 7 + np.floor(y * 6) * 13) % 5
            b = ss(0.02, -0.02, rrect(gx, gy, 0.3, 0.25, 0.08))
            pal = np.array([(0.6, 0.6, 0.58), (0.35, 0.36, 0.37), (0.78, 0.4, 0.12), (0.6, 0.15, 0.1), (0.35, 0.36, 0.37)], F)
            a = mix(a, pal[idn.astype(int)], b); h = b * 2
        else:
            key, bg, fg = {'supplies': ('SUPPLIES', WHITE, DARK * 0.8), 'eject': ('EJECT', ORANGE, DARK * 0.6),
                           'o2': ('O2', col((0.25, 0.40, 0.55)), WHITE)}[name]
            a = base(bg); t = np.zeros((T, T), F)
            if name == 'o2':
                stamp(t, key, T / 2, T / 2, 200)
            else:
                mm = label(key); w = 400; stamp(t, key, T / 2, T / 2, 150, w)
                st = ((((x + y) * 6) % 1 < 0.5) & (np.abs(y - 0.5) > 0.28)).astype(F)
                t = np.maximum(t, st)
            a = mix(mix(a, fg, t), GRAY * 0.8, wear * 0.6); r[:] = 0.55
        a = a * ((0.9 + 0.2 * mid) * (0.95 + 0.1 * fine))[..., None]
        sl = (slice(cy * T, cy * T + T), slice(cx * T, cx * T + T))
        A[sl] = a; Hh[sl] = h; O[sl] = np.stack([ao, np.clip(r + (mid - 0.5) * 0.2, 0, 1), m], -1)
    save("T_DropPod_Trim_A", A); save("T_DropPod_Trim_N", normal_from(Hh, 1.0)); save("T_DropPod_Trim_ORM", O)


def glow():
    T = 512; G = np.zeros((1024, 1024, 3), F)
    y, x = np.mgrid[0:T, 0:T].astype(F) / T
    rng = np.random.default_rng(3)
    def screen(c, title):
        g = np.zeros((T, T, 3), F) + c * 0.06
        g += c * 0.06 * (((x * 16) % 1 < 0.05) | ((y * 16) % 1 < 0.05))[..., None]
        e = np.minimum(np.minimum(x, 1 - x), np.minimum(y, 1 - y))
        g[(e > 0.03) & (e < 0.04)] = c * 0.7
        t = np.zeros((T, T), F); stamp(t, title, 130, 440, 44); g += t[..., None] * c
        g[405:409, 40:470] = c * 0.6
        return g
    cy_ = col((0.3, 0.85, 1.0)); gr = col((0.4, 1.0, 0.55)); am = col((1.0, 0.6, 0.2))
    g = screen(cy_, 'NAV')
    rr = np.hypot(x - 0.5, y - 0.42)
    for k in (0.1, 0.2, 0.3): g[np.abs(rr - k) < 0.005] = cy_ * 0.8
    g[((np.abs(x - 0.5) < 0.004) | (np.abs(y - 0.42) < 0.004)) & (rr < 0.3)] = cy_ * 0.5
    ang = np.arctan2(y - 0.42, x - 0.5)
    g += (cy_ * 0.5) * (np.clip(1 - ((ang - 0.8) % 6.283) / 1.2, 0, 1) * (rr < 0.3))[..., None]
    g[np.hypot(x - 0.62, y - 0.55) < 0.015] = am
    G[0:T, 0:T] = g
    g = screen(gr, 'LIFE')
    for i, v in enumerate((0.8, 0.65, 0.9, 0.5)):
        y0 = 330 - i * 50
        g[y0:y0 + 26, 50:460] = gr * 0.15; g[y0:y0 + 26, 50:50 + int(410 * v)] = gr * 0.8
    xs = np.arange(50, 460); wv = 100 + 25 * np.sin(xs * 0.05) * np.sin(xs * 0.013) + 30 * ((xs % 120) < 6)
    for xx, w in zip(xs, wv): g[int(w) - 3:int(w) + 3, xx] = gr
    G[0:T, T:] = g
    g = screen(am, 'PWR')
    for i in range(10):
        hgt = int(rng.uniform(60, 200)); g[50:50 + hgt, 50 + i * 42:80 + i * 42] = am * 0.75
    t = np.zeros((T, T), F); stamp(t, 'WARN', 256, 330, 60)
    g[285:375, 120:392] = col((0.5, 0.08, 0.04)); g += t[..., None] * col((1, 0.8, 0.6))
    G[T:, 0:T] = g
    scan = (0.85 + 0.15 * np.sin(np.arange(1024) * 1.6))[:, None, None]
    G *= scan
    for k, c in {'lamp': (1, 0.95, 0.85), 'amber': (1, 0.55, 0.15), 'red': (1, 0.12, 0.06), 'cyan': (0.3, 0.8, 1)}.items():
        i, j = L.LIGHTS[k]; G[T + j * 256:T + j * 256 + 256, T + i * 256:T + i * 256 + 256] = c
    save("T_DropPod_Glow_E", G)


def smoke():
    N = 512
    a = fbm(N, N, 4, 4, 50, 6); b = fbm(N, N, 6, 3, 60, 6); c = fbm(N, N, 8, 8, 70, 4)
    def norm(v): return np.clip((v - v.mean()) / (v.std() * 4) + 0.5, 0, 1)
    save("T_DropPod_Smoke_M", np.stack([norm(a), norm(b), norm(c)], -1))


try:
    os.makedirs(L.TEX, exist_ok=True)
    which = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for f in (hull, interior, trim, glow, smoke):
        if not which or f.__name__ in which: f()
except Exception:
    import traceback; L.log_failure("Drop pod texture generation failed", "make_textures.py", traceback.format_exc())
