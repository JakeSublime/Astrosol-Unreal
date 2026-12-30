"""Keep a handful of visor scratches and drop the dot field.

The pane stays clear. Only long scratch strokes remain. Crack panes stay
clear except on the crack lines.
"""
import os
import sys

import bpy
import numpy as np

DUMP = r"L:\GitHub Projects\Astrosol Unreal Main\temp\_asset-dump\helmet"
TEX = os.path.join(DUMP, "raw", "textures")

GLASS_ALBEDO = 1.0
SCRATCH_ALBEDO = 0.78
VISOR_OPEN = 0.0
VISOR_SCRATCH = 0.12
CRACK_ALBEDO = 0.72
KEEP_SCRATCHES = 8
MIN_SCRATCH_PIXELS = 48
MIN_SCRATCH_SPAN = 36


def say(msg):
    print(msg, flush=True)


def load_rgb(path):
    if not os.path.isfile(path):
        raise RuntimeError("clean visor missing " + path)
    img = bpy.data.images.load(path)
    w, h = img.size
    px = np.array(img.pixels[:], dtype=np.float32).reshape((h, w, 4))
    rgb = px[::-1, :, :3].copy()
    bpy.data.images.remove(img)
    return rgb


def save_rgb(rgb, path):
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


def save_gray(gray, path):
    save_rgb(np.repeat(np.clip(gray, 0.0, 1.0)[:, :, None], 3, axis=2), path)


def connected_components(mask):
    h, w = mask.shape
    labels = np.zeros((h, w), dtype=np.int32)
    current = 0
    neighbors = ((-1, -1), (-1, 0), (-1, 1), (0, -1), (0, 1), (1, -1), (1, 0), (1, 1))
    ys, xs = np.nonzero(mask)
    for y, x in zip(ys, xs):
        if labels[y, x] != 0:
            continue
        current += 1
        stack = [(int(y), int(x))]
        labels[y, x] = current
        while stack:
            cy, cx = stack.pop()
            for dy, dx in neighbors:
                ny = cy + dy
                nx = cx + dx
                if ny < 0 or nx < 0 or ny >= h or nx >= w:
                    continue
                if not mask[ny, nx] or labels[ny, nx] != 0:
                    continue
                labels[ny, nx] = current
                stack.append((ny, nx))
    return labels, current


def keep_handful(mask):
    labels, count = connected_components(mask)
    kept = []
    for label in range(1, count + 1):
        ys, xs = np.nonzero(labels == label)
        pixels = int(ys.size)
        if pixels < MIN_SCRATCH_PIXELS:
            continue
        span = max(int(ys.max() - ys.min()), int(xs.max() - xs.min())) + 1
        if span < MIN_SCRATCH_SPAN:
            continue
        kept.append((span, pixels, label))
    kept.sort(reverse=True)
    kept = kept[:KEEP_SCRATCHES]
    out = np.zeros(mask.shape, dtype=np.float32)
    for _, _, label in kept:
        out[labels == label] = 1.0
    say("scratch components kept %d of %d" % (len(kept), count))
    return out


def main():
    albedo = load_rgb(os.path.join(TEX, "glass_albedo.png"))
    lum = albedo.mean(axis=2)
    raw = lum < 0.985
    scratch = keep_handful(raw)
    glass = np.full(albedo.shape, GLASS_ALBEDO, dtype=np.float32)
    glass -= scratch[:, :, None] * (GLASS_ALBEDO - SCRATCH_ALBEDO)
    opacity = VISOR_OPEN + scratch * (VISOR_SCRATCH - VISOR_OPEN)
    save_rgb(glass, os.path.join(TEX, "glass_albedo.png"))
    save_gray(opacity, os.path.join(TEX, "glass_opacity.png"))
    say("visor scratch cover %.4f opacity mean %.4f" % (float(scratch.mean()), float(opacity.mean())))

    for name in ("crack_light", "crack_heavy"):
        crack = load_rgb(os.path.join(TEX, name + ".png"))
        line = np.clip(crack.mean(axis=2), 0.0, 1.0)
        crack_albedo = np.full(albedo.shape, GLASS_ALBEDO, dtype=np.float32)
        crack_albedo -= line[:, :, None] * (GLASS_ALBEDO - CRACK_ALBEDO)
        save_rgb(crack_albedo, os.path.join(TEX, name + "_albedo.png"))

    say("clean visor scratches done")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        say("clean visor scratches failed: %s" % exc)
        sys.exit(1)
