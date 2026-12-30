"""Pull more yellow out of the current sunshade and darken it a couple percent."""
import os
import shutil
import sys

import bpy
import numpy as np

SRC = r"L:\GitHub Projects\Astrosol Unreal Main\temp\_asset-dump\helmet\raw\textures\shade_albedo.png"
BACKUP_DIR = r"L:\GitHub Projects\Astrosol Unreal Main\temp\_asset-dump\helmet\raw\textures_pre_shade_nudge_backup"
LOG_PATH = r"L:\GitHub Projects\Astrosol Unreal Main\temp\game.log"
# Further off yellow than the last gold pass. Still gold, less yellow.
PULL = 0.10
# A couple percent darker than the pane that just shipped.
DARKEN = 0.97


def say(msg):
    print(msg, flush=True)


def log_failure(record_name, where, why):
    line = "shade pane | {} | where={} | why={}\n".format(record_name, where, why)
    os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(line)
    say(line.strip())


def linear_to_srgb(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def srgb_to_linear(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def main():
    if not os.path.isfile(SRC):
        raise RuntimeError("shade albedo missing " + SRC)
    os.makedirs(BACKUP_DIR, exist_ok=True)
    backup = os.path.join(BACKUP_DIR, "shade_albedo.png")
    if not os.path.isfile(backup):
        shutil.copy2(SRC, backup)
        say("backed up current shade")
    img = bpy.data.images.load(backup)
    w, h = img.size
    px = np.array(img.pixels[:], dtype=np.float32).reshape((h, w, 4))
    srgb = linear_to_srgb(px[:, :, :3])
    lum = srgb[:, :, 0] * 0.30 + srgb[:, :, 1] * 0.59 + srgb[:, :, 2] * 0.11
    gray = np.repeat(lum[:, :, None], 3, axis=2)
    milder = (srgb * (1.0 - PULL) + gray * PULL) * DARKEN
    say("shade before srgb mean {}".format(srgb.mean(axis=(0, 1))))
    say("shade after srgb mean {}".format(milder.mean(axis=(0, 1))))
    px[:, :, :3] = srgb_to_linear(milder)
    out = bpy.data.images.new("shade_albedo_nudge", width=w, height=h, alpha=True, float_buffer=False)
    out.pixels.foreach_set(px.ravel())
    out.filepath_raw = SRC
    out.file_format = "PNG"
    out.save()
    bpy.data.images.remove(img)
    bpy.data.images.remove(out)
    say("wrote " + SRC)


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        log_failure("Shade pane nudge failed", "nudge_shade_pane.main", str(exc))
        sys.exit(1)
