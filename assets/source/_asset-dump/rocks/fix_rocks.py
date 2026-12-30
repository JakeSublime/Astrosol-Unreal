"""Turn inside-out rock meshes outward and lift rock albedo so the flashlight shows on it."""
import glob, os, struct, sys, traceback
import numpy as np

HERE = r"L:\GitHub Projects\Astrosol Unreal Main\temp\_asset-dump\rocks"
sys.path.insert(0, HERE)
import inspect_glb as g
import make_moon_rocks as mk

BACKUP = os.path.join(HERE, "backup_pre_fix")
# Mean linear albedo. The old value was 0.006 and regolith is about 0.245.
TARGET = float(sys.argv[sys.argv.index("--") + 1]) if "--" in sys.argv else 0.05
OUT_TEX = sys.argv[sys.argv.index("--") + 2] if "--" in sys.argv and len(sys.argv) > sys.argv.index("--") + 2 else mk.TEX_DIR


def to_linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def to_srgb(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def fix_meshes():
    for src in sorted(glob.glob(os.path.join(BACKUP, "meshes", "*.glb"))):
        js, buf = g.read_glb(src)
        pr = js["meshes"][0]["primitives"][0]
        pos = g.acc(js, buf, pr["attributes"]["POSITION"]).astype(np.float64)
        nrm = g.acc(js, buf, pr["attributes"]["NORMAL"])
        tri = g.acc(js, buf, pr["indices"]).reshape(-1, 3)
        a, b, c = pos[tri[:, 0]], pos[tri[:, 1]], pos[tri[:, 2]]
        vol = np.einsum("ij,ij->i", a, np.cross(b, c)).sum() / 6
        if vol >= 0:
            continue
        tri[:] = tri[:, [0, 2, 1]]
        nrm[:] = -nrm
        data = open(src, "rb").read()
        jl = struct.unpack_from("<I", data, 12)[0]
        head = 20 + jl + 8
        with open(os.path.join(mk.MESH_DIR, os.path.basename(src)), "wb") as f:
            f.write(data[:head] + bytes(buf) + data[head + len(buf):])
        print("FLIPPED", os.path.basename(src), vol, flush=True)


def lift_textures():
    os.makedirs(OUT_TEX, exist_ok=True)
    rng = np.random.default_rng(7)
    for name, ref in (("basalt", "moon_rock_albedo_volcanic.jpg"), ("breccia", "moon_rock_albedo_volcanic_breccia.jpg")):
        rgb = mk.flatten_lighting(mk.resize_rgb(mk.load_image_rgb(os.path.join(mk.REF, ref)), mk.TEX_SIZE))
        rgb = rgb * 0.84 + rgb.mean(axis=2, keepdims=True) * 0.16
        lin = to_linear(rgb.astype(np.float64))
        lum = lin @ np.array([0.2126, 0.7152, 0.0722])
        # Compress contrast a little and keep a floor so pits are not pure black.
        rel = np.maximum(lum, 1e-4) / lum.mean()
        shaped = 0.35 + 0.65 * np.power(rel, 0.85)
        shaped /= shaped.mean()
        new_lum = shaped * TARGET
        knee = TARGET * 2.5
        new_lum = np.where(new_lum > knee, knee + (new_lum - knee) * 0.3, new_lum)
        chroma = lin / np.maximum(lum, 1e-4)[:, :, None]
        chroma = np.clip(chroma, 0.7, 1.3)
        out = to_srgb(chroma * new_lum[:, :, None])
        out = np.clip(np.round(out * 255 + rng.uniform(-0.5, 0.5, out.shape)) / 255, 0, 1)
        mk.save_rgb(out, os.path.join(OUT_TEX, "T_MoonRock_{}_A.png".format(name)))
        print("ALBEDO", name, "srgb", out.mean(), "lin", new_lum.mean(), np.percentile(out.mean(2), [2, 50, 98]), flush=True)


try:
    if OUT_TEX == mk.TEX_DIR:
        raise RuntimeError("Superseded by clean_boulders.py and the seamless textures; writing here would undo them")
        fix_meshes()
    lift_textures()
except Exception:
    mk.log_failure("Moon rock fix failed", "fix_rocks", traceback.format_exc())
    sys.exit(1)
