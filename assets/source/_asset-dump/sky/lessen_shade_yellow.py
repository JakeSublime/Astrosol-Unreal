"""Reduce sunshade yellowness a little and keep the gold pane."""
import os
import sys

import bpy
import numpy as np

SRC = r"L:\GitHub Projects\Astrosol Unreal Main\temp\_asset-dump\helmet\raw\textures\shade_albedo.png"
# A little less yellow: pull the gold 12 percent toward a same-value gray.
PULL = 0.12


def say(msg):
    print(msg, flush=True)


def linear_to_srgb(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def srgb_to_linear(c):
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def main():
    if not os.path.isfile(SRC):
        raise RuntimeError("shade albedo missing " + SRC)
    img = bpy.data.images.load(SRC)
    w, h = img.size
    px = np.array(img.pixels[:], dtype=np.float32).reshape((h, w, 4))
    srgb = linear_to_srgb(px[:, :, :3])
    lum = srgb[:, :, 0] * 0.30 + srgb[:, :, 1] * 0.59 + srgb[:, :, 2] * 0.11
    gray = np.repeat(lum[:, :, None], 3, axis=2)
    milder = srgb * (1.0 - PULL) + gray * PULL
    say("shade before srgb mean {}".format(srgb.mean(axis=(0, 1))))
    say("shade after srgb mean {}".format(milder.mean(axis=(0, 1))))
    px[:, :, :3] = srgb_to_linear(milder)
    out = bpy.data.images.new("shade_albedo_mild", width=w, height=h, alpha=True, float_buffer=False)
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
        say("shade yellow lessen failed: %s" % exc)
        sys.exit(1)
