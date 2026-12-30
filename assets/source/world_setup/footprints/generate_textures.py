"""Generate Apollo-style moon boot print textures.

About 14 x 32 cm. Left and right share one symmetric tread.
Writes T_Footprint.png (darkening mask) and T_Footprint_N.png (normal).
Uses only the Python standard library.
"""
from __future__ import annotations

import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
WIDTH = 224
HEIGHT = 512
# Texture covers a little more than the 14 x 32 cm sole so the rim can fade.
COVER_X_CM = 16.0
COVER_Y_CM = 36.0


def write_png(path, width, height, rgb_rows, color_type):
    def chunk(tag, data):
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    raw = b"".join(b"\x00" + row for row in rgb_rows)
    ihdr = struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")
    with open(path, "wb") as handle:
        handle.write(png)


def clamp(value, lo=0.0, hi=1.0):
    return lo if value < lo else hi if value > hi else value


def smoothstep(edge0, edge1, x):
    t = clamp((x - edge0) / (edge1 - edge0))
    return t * t * (3.0 - 2.0 * t)


def sole_half_width(v):
    """v is 0 at the heel and 1 at the toe. Returns half-width in 0..1 of the sole."""
    # Heel is narrower, the ball is widest, the toe rounds off.
    if v < 0.18:
        t = v / 0.18
        return 0.62 + 0.18 * smoothstep(0.0, 1.0, t)
    if v < 0.62:
        t = (v - 0.18) / 0.44
        return 0.80 + 0.20 * math.sin(t * math.pi * 0.5)
    t = (v - 0.62) / 0.38
    return 1.00 * (1.0 - 0.55 * t * t)


def in_sole(u, v):
    """u,v in 0..1. Returns signed coverage: >0 inside the sole."""
    if v < 0.02 or v > 0.98:
        return -1.0
    x = (u - 0.5) * 2.0
    half = sole_half_width(v)
    # Round the heel and toe caps.
    if v < 0.10:
        cap = math.sqrt(max(0.0, 1.0 - ((0.10 - v) / 0.10) ** 2))
        half *= 0.55 + 0.45 * cap
    if v > 0.90:
        cap = math.sqrt(max(0.0, 1.0 - ((v - 0.90) / 0.10) ** 2))
        half *= 0.35 + 0.65 * cap
    return half - abs(x)


def tread(u, v):
    """Raised rubber of the boot, 0 in the grooves and 1 on the lugs."""
    # Horizontal chevron bars, mirrored so left and right can share the print.
    bars = 11.0
    y = v * bars
    row = math.floor(y)
    fy = y - row
    x = abs(u - 0.5) * 2.0
    chevron = 0.18 * x
    ridge = abs(((fy + chevron) % 1.0) - 0.5) * 2.0
    bar = 1.0 - smoothstep(0.42, 0.72, ridge)

    # A few lengthwise grooves like the Apollo overshoe.
    gx = abs(u - 0.5)
    groove = 1.0
    for center in (0.00, 0.16, 0.32):
        groove *= smoothstep(0.018, 0.038, abs(gx - center) if center > 0.0 else gx)

    # Heel block and toe plate stay a little flatter.
    if v < 0.16 or v > 0.86:
        bar = 0.55 + 0.45 * bar
    return clamp(bar * (0.35 + 0.65 * groove))


def height_at(u, v):
    """Print height: surrounding ground 0, pressed sole negative, dust rim slightly raised."""
    cover = in_sole(u, v)
    inside = smoothstep(-0.04, 0.06, cover)
    lug = tread(u, v)
    # The boot presses the sole down. Grooves in the rubber leave dust ridges.
    pressed = -0.55 - 0.35 * lug
    rim = math.exp(-((cover + 0.02) ** 2) / 0.006) * 0.18
    return (1.0 - inside) * rim + inside * pressed


def generate():
    mask_rows = []
    normal_rows = []
    height = [[0.0] * WIDTH for _ in range(HEIGHT)]
    for y in range(HEIGHT):
        v = 1.0 - (y + 0.5) / HEIGHT
        for x in range(WIDTH):
            u = (x + 0.5) / WIDTH
            height[y][x] = height_at(u, v)

    dx = COVER_X_CM / WIDTH
    dy = COVER_Y_CM / HEIGHT
    for y in range(HEIGHT):
        mask = bytearray()
        nrm = bytearray()
        v = 1.0 - (y + 0.5) / HEIGHT
        for x in range(WIDTH):
            u = (x + 0.5) / WIDTH
            cover = in_sole(u, v)
            opacity = smoothstep(-0.08, 0.05, cover)
            # Darker in the pressed lugs, lighter on leftover dust ridges.
            lug = tread(u, v)
            dark = opacity * (0.55 + 0.45 * lug)
            mask.extend((int(dark * 255), int(dark * 255), int(dark * 255), int(opacity * 255)))

            xm = height[y][x - 1] if x > 0 else height[y][x]
            xp = height[y][x + 1] if x + 1 < WIDTH else height[y][x]
            ym = height[y - 1][x] if y > 0 else height[y][x]
            yp = height[y + 1][x] if y + 1 < HEIGHT else height[y][x]
            nx = (xm - xp) / max(dx, 1e-4)
            ny = (ym - yp) / max(dy, 1e-4)
            nz = 1.0
            length = math.sqrt(nx * nx + ny * ny + nz * nz)
            nx, ny, nz = nx / length, ny / length, nz / length
            # DirectX normal map: +X right, +Y down (green flipped vs OpenGL).
            nrm.extend((
                int(clamp(nx * 0.5 + 0.5) * 255),
                int(clamp((-ny) * 0.5 + 0.5) * 255),
                int(clamp(nz * 0.5 + 0.5) * 255),
            ))
        mask_rows.append(bytes(mask))
        normal_rows.append(bytes(nrm))

    mask_path = os.path.join(HERE, "T_Footprint.png")
    normal_path = os.path.join(HERE, "T_Footprint_N.png")
    write_png(mask_path, WIDTH, HEIGHT, mask_rows, 6)
    write_png(normal_path, WIDTH, HEIGHT, normal_rows, 2)
    print("wrote", mask_path)
    print("wrote", normal_path)


if __name__ == "__main__":
    generate()
