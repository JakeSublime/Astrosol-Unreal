"""Write visor and crack opacity maps for clear interior glass.

The visor pane stays mostly open. Only faint scratches raise opacity.
The crack panes stay open except on the crack lines.
"""
import os
import sys

import bpy
import numpy as np

DUMP = r"L:\GitHub Projects\Astrosol Unreal Main\temp\_asset-dump\helmet"
TEX = os.path.join(DUMP, "raw", "textures")

GLASS_ALBEDO = 0.992
SCRATCH_ALBEDO = 0.93
VISOR_OPEN = 0.03
VISOR_SCRATCH = 0.11
CRACK_LINE = 0.72


def say(msg):
    print(msg, flush=True)


def load_rgb(path):
    if not os.path.isfile(path):
        raise RuntimeError("visor opacity missing " + path)
    img = bpy.data.images.load(path)
    w, h = img.size
    px = np.array(img.pixels[:], dtype=np.float32).reshape((h, w, 4))
    rgb = px[::-1, :, :3].copy()
    bpy.data.images.remove(img)
    return rgb


def save_png(gray, path):
    gray = np.clip(gray, 0.0, 1.0).astype(np.float32)
    rgb = np.repeat(gray[:, :, None], 3, axis=2)
    h, w = gray.shape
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


def main():
    albedo = load_rgb(os.path.join(TEX, "glass_albedo.png"))
    lum = albedo.mean(axis=2)
    scratch = np.clip((GLASS_ALBEDO - lum) / (GLASS_ALBEDO - SCRATCH_ALBEDO), 0.0, 1.0)
    visor = VISOR_OPEN + scratch * (VISOR_SCRATCH - VISOR_OPEN)
    save_png(visor, os.path.join(TEX, "glass_opacity.png"))
    say("visor opacity mean %.4f max %.4f" % (float(visor.mean()), float(visor.max())))

    for name in ("crack_light", "crack_heavy"):
        crack = load_rgb(os.path.join(TEX, name + ".png"))
        line = np.clip(crack.mean(axis=2), 0.0, 1.0)
        opacity = line * CRACK_LINE
        save_png(opacity, os.path.join(TEX, name + "_opacity.png"))
        say("%s opacity mean %.4f max %.4f" % (name, float(opacity.mean()), float(opacity.max())))

    say("visor opacity maps done")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        say("visor opacity maps failed: %s" % exc)
        sys.exit(1)
