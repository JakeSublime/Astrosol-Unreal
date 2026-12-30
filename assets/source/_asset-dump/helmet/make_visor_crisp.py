"""Redraw visor scratches and crack lines with hard edges.

The pane stays clear. A handful of scratches stay. Light and heavy crack
panes stay clear except on the crack lines. Maps go to 4096 so the close
visor camera can keep those lines sharp.
"""
import os
import sys

import bpy
import numpy as np

DUMP = r"L:\GitHub Projects\Astrosol Unreal Main\temp\_asset-dump\helmet"
TEX = os.path.join(DUMP, "raw", "textures")
BACKUP = os.path.join(DUMP, "raw", "textures_pre_crisp_backup")
LOG_PATH = r"L:\GitHub Projects\Astrosol Unreal Main\temp\game.log"

OUT = 4096
GLASS_ALBEDO = 1.0
SCRATCH_ALBEDO = 0.42
VISOR_OPEN = 0.0
VISOR_SCRATCH = 0.55
CRACK_ALBEDO = 0.55
CRACK_LINE = 0.92
LIGHT_CUT = 0.12
HEAVY_CUT = 0.22
SCRATCH_CUT = 0.05
MIN_HEAVY_PIXELS = 18


def say(msg):
    print(msg, flush=True)


def log_failure(record_name, where, why):
    line = "visor crisp | {} | where={} | why={}\n".format(record_name, where, why)
    os.makedirs(os.path.dirname(LOG_PATH), exist_ok=True)
    with open(LOG_PATH, "a", encoding="utf-8") as handle:
        handle.write(line)
    say(line.strip())


def load_rgb(path):
    if not os.path.isfile(path):
        raise RuntimeError("crisp visor missing " + path)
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


def upscale(gray, size):
    h, w = gray.shape
    ys = np.linspace(0, h - 1, size)
    xs = np.linspace(0, w - 1, size)
    y0 = np.floor(ys).astype(np.int32)
    x0 = np.floor(xs).astype(np.int32)
    y1 = np.minimum(y0 + 1, h - 1)
    x1 = np.minimum(x0 + 1, w - 1)
    wy = (ys - y0).astype(np.float32)
    wx = (xs - x0).astype(np.float32)
    top = gray[y0][:, x0] * (1.0 - wx) + gray[y0][:, x1] * wx
    bot = gray[y1][:, x0] * (1.0 - wx) + gray[y1][:, x1] * wx
    return top * (1.0 - wy)[:, None] + bot * wy[:, None]


def dilate(mask, steps):
    out = mask.copy()
    for _ in range(steps):
        nxt = out.copy()
        nxt[1:] = np.maximum(nxt[1:], out[:-1])
        nxt[:-1] = np.maximum(nxt[:-1], out[1:])
        nxt[:, 1:] = np.maximum(nxt[:, 1:], out[:, :-1])
        nxt[:, :-1] = np.maximum(nxt[:, :-1], out[:, 1:])
        out = nxt
    return out


def drop_specks(mask, min_pixels):
    h, w = mask.shape
    labels = np.zeros((h, w), dtype=np.int32)
    current = 0
    keep = np.zeros_like(mask)
    neighbors = ((-1, -1), (-1, 0), (-1, 1), (0, -1), (0, 1), (1, -1), (1, 0), (1, 1))
    ys, xs = np.nonzero(mask)
    for y, x in zip(ys, xs):
        if labels[y, x] != 0:
            continue
        current += 1
        stack = [(int(y), int(x))]
        labels[y, x] = current
        cells = [(int(y), int(x))]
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
                cells.append((ny, nx))
        if len(cells) >= min_pixels:
            for cy, cx in cells:
                keep[cy, cx] = True
    return keep


def hard_line(gray, cut, width, min_pixels):
    mask = gray >= cut
    if min_pixels > 1:
        mask = drop_specks(mask, min_pixels)
    grown = upscale(mask.astype(np.float32), OUT)
    hard = grown >= 0.45
    if width > 0:
        hard = dilate(hard.astype(np.float32), width) > 0.5
    return hard.astype(np.float32)


def source_path(name):
    backup = os.path.join(BACKUP, name)
    if os.path.isfile(backup):
        return backup
    return os.path.join(TEX, name)


def main():
    scratch_src = load_rgb(source_path("glass_opacity.png")).mean(axis=2)
    scratch = hard_line(scratch_src, SCRATCH_CUT, 1, 1)
    glass = np.full((OUT, OUT, 3), GLASS_ALBEDO, dtype=np.float32)
    glass -= scratch[:, :, None] * (GLASS_ALBEDO - SCRATCH_ALBEDO)
    opacity = VISOR_OPEN + scratch * (VISOR_SCRATCH - VISOR_OPEN)
    save_rgb(glass, os.path.join(TEX, "glass_albedo.png"))
    save_gray(opacity, os.path.join(TEX, "glass_opacity.png"))
    say("scratch cover %.5f" % float(scratch.mean()))

    light_src = load_rgb(source_path("crack_light.png")).mean(axis=2)
    light = hard_line(light_src, LIGHT_CUT, 1, 8)
    light_albedo = np.full((OUT, OUT, 3), GLASS_ALBEDO, dtype=np.float32)
    light_albedo -= light[:, :, None] * (GLASS_ALBEDO - CRACK_ALBEDO)
    save_gray(light, os.path.join(TEX, "crack_light.png"))
    save_rgb(light_albedo, os.path.join(TEX, "crack_light_albedo.png"))
    save_gray(light * CRACK_LINE, os.path.join(TEX, "crack_light_opacity.png"))
    say("light crack cover %.5f" % float(light.mean()))

    heavy_src = load_rgb(source_path("crack_heavy.png")).mean(axis=2)
    heavy = hard_line(heavy_src, HEAVY_CUT, 0, MIN_HEAVY_PIXELS)
    heavy_albedo = np.full((OUT, OUT, 3), GLASS_ALBEDO, dtype=np.float32)
    heavy_albedo -= heavy[:, :, None] * (GLASS_ALBEDO - CRACK_ALBEDO)
    save_gray(heavy, os.path.join(TEX, "crack_heavy.png"))
    save_rgb(heavy_albedo, os.path.join(TEX, "crack_heavy_albedo.png"))
    save_gray(heavy * CRACK_LINE, os.path.join(TEX, "crack_heavy_opacity.png"))
    say("heavy crack cover %.5f" % float(heavy.mean()))
    say("crisp visor maps done")


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        log_failure("Crisp visor maps failed", "make_visor_crisp.main", str(exc))
        sys.exit(1)
