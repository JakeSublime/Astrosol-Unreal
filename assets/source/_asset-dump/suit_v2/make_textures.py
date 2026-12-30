"""Small shared texture set for the v2 suit. Arrays are bottom-up."""
import os, sys
import numpy as np
import bpy
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import suit_common as C
F = np.float32


def load(path):
    img = bpy.data.images.load(path); w, h = img.size
    px = np.empty(w * h * 4, F); img.pixels.foreach_get(px); bpy.data.images.remove(img)
    return px.reshape(h, w, 4)[..., :3]


def save(name, arr):
    arr = np.asarray(arr, F)
    if arr.ndim == 2: arr = np.repeat(arr[..., None], 3, 2)
    h, w, _ = arr.shape
    buf = np.ones((h, w, 4), F); buf[..., :3] = np.clip(arr, 0, 1)
    img = bpy.data.images.new(name, w, h, alpha=False); img.pixels.foreach_set(buf.ravel())
    img.filepath_raw = os.path.join(C.TEX, name + ".png"); img.file_format = "PNG"; img.save(); bpy.data.images.remove(img)


def noise(n, cy, cx, seed):
    g = np.random.default_rng(seed).random((cy, cx)).astype(F)
    y = np.arange(n, dtype=F) * cy / n; x = np.arange(n, dtype=F) * cx / n
    y0 = y.astype(int); x0 = x.astype(int); fy = y - y0; fx = x - x0
    fy = (fy * fy * (3 - 2 * fy))[:, None]; fx = (fx * fx * (3 - 2 * fx))[None]
    y1 = (y0 + 1) % cy; x1 = (x0 + 1) % cx
    return (g[y0][:, x0] * (1 - fx) + g[y0][:, x1] * fx) * (1 - fy) + (g[y1][:, x0] * (1 - fx) + g[y1][:, x1] * fx) * fy


def fbm(n, cy, cx, seed, o=5):
    out = np.zeros((n, n), F); a = 1; t = 0
    for i in range(o):
        if max(cy, cx) > n // 2: break
        out += a * noise(n, cy, cx, seed + i * 13); t += a; a *= .5; cy *= 2; cx *= 2
    return out / t


def ss(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)


def nrm(h, s):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * s; dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * s
    n = np.stack([-dx, -dy, np.ones_like(h)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * .5 + .5


def col(c): return np.array(c, F)
def mix(a, b, t): return a * (1 - t[..., None]) + b * t[..., None]
def rrect(x, y, hw, hh, r):
    qx = np.abs(x) - (hw - r); qy = np.abs(y) - (hh - r)
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r


LAB = load(os.path.join(C.WORK, "labels.png"))[..., 0]
NAMES = ["07", "EXO", "O2", "H2", "PWR", "GROX", "EVA-07", "LOCK"]


def stamp(dst, name, cx, cy, h, maxw=None):
    i = NAMES.index(name); r, c = 1 - i // 4, i % 4
    m = LAB[r * 256:r * 256 + 256, c * 512:c * 512 + 512]
    ys, xs = np.where(m > .3); m = m[ys.min():ys.max() + 1, xs.min():xs.max() + 1]
    w = h * m.shape[1] / m.shape[0]
    if maxw and w > maxw: h *= maxw / w; w = maxw
    h, w = int(h), int(w); acc = np.zeros((h, w), F)
    for o in (.25, .75):
        yy = ((np.arange(h) + o) * m.shape[0] / h).astype(int); xx = ((np.arange(w) + o) * m.shape[1] / w).astype(int)
        acc += m[yy][:, xx] / 2
    y0, x0 = int(cy - h / 2), int(cx - w / 2)
    dst[y0:y0 + h, x0:x0 + w] = np.maximum(dst[y0:y0 + h, x0:x0 + w], acc)


def fabric():
    N = 1024; y, x = np.mgrid[0:N, 0:N].astype(F) / N
    warp = fbm(N, 4, 4, 1)
    # soft horizontal creases
    cr = fbm(N, 10, 3, 2, 4)
    ridge = 1 - np.abs(cr - .5) * 2
    folds = ss(.6, 1.0, ridge) * ss(.35, .65, warp)
    folds2 = ss(.7, 1, 1 - np.abs(fbm(N, 6, 6, 3, 3) - .5) * 2) * .5
    k = 128
    weave = np.sin(x * np.pi * 2 * k) * np.sin(y * np.pi * 2 * k)
    rip = (((x * 32) % 1 < .06) | ((y * 32) % 1 < .06)).astype(F)
    grime = fbm(N, 6, 6, 4)
    h = folds * 3 + folds2 * 2 + (fbm(N, 16, 16, 5, 3) - .5) * 3 + weave * .35 + rip * .4
    a = .93 + .07 * (grime - .5) * 2 - .10 * (1 - ss(-2, 4, h)) * .5 + weave * .015 - rip * .02
    a -= .05 * ss(.55, .75, grime)
    save("T_SuitV2_Fabric_A", a)
    save("T_SuitV2_Fabric_N", nrm(h, .8))
    r = np.clip(.82 + (grime - .5) * .2, 0, 1)[::2, ::2]
    ao = np.clip(.8 + .2 * ss(-3, 3, h), 0, 1)[::2, ::2]
    save("T_SuitV2_Fabric_ORM", np.stack([ao, r, r * 0], -1))


def shell():
    N = 512; y, x = np.mgrid[0:N, 0:N].astype(F) / N
    mid = fbm(N, 4, 4, 11); fine = fbm(N, 64, 64, 12, 3)
    rng = np.random.default_rng(3); sc = np.zeros((N, N), F)
    for _ in range(40):
        px, py = rng.uniform(0, N, 2); an = rng.uniform(0, 6.28); L = rng.uniform(10, 60)
        t = np.arange(L); sc[((py + np.sin(an) * t) % N).astype(int), ((px + np.cos(an) * t) % N).astype(int)] = rng.uniform(.3, 1)
    a = .95 - .06 * ss(.5, .7, mid) - .03 * fine - .08 * sc
    save("T_SuitV2_Shell_A", a)
    save("T_SuitV2_Shell_N", nrm(fine * .6 - sc * .8 + mid * 2, .6))
    r = np.clip(.42 + (mid - .5) * .3 + sc * .2, 0, 1)
    save("T_SuitV2_Shell_ORM", np.stack([r * 0 + 1, r, r * 0], -1))


def trim():
    T = 256; N = 1024
    A = np.zeros((N, N, 3), F); H = np.zeros((N, N), F); O = np.zeros((N, N, 3), F); E = np.zeros((N // 2, N // 2), F)
    y, x = (np.mgrid[0:T, 0:T].astype(F) + .5) / T
    cx_, cy_ = x - .5, y - .5; rr = np.hypot(cx_, cy_); an = np.arctan2(cy_, cx_)
    e = np.minimum(np.minimum(x, 1 - x), np.minimum(y, 1 - y))
    W = col((.80, .79, .75)); D = col((.16, .165, .175)); G = col((.55, .56, .58)); OR = col((.85, .42, .10))
    for i, (n, (ix, iy)) in enumerate(C.TILES.items()):
        mid = fbm(T, 4, 4, 100 + i); fine = fbm(T, 32, 32, 200 + i, 3)
        base = lambda c: np.zeros((T, T, 3), F) + c
        h = fine * .3; r = np.full((T, T), .5, F); m = np.zeros((T, T), F); em = np.zeros((T, T), F)
        wear = ss(.6, .64, mid * .6 + fine * .4 - .08)
        if n == 'metal':
            br = fbm(T, 64, 4, 5, 2); a = base(G) * (.85 + .3 * br)[..., None]; r[:] = .38; m[:] = .5; h = br * .4
        elif n == 'dark':
            a = mix(base(D * 1.3), G * .7, wear * .5); r[:] = .5; m[:] = .25
        elif n == 'rubber':
            a = base(D * .8) * (.9 + .2 * fine)[..., None]; r[:] = .75; h = fine
        elif n == 'rib':
            q = np.abs(np.sin(y * np.pi * 10)); a = base(D * 1.2) * (.55 + .6 * q)[..., None]; h = q * 5; r[:] = .7
        elif n == 'strap':
            wv = np.sin(y * 400) * .5 + .5; st = ((np.abs(np.abs(cx_) - .36) < .015) & ((y * 16) % 1 < .6)).astype(F)
            a = mix(base(col((.22, .23, .25))) * (.8 + .3 * wv)[..., None], G, st); h = wv; r[:] = .85
        elif n == 'vent':
            sl = ss(.1, .5, np.sin(y * np.pi * 16)) * (e > .12); a = mix(base(D * 1.6), D * .3, sl); h = -sl * 3; m[:] = .2
        elif n == 'port':
            a = base(G * .8); h = np.zeros((T, T), F); m[:] = .4
            for rad, c, hh in ((.46, D, 1), (.40, G, 3), (.30, D * .6, 0), (.22, G * .9, 2), (.10, D * .5, 0)):
                k = ss(.01, -.01, rr - rad); a = mix(a, c, k); h = h * (1 - k) + hh * k
            for j in range(6):
                b = np.hypot(cx_ - .35 * np.cos(j * 1.047), cy_ - .35 * np.sin(j * 1.047)); k = ss(.03, .02, b)
                a = mix(a, D, k); h -= k
            k = ((np.abs(rr - .26) < .02) & (np.abs(an) < .5)).astype(F); a = mix(a, OR, k)
        elif n == 'gauge':
            a = base(D); k = ss(.01, -.01, rr - .40); a = mix(a, W, k)
            tick = ((np.abs(rr - .34) < .03) & ((an * 4) % 1 < .25)).astype(F); a = mix(a, D, tick)
            red = ((np.abs(rr - .34) < .03) & (an > -.6) & (an < .3)).astype(F); a = mix(a, col((.8, .1, .05)), red)
            nd = (rrect(cx_ * .7 + cy_ * .7 - .12, -cx_ * .7 + cy_ * .7, .16, .012, .01) < 0).astype(F); a = mix(a, D, nd)
            r[:] = .3; h = k
        elif n == 'screen':
            g = col((.3, 1, .5)); a = base(col((.02, .05, .04)))
            t = np.zeros((T, T), F); stamp(t, "O2", 60, 210, 34)
            xs = np.arange(T) / T; ph = (xs * 2) % 1
            wv = .5 + .25 * np.exp(-((ph - .5) / .03) ** 2) - .12 * np.exp(-((ph - .56) / .03) ** 2) + .05 * np.exp(-((ph - .3) / .06) ** 2)
            t = np.maximum(t, ((np.abs(y - wv[None]) < .015) & (e > .08)).astype(F))
            for j, v in enumerate((.7, .5)): t[30 + j * 26:44 + j * 26, 30:30 + int(190 * v)] = .8
            t[200:222, 130:225] = .5
            a = mix(a, g, t); em = t; r[:] = .2
        elif n == 'buttons':
            a = base(D); gx, gy = (x * 4) % 1 - .5, (y * 3) % 1 - .5
            idn = ((np.floor(x * 4) * 3 + np.floor(y * 3) * 5) % 4).astype(int)
            b = ss(.03, -.03, rrect(gx, gy, .32, .28, .08))
            pal = np.array([(.7, .7, .68), (.4, .41, .42), (.85, .42, .1), (.7, .15, .1)], F)
            a = mix(a, pal[idn], b); h = b * 2
        elif n in ('l07', 'lexo'):
            a = base(W); t = np.zeros((T, T), F)
            if n == 'l07': stamp(t, "07", 128, 128, 150, 190); a = mix(a, col((.75, .2, .08)), t)
            else:
                stamp(t, "EXO", 128, 165, 70, 200); stamp(t, "EVA-07", 128, 80, 40, 200); a = mix(a, D, t)
            a = mix(a, G, wear * .4)
        elif n == 'lights':
            a = np.zeros((T, T, 3), F)
            for k, c in {'cyan': (.3, .8, 1), 'green': (.3, 1, .45), 'amber': (1, .55, .15), 'red': (1, .12, .08)}.items():
                p, q = C.LIGHTS[k]; a[q * 128:q * 128 + 128, p * 128:p * 128 + 128] = c
            em[:] = 1; r[:] = .3
        elif n == 'hazard':
            st = (((x + y) * 4) % 1 < .5).astype(F); a = mix(mix(base(D), OR, st), G, wear * .5)
        elif n == 'tread':
            q = ss(.3, .6, np.abs(((y * 8 + np.abs(cx_) * 3) % 1) - .5) * 2); a = base(D) * (.6 + .6 * q)[..., None]; h = q * 3; r[:] = .85
        elif n == 'patch':
            a = base(D); k = ss(.01, -.01, rr - .44); a = mix(a, col((.12, .2, .38)), k)
            a = mix(a, W, (np.abs(rr - .41) < .02).astype(F))
            a = mix(a, col((.75, .62, .45)), ss(.01, -.01, np.hypot(cx_ + .05, cy_ + .02) - .16))
            el = np.hypot(cx_ + .05, (cy_ + .02 - cx_ * .4) * 3.5); a = mix(a, W, (np.abs(el - .28) < .025).astype(F))
            a = mix(a, OR, ss(.01, -.01, np.hypot(cx_ - .2, cy_ - .2) - .05)); r[:] = .8; h = k + fine
        if n not in ('lights', 'screen'):
            a = a * (.93 + .14 * mid)[..., None]; r = r + (mid - .5) * .15
        sl = (slice(iy * T, iy * T + T), slice(ix * T, ix * T + T))
        A[sl] = a; H[sl] = h; O[sl] = np.stack([np.ones_like(r), np.clip(r, 0, 1), m], -1)
        E[iy * 128:iy * 128 + 128, ix * 128:ix * 128 + 128] = em.reshape(128, 2, 128, 2).mean((1, 3))
    # Emissive rides in the red channel of the trim ORM.
    O[..., 0] = np.repeat(np.repeat(E, 2, 0), 2, 1)
    save("T_SuitV2_Trim_A", A); save("T_SuitV2_Trim_N", nrm(H, .8)); save("T_SuitV2_Trim_ORM", O)


try:
    fabric(); shell(); trim(); print("TEX done")
except Exception:
    import traceback; C.log_failure("Suit v2 texture generation failed", "make_textures.py", traceback.format_exc())
