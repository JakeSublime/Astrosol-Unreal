"""Do not bake the Godot giant cut in Blender linear pixels.

The Unreal giant uses the original gas_giant_2.png. M_GasGiant applies the
near-black cut on the picture values so the faint rings stay visible.
"""
import os
import sys

import bpy
import numpy as np

SRC = r"L:\GitHub Projects\Astrosol Unreal Main\assets\art\skybox\gas giant\gas_giant_2.png"
DST = r"L:\GitHub Projects\Astrosol Unreal Main\temp\_asset-dump\sky\gas_giant_2_card.png"
CUT = 48.0 / 255.0


def say(msg):
    print(msg, flush=True)


def smoothstep(edge0, edge1, x):
    t = np.clip((x - edge0) / (edge1 - edge0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def main():
    raise RuntimeError("godot giant bake is retired; import the original gas_giant_2.png")
    if not os.path.isfile(SRC):
        raise RuntimeError("godot giant missing " + SRC)
    img = bpy.data.images.load(SRC)
    w, h = img.size
    px = np.array(img.pixels[:], dtype=np.float32).reshape((h, w, 4))
    lum = px[:, :, :3].max(axis=2)
    px[:, :, 3] = px[:, :, 3] * smoothstep(0.0, CUT, lum)
    os.makedirs(os.path.dirname(DST), exist_ok=True)
    out = bpy.data.images.new("gas_giant_2_card", width=w, height=h, alpha=True, float_buffer=False)
    out.pixels.foreach_set(px.ravel())
    out.filepath_raw = DST
    out.file_format = "PNG"
    out.save()
    bpy.data.images.remove(img)
    bpy.data.images.remove(out)
    say("wrote " + DST)


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        say("godot giant prepare failed: %s" % exc)
        sys.exit(1)
