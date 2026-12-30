"""Make basalt and breccia rock maps tile, using one shared min-error seam."""
import os
import sys
import traceback
from datetime import datetime

import bpy
import numpy as np

PROJECT = r"L:\GitHub Projects\Astrosol Unreal Main"
BACKUP = os.path.join(PROJECT, "temp", "_asset-dump", "rocks", "backup_pre_clean", "textures")
LIVE = os.path.join(PROJECT, "assets", "art", "terrain", "surface_rocks", "textures")
OUTDIR = os.path.join(PROJECT, "temp", "_asset-dump", "rocks", "material")
LOG_PATH = os.path.join(PROJECT, "temp", "game.log")
RESULT = os.path.join(OUTDIR, "tile_textures.txt")
sys.path.insert(0, os.path.join(PROJECT, "temp", "_asset-dump", "rocks"))
from make_moon_rocks import load_image_rgb, save_rgb  # noqa: E402

TARGET_LINEAR = 0.05
BAND = 280
FEATHER = 2.0
lines = []


def say(msg):
    print(msg, flush=True)
    lines.append(str(msg))


def log_failure(record_name, where, why):
    line = "{} | {} | where={} | why={}\n".format(
        datetime.now().strftime("%Y.%m.%d-%H.%M.%S"),
        record_name,
        where,
        why,
    )
    os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(line)
    say(line.strip())


def srgb_to_linear(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def linear_to_srgb(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def load_map(path):
    rgb = load_image_rgb(path)
    if rgb.shape[0] != 2048 or rgb.shape[1] != 2048:
        raise RuntimeError("unexpected size {} for {}".format(rgb.shape, path))
    return rgb


def roll_half(img):
    h, w = img.shape[:2]
    return np.roll(np.roll(img, h // 2, axis=0), w // 2, axis=1)


def unpack_normal(rgb):
    n = rgb * 2.0 - 1.0
    length = np.linalg.norm(n, axis=2, keepdims=True)
    n = n / np.maximum(length, 1e-6)
    n[:, :, 2] = np.maximum(n[:, :, 2], 0.05)
    length = np.linalg.norm(n, axis=2, keepdims=True)
    return n / np.maximum(length, 1e-6)


def pack_normal(n):
    length = np.linalg.norm(n, axis=2, keepdims=True)
    n = n / np.maximum(length, 1e-6)
    n[:, :, 2] = np.maximum(n[:, :, 2], 0.05)
    length = np.linalg.norm(n, axis=2, keepdims=True)
    n = n / np.maximum(length, 1e-6)
    return np.clip(n * 0.5 + 0.5, 0.0, 1.0)


def min_path_vertical(cost):
    h, w = cost.shape
    dp = cost.astype(np.float64).copy()
    back = np.zeros((h, w), dtype=np.int16)
    idx = np.arange(w)
    for y in range(1, h):
        prev = dp[y - 1]
        left = np.empty_like(prev)
        left[0] = 1e30
        left[1:] = prev[:-1]
        right = np.empty_like(prev)
        right[-1] = 1e30
        right[:-1] = prev[1:]
        stacked = np.stack((left, prev, right), axis=0)
        choice = np.argmin(stacked, axis=0)
        dp[y] = cost[y] + stacked[choice, idx]
        back[y] = (idx + choice - 1).astype(np.int16)
    path = np.zeros(h, dtype=np.int32)
    path[-1] = int(np.argmin(dp[-1]))
    for y in range(h - 2, -1, -1):
        path[y] = int(back[y + 1, path[y + 1]])
    return path


def min_path_horizontal(cost):
    return min_path_vertical(cost.T)


def error_volume(albedo_a, albedo_b, normal_a, normal_b, rough_a, rough_b):
    da = np.mean(np.abs(albedo_a - albedo_b), axis=2)
    dn = np.mean(np.abs(normal_a - normal_b), axis=2)
    dr = np.mean(np.abs(rough_a - rough_b), axis=2)
    height_a = 1.0 - normal_a[:, :, 2]
    height_b = 1.0 - normal_b[:, :, 2]
    dh = np.abs(height_a - height_b)
    lum = 0.5 * (albedo_a.mean(axis=2) + albedo_b.mean(axis=2))
    return da * 1.4 + dn * 1.1 + dr * 0.6 + dh * 0.8 + lum * 0.12


def build_center_mask(err):
    h, w = err.shape
    # Rolled maps are continuous at the outer edges and broken on the center cross.
    # Original maps are continuous through the center. Keep a rolled frame and
    # fill a large inset rectangle from the original, with min-error edges.
    left0 = 24
    left1 = min(w // 2 - 48, BAND + 80)
    right0 = max(w // 2 + 48, w - BAND - 80)
    right1 = w - 24
    top0 = 24
    top1 = min(h // 2 - 48, BAND + 80)
    bot0 = max(h // 2 + 48, h - BAND - 80)
    bot1 = h - 24

    left_path = min_path_vertical(err[:, left0:left1]) + left0
    right_path = min_path_vertical(err[:, right0:right1]) + right0
    top_path = min_path_horizontal(err[top0:top1, :]) + top0
    bot_path = min_path_horizontal(err[bot0:bot1, :]) + bot0

    ys = np.arange(h)[:, None]
    xs = np.arange(w)[None, :]
    inside_x = (xs >= left_path[:, None]) & (xs <= right_path[:, None])
    inside_y = (ys >= top_path[None, :]) & (ys <= bot_path[None, :])
    hard = (inside_x & inside_y).astype(np.float32)

    # Soften only a couple of pixels along the cut so the join is not a hard stair.
    dist = np.minimum(
        np.minimum(xs - left_path[:, None], right_path[:, None] - xs),
        np.minimum(ys - top_path[None, :], bot_path[None, :] - ys),
    ).astype(np.float32)
    soft = np.clip(0.5 + dist / max(FEATHER, 1e-3), 0.0, 1.0)
    mask = np.where(hard > 0.5, np.maximum(hard, soft), np.minimum(hard, 1.0 - soft))
    # Keep a rolled border so wrap stays continuous.
    border = 6
    mask[:border, :] = 0.0
    mask[-border:, :] = 0.0
    mask[:, :border] = 0.0
    mask[:, -border:] = 0.0
    return mask, {
        "left": left_path,
        "right": right_path,
        "top": top_path,
        "bot": bot_path,
    }


def apply_mask(rolled, original, mask):
    m = mask[:, :, None]
    return rolled * (1.0 - m) + original * m


def wrap_mae(img):
    lr = float(np.mean(np.abs(img[:, 0] - img[:, -1])))
    tb = float(np.mean(np.abs(img[0, :] - img[-1, :])))
    return lr, tb


def restore_albedo(albedo):
    lin = srgb_to_linear(albedo)
    mean = float(lin.mean())
    if mean <= 1e-6:
        raise RuntimeError("albedo linear mean is zero")
    lin = np.clip(lin * (TARGET_LINEAR / mean), 0.0, 1.0)
    out = linear_to_srgb(lin)
    return out, mean, float(srgb_to_linear(out).mean())


def tile_preview(img, path):
    tile = np.concatenate((np.concatenate((img, img), axis=1), np.concatenate((img, img), axis=1)), axis=0)
    save_rgb(tile[::4, ::4], path)


def process_kind(kind):
    albedo = load_map(os.path.join(BACKUP, "T_MoonRock_{}_A.png".format(kind)))
    normal = load_map(os.path.join(BACKUP, "T_MoonRock_{}_N.png".format(kind)))
    rough = load_map(os.path.join(BACKUP, "T_MoonRock_{}_R.png".format(kind)))
    say("{} source wrap A={} N={} R={}".format(kind, wrap_mae(albedo), wrap_mae(normal), wrap_mae(rough)))

    rolled_a = roll_half(albedo)
    rolled_n = roll_half(normal)
    rolled_r = roll_half(rough)
    err = error_volume(rolled_a, albedo, rolled_n, normal, rolled_r, rough)
    mask, paths = build_center_mask(err)
    say(
        "{} mask mean={:.3f} left[min,max]=[{},{}] right=[{},{}] top=[{},{}] bot=[{},{}]".format(
            kind,
            float(mask.mean()),
            int(paths["left"].min()),
            int(paths["left"].max()),
            int(paths["right"].min()),
            int(paths["right"].max()),
            int(paths["top"].min()),
            int(paths["top"].max()),
            int(paths["bot"].min()),
            int(paths["bot"].max()),
        )
    )

    out_a = apply_mask(rolled_a, albedo, mask)
    out_n = apply_mask(rolled_n, normal, mask)
    out_r = apply_mask(rolled_r, rough, mask)
    out_n = pack_normal(unpack_normal(out_n))
    out_a, before_mean, after_mean = restore_albedo(out_a)
    say("{} linear albedo {:.5f} -> {:.5f}".format(kind, before_mean, after_mean))
    say("{} tiled wrap A={} N={} R={}".format(kind, wrap_mae(out_a), wrap_mae(out_n), wrap_mae(out_r)))
    say(
        "{} contrast srgb std {:.4f} -> {:.4f} nxy std {:.4f} -> {:.4f}".format(
            kind,
            float(albedo.std()),
            float(out_a.std()),
            float(normal[:, :, :2].std()),
            float(out_n[:, :, :2].std()),
        )
    )

    os.makedirs(LIVE, exist_ok=True)
    save_rgb(out_a, os.path.join(LIVE, "T_MoonRock_{}_A.png".format(kind)))
    save_rgb(out_n, os.path.join(LIVE, "T_MoonRock_{}_N.png".format(kind)))
    save_rgb(out_r, os.path.join(LIVE, "T_MoonRock_{}_R.png".format(kind)))
    tile_preview(out_a, os.path.join(OUTDIR, "tile2x2_{}_A.png".format(kind)))
    tile_preview(out_n, os.path.join(OUTDIR, "tile2x2_{}_N.png".format(kind)))
    save_rgb(mask[:, :, None].repeat(3, axis=2), os.path.join(OUTDIR, "mask_{}.png".format(kind)))
    return after_mean


def main():
    os.makedirs(OUTDIR, exist_ok=True)
    means = {}
    for kind in ("basalt", "breccia"):
        means[kind] = process_kind(kind)
        if abs(means[kind] - TARGET_LINEAR) > 0.002:
            raise RuntimeError("{} linear albedo {} drifted from 0.05".format(kind, means[kind]))
    say("tile textures done {}".format(means))


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        log_failure("Rock texture tile failed", "tile_textures.main", str(exc))
        say(traceback.format_exc())
        with open(RESULT, "w", encoding="utf-8") as handle:
            handle.write("\n".join(lines) + "\n")
        raise
    with open(RESULT, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")
