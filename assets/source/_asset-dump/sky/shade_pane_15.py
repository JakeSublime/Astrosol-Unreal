"""Make the sunshade 15 percent less yellow for a 15 percent stronger light cut."""
import os
import shutil
import sys

import bpy
import numpy as np

ROOT = r"L:\GitHub Projects\Astrosol Unreal Main"
SRC = os.path.join(ROOT, r"temp\_asset-dump\helmet\raw\textures\shade_albedo.png")
BACKUP_DIR = os.path.join(ROOT, r"temp\_asset-dump\helmet\raw\textures_pre_shade_15_backup")
LOG_PATH = os.path.join(ROOT, r"temp\game.log")
PULL = 0.15
OLD_OPACITY = 0.74
NEW_OPACITY = OLD_OPACITY * 1.15


def say(msg):
    print(msg, flush=True)


def log_failure(record_name, where, why):
    line = "shade pane | {} | where={} | why={}\n".format(record_name, where, why)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(line)
    say(line.strip())


def to_linear(c):
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def to_srgb(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def main():
    if not os.path.isfile(SRC):
        raise RuntimeError("shade albedo missing " + SRC)
    os.makedirs(BACKUP_DIR, exist_ok=True)
    backup = os.path.join(BACKUP_DIR, "shade_albedo.png")
    if not os.path.isfile(backup):
        shutil.copy2(SRC, backup)
    img = bpy.data.images.load(backup)
    w, h = img.size
    px = np.empty(w * h * 4, np.float32)
    img.pixels.foreach_get(px)
    px = px.reshape((h, w, 4))
    # Byte images hand back the stored sRGB values.
    before = to_linear(px[:, :, :3].astype(np.float64))
    lum = (before @ np.array([0.2126, 0.7152, 0.0722]))[:, :, None]
    after = before * (1.0 - PULL) + lum * PULL
    # Keep the gold the pane adds to the view level while opacity rises.
    after = after * (OLD_OPACITY / NEW_OPACITY)
    say("before linear {}".format(before.mean(axis=(0, 1))))
    say("after linear {}".format(after.mean(axis=(0, 1))))
    dither = np.random.default_rng(15).uniform(-0.5, 0.5, after.shape)
    px[:, :, :3] = np.clip(np.round(to_srgb(after) * 255.0 + dither), 0, 255) / 255.0
    say("after srgb {}".format(px[:, :, :3].mean(axis=(0, 1))))
    out = bpy.data.images.new("shade_albedo_15", width=w, height=h, alpha=True, float_buffer=False)
    out.pixels.foreach_set(px.ravel())
    out.filepath_raw = SRC
    out.file_format = "PNG"
    out.save()
    say("wrote " + SRC)


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        log_failure("Shade pane 15 percent pass failed", "shade_pane_15.main", str(exc))
        sys.exit(1)
