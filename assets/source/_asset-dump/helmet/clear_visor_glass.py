"""Clear the visor glass and the light and heavy crack panes.

The pane stays clear. Only thin scratches, small smudges, and the crack
lines stay. Large cloudy roughness patches are dropped.
"""
import os
import shutil
import sys

import bpy
import numpy as np

DUMP = r"L:\GitHub Projects\Astrosol Unreal Main\temp\_asset-dump\helmet"
TEX = os.path.join(DUMP, "raw", "textures")
BACKUP = os.path.join(DUMP, "raw", "textures_foggy_backup")

GLASS_ALBEDO = 0.992
SCRATCH_ALBEDO = 0.93
CRACK_ALBEDO = 0.78
BASE_ROUGH = 0.035
SCRATCH_ROUGH = 0.20
SMUDGE_ROUGH = 0.14
CRACK_ROUGH = 0.42


def say(msg):
    print(msg, flush=True)


def load_rgb(path):
    if not os.path.isfile(path):
        raise RuntimeError("clear visor missing " + path)
    img = bpy.data.images.load(path)
    w, h = img.size
    px = np.array(img.pixels[:], dtype=np.float32).reshape((h, w, 4))
    rgb = px[::-1, :, :3].copy()
    bpy.data.images.remove(img)
    return rgb


def save_png(rgb, path):
    rgb = np.clip(rgb, 0.0, 1.0).astype(np.float32)
    h, w, _ = rgb.shape
    buf = np.zeros((h, w, 4), dtype=np.float32)
    buf[:, :, :3] = rgb
    buf[:, :, 3] = 1.0
    img = bpy.data.images.new(os.path.basename(path), width=w, height=h, alpha=True, float_buffer=False)
    img.pixels.foreach_set(buf[::-1].ravel())
    img.filepath_raw = path
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)
    say("wrote " + path)


def box_blur(gray, radius):
    if radius <= 0:
        return gray
    pad = np.pad(gray, radius, mode="edge")
    integ = np.pad(pad, ((1, 0), (1, 0)), mode="constant").cumsum(0).cumsum(1)
    size = radius * 2 + 1
    total = (
        integ[size:, size:]
        - integ[:-size, size:]
        - integ[size:, :-size]
        + integ[:-size, :-size]
    )
    return total / float(size * size)


def normal_from_height(height, strength):
    dx = np.zeros_like(height)
    dy = np.zeros_like(height)
    dx[:, 1:-1] = (height[:, 2:] - height[:, :-2]) * 0.5
    dy[1:-1, :] = (height[2:, :] - height[:-2, :]) * 0.5
    nx = -dx * strength
    ny = -dy * strength
    nz = np.ones_like(height)
    length = np.sqrt(nx * nx + ny * ny + nz * nz)
    out = np.zeros(height.shape + (3,), dtype=np.float32)
    out[:, :, 0] = nx / length * 0.5 + 0.5
    out[:, :, 1] = ny / length * 0.5 + 0.5
    out[:, :, 2] = nz / length * 0.5 + 0.5
    return out


def scratch_mask(albedo, rough):
    lum = albedo.mean(axis=2)
    field = np.median(lum)
    dark = np.clip((field - lum - 0.012) / 0.028, 0.0, 1.0)
    rough_l = rough.mean(axis=2)
    detail = rough_l - box_blur(rough_l, 4)
    thin = np.clip((detail - 0.055) / 0.09, 0.0, 1.0)
    # Keep only the stronger marks. The old maps carried a fine grain over the whole pane.
    mask = np.maximum(dark, thin)
    mask = np.where(mask >= 0.42, mask, 0.0)
    return np.clip(mask, 0.0, 1.0)


def clear_glass(albedo, rough):
    mask = scratch_mask(albedo, rough)
    glass_albedo = np.full(albedo.shape, GLASS_ALBEDO, dtype=np.float32)
    glass_albedo -= mask[:, :, None] * (GLASS_ALBEDO - SCRATCH_ALBEDO)
    glass_rough = BASE_ROUGH + mask * (SCRATCH_ROUGH - BASE_ROUGH)
    height = mask * 0.28
    glass_normal = normal_from_height(height, 1.3)
    return glass_albedo, glass_rough, glass_normal, mask


def crack_glass(glass_albedo, glass_rough, glass_normal, crack):
    line = np.clip((crack.mean(axis=2) - 0.08) / 0.55, 0.0, 1.0)
    albedo = glass_albedo * (1.0 - line[:, :, None]) + CRACK_ALBEDO * line[:, :, None]
    rough = glass_rough * (1.0 - line) + CRACK_ROUGH * line
    height = (glass_rough - BASE_ROUGH) * 0.7 + line * 1.1
    normal = normal_from_height(height, 2.6)
    mix = line[:, :, None]
    normal = glass_normal * (1.0 - mix) + normal * mix
    return albedo, rough, normal


def backup_once(name):
    src = os.path.join(TEX, name)
    dst = os.path.join(BACKUP, name)
    if os.path.isfile(src) and not os.path.isfile(dst):
        os.makedirs(BACKUP, exist_ok=True)
        shutil.copy2(src, dst)
        say("backed up " + name)


def main():
    for name in (
        "glass_albedo.png",
        "glass_rough.png",
        "glass_normal.png",
        "crack_light.png",
        "crack_heavy.png",
    ):
        backup_once(name)

    src = BACKUP if os.path.isfile(os.path.join(BACKUP, "glass_albedo.png")) else TEX
    albedo = load_rgb(os.path.join(src, "glass_albedo.png"))
    rough = load_rgb(os.path.join(src, "glass_rough.png"))
    light = load_rgb(os.path.join(src, "crack_light.png"))
    heavy = load_rgb(os.path.join(src, "crack_heavy.png"))

    glass_albedo, glass_rough, glass_normal, mask = clear_glass(albedo, rough)
    say(
        "scratch cover %.4f albedo mean %.3f rough mean %.3f"
        % (float(mask.mean()), float(glass_albedo.mean()), float(glass_rough.mean()))
    )

    save_png(glass_albedo, os.path.join(TEX, "glass_albedo.png"))
    save_png(np.repeat(glass_rough[:, :, None], 3, axis=2), os.path.join(TEX, "glass_rough.png"))
    save_png(glass_normal, os.path.join(TEX, "glass_normal.png"))

    for crack_name, crack in (("crack_light", light), ("crack_heavy", heavy)):
        crack_albedo, crack_rough, crack_normal = crack_glass(
            glass_albedo, glass_rough, glass_normal, crack
        )
        save_png(crack_albedo, os.path.join(TEX, crack_name + "_albedo.png"))
        save_png(np.repeat(crack_rough[:, :, None], 3, axis=2), os.path.join(TEX, crack_name + "_rough.png"))
        save_png(crack_normal, os.path.join(TEX, crack_name + "_normal.png"))
        # Keep the crack line mask the runtime used to load, so a stale path still finds the line.
        save_png(crack, os.path.join(TEX, crack_name + ".png"))

    say("clear visor glass done")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        say("clear visor glass failed: %s" % exc)
        sys.exit(1)
