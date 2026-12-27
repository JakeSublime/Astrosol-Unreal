"""Turn even rock and ore faces into wrapping world textures.

Broad light is flattened first, then the picture is scaled to 1024, then the
seam is closed the same way as the existing basalt and regolith faces. The
grain stays fine and even so neighboring placements read as one surface.
"""
import os

import bpy
import numpy as np

ROOT = r"L:\GitHub Projects\Astrosol Unreal Main"
REF = os.path.join(ROOT, "assets", "art", "_raw", "imagine", "materials")
OUT = os.path.join(ROOT, "assets", "art", "voxels")
PREVIEW = os.path.join(ROOT, "temp", "_asset-dump", "voxels", "seamless_preview")
SIZE = 1024
LOG = os.path.join(ROOT, "temp", "game.log")

FACES = (
    ("breccia", "ref_breccia_flow.jpg", 0.92, 3.4),
    ("dark_basalt", "ref_dark_basalt_flow.jpg", 0.90, 3.2),
    ("norite", "ref_norite_flow.jpg", 0.88, 3.4),
    ("pyroxenite", "ref_pyroxenite_flow.jpg", 0.86, 3.4),
    ("hot_peridotite", "ref_hot_peridotite_flow.jpg", 0.78, 3.6),
    ("troilite", "ref_troilite_flow.jpg", 0.80, 3.4),
    ("chromite", "ref_chromite_flow.jpg", 0.74, 3.6),
    ("thorite", "ref_thorite_flow.jpg", 0.82, 3.4),
    ("merrillite", "ref_merrillite_flow.jpg", 0.84, 3.4),
    ("olivine", "ref_olivine_flow.jpg", 0.72, 3.6),
    ("wolframite", "ref_wolframite_flow.jpg", 0.70, 3.6),
    ("graphite", "ref_graphite_flow.jpg", 0.62, 3.0),
    ("gabbro", "ref_gabbro_flow.jpg", 0.84, 3.4),
    ("peridotite", "ref_peridotite_flow.jpg", 0.82, 3.4),
    ("ice", "ref_ice_flow.jpg", 0.22, 2.4),
    ("native_iron", "ref_native_iron_flow.jpg", 0.78, 3.4),
    ("native_copper", "ref_native_copper_flow.jpg", 0.76, 3.4),
    ("native_gold", "ref_native_gold_flow.jpg", 0.74, 3.4),
    ("anorthite", "ref_anorthite_flow.jpg", 0.84, 3.4),
    ("zircon", "ref_zircon_flow.jpg", 0.80, 3.4),
    ("ilmenite", "ref_ilmenite_flow.jpg", 0.72, 3.4),
    ("cristobalite", "ref_cristobalite_flow.jpg", 0.70, 2.8),
    ("taenite", "ref_taenite_flow.jpg", 0.76, 3.4),
    ("diamond", "ref_diamond_flow.jpg", 0.16, 3.2),
)


def say(msg):
    print(msg, flush=True)


def log_failure(record_name, where, why):
    os.makedirs(os.path.dirname(LOG), exist_ok=True)
    with open(LOG, "a", encoding="utf-8") as handle:
        handle.write("seamless face | {} | where={} | why={}\n".format(record_name, where, why))


def load_rgb(path):
    image = bpy.data.images.load(path, check_existing=False)
    width, height = image.size
    pixels = np.array(image.pixels[:], dtype=np.float32).reshape(height, width, image.channels)
    rgb = pixels[:, :, :3].copy()
    bpy.data.images.remove(image)
    return rgb


def save_rgb(path, rgb):
    height, width = rgb.shape[:2]
    image = bpy.data.images.new(os.path.basename(path), width=width, height=height, alpha=False)
    rgba = np.ones((height, width, 4), dtype=np.float32)
    rgba[:, :, :3] = np.clip(rgb, 0.0, 1.0)
    image.pixels = rgba.reshape(-1)
    image.filepath_raw = path
    image.file_format = "PNG"
    image.save()
    bpy.data.images.remove(image)


def center_square(rgb):
    height, width = rgb.shape[:2]
    side = min(height, width)
    y0 = (height - side) // 2
    x0 = (width - side) // 2
    return rgb[y0:y0 + side, x0:x0 + side]


def resize(rgb, size):
    """Scale with a box average when shrinking, so lighting flatten does not invent blotches."""
    height, width = rgb.shape[:2]
    if height == size and width == size:
        return rgb
    if size < height or size < width:
        y_idx = np.minimum((np.arange(height) * size) // height, size - 1)
        x_idx = np.minimum((np.arange(width) * size) // width, size - 1)
        out = np.zeros((size, size, rgb.shape[2]), dtype=np.float32)
        counts = np.zeros((size, size, 1), dtype=np.float32)
        np.add.at(out, (y_idx[:, None], x_idx[None, :]), rgb)
        np.add.at(counts, (y_idx[:, None], x_idx[None, :]), 1.0)
        return out / np.maximum(counts, 1.0)
    ys = np.linspace(0, height - 1, size, dtype=np.float32)
    xs = np.linspace(0, width - 1, size, dtype=np.float32)
    y0 = np.floor(ys).astype(np.int32)
    x0 = np.floor(xs).astype(np.int32)
    y1 = np.minimum(y0 + 1, height - 1)
    x1 = np.minimum(x0 + 1, width - 1)
    wy = (ys - y0)[:, None, None]
    wx = (xs - x0)[None, :, None]
    top = rgb[y0][:, x0] * (1.0 - wx) + rgb[y0][:, x1] * wx
    bot = rgb[y1][:, x0] * (1.0 - wx) + rgb[y1][:, x1] * wx
    return top * (1.0 - wy) + bot * wy


def flatten_light(rgb):
    """Remove a broad shadow so a repeated tile does not show a dark square."""
    tiled = np.tile(rgb, (3, 3, 1))
    low = resize(resize(tiled, 96), tiled.shape[0])
    height, width = rgb.shape[:2]
    low = low[height:height * 2, width:width * 2]
    mean = rgb.mean(axis=(0, 1), keepdims=True)
    return np.clip(rgb - low + mean, 0.0, 1.0)


def make_seamless(rgb, band=56):
    """Close the wrap with a narrow seam. A wide cover paints blotches that stamp as a grid."""
    height, width = rgb.shape[:2]
    rolled = np.roll(np.roll(rgb, height // 2, axis=0), width // 2, axis=1)
    ys = np.abs(np.arange(height) - height // 2)[:, None]
    xs = np.abs(np.arange(width) - width // 2)[None, :]
    ax = np.clip(1.0 - xs / float(band), 0.0, 1.0)
    ay = np.clip(1.0 - ys / float(band), 0.0, 1.0)
    ax = ax * ax * (3.0 - 2.0 * ax)
    ay = ay * ay * (3.0 - 2.0 * ay)
    cover = np.maximum(ax, ay)[..., None]
    return rolled * (1.0 - cover) + rgb * cover


def equalize_edges(rgb, margin):
    """Pull opposite edges together so the join is the same texel family."""
    out = rgb.copy()
    height, width = out.shape[:2]
    for i in range(margin):
        t = 0.5 * (1.0 - i / float(margin)) ** 2
        left = out[:, i].copy()
        right = out[:, width - 1 - i].copy()
        out[:, i] = left * (1.0 - t) + right * t
        out[:, width - 1 - i] = right * (1.0 - t) + left * t
    for i in range(margin):
        t = 0.5 * (1.0 - i / float(margin)) ** 2
        top = out[i, :].copy()
        bottom = out[height - 1 - i, :].copy()
        out[i, :] = top * (1.0 - t) + bottom * t
        out[height - 1 - i, :] = bottom * (1.0 - t) + top * t
    return out


def height_from(rgb):
    return rgb[:, :, 0] * 0.2126 + rgb[:, :, 1] * 0.7152 + rgb[:, :, 2] * 0.0722


def normal_from(rgb, strength):
    height = height_from(rgb)
    dx = np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)
    dy = np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)
    nx = -dx * strength
    ny = dy * strength
    nz = np.ones_like(height)
    length = np.sqrt(nx * nx + ny * ny + nz * nz)
    normal = np.stack(((-nx / length) * 0.5 + 0.5, (ny / length) * 0.5 + 0.5, (nz / length) * 0.5 + 0.5), axis=2)
    return normal


def roughness_from(rgb, base):
    lum = height_from(rgb)
    rough = np.clip(base + (0.5 - lum) * 0.10, 0.35, 0.98)
    return np.stack((rough, rough, rough), axis=2)


def tile_preview(rgb, tiles=3):
    return np.tile(rgb, (tiles, tiles, 1))


def seam_report(rgb):
    inside_h = np.percentile(np.abs(rgb[:, 1:] - rgb[:, :-1]).sum(axis=2), 95)
    inside_v = np.percentile(np.abs(rgb[1:, :] - rgb[:-1, :]).sum(axis=2), 95)
    seam_h = np.percentile(np.abs(rgb[:, 0] - rgb[:, -1]).sum(axis=1), 95)
    seam_v = np.percentile(np.abs(rgb[0, :] - rgb[-1, :]).sum(axis=1), 95)
    inside = max(float(inside_h), float(inside_v))
    edge = max(float(seam_h), float(seam_v))
    return edge, inside


def blotch_report(rgb):
    """A repeating tile shows up as large cloudy patches. Fine grain stays quiet."""
    low = resize(resize(rgb, 16), rgb.shape[0])
    return float(np.std(low))


def process_face(name, filename, rough_base, normal_strength):
    src = os.path.join(REF, filename)
    if not os.path.isfile(src):
        log_failure("missing imagine face", name, src)
        say("missing %s" % src)
        return False
    source = flatten_light(resize(center_square(load_rgb(src)), SIZE))
    rgb = equalize_edges(make_seamless(source), 8)
    rgb = flatten_light(rgb)
    rgb = np.clip(rgb, 0.0, 1.0)
    folder = os.path.join(OUT, name)
    os.makedirs(folder, exist_ok=True)
    os.makedirs(PREVIEW, exist_ok=True)
    save_rgb(os.path.join(folder, name + ".png"), rgb)
    save_rgb(os.path.join(folder, name + "_normal.png"), normal_from(rgb, normal_strength))
    save_rgb(os.path.join(folder, name + "_roughness.png"), roughness_from(rgb, rough_base))
    save_rgb(os.path.join(PREVIEW, name + "_tile3.png"), tile_preview(rgb))
    edge, inside = seam_report(rgb)
    blotch = blotch_report(rgb)
    source_blotch = blotch_report(source)
    say("wrote %s edge=%.4f inside_p95=%.4f blotch=%.4f source_blotch=%.4f" % (
        name, edge, inside, blotch, source_blotch
    ))
    if edge > inside * 1.25:
        log_failure("seam still visible", name, "edge=%.4f inside_p95=%.4f" % (edge, inside))
        return False
    if blotch > max(0.045, source_blotch * 1.35):
        log_failure("tile blotch would stamp a grid", name, "blotch=%.4f source_blotch=%.4f" % (blotch, source_blotch))
        return False
    return True


def main():
    only = os.environ.get("ASTROSOL_FACES", "").strip()
    wanted = set(part.strip() for part in only.split(",") if part.strip())
    ok = True
    for name, filename, rough_base, normal_strength in FACES:
        if wanted and name not in wanted:
            continue
        if not process_face(name, filename, rough_base, normal_strength):
            ok = False
    say("seamless faces done" if ok else "seamless faces had failures")


if __name__ == "__main__":
    main()
