"""Shared measurements for the drop pod. Blender space: meters, +X forward, +Z up."""
import math, os
import numpy as np

PROJECT = r"L:\GitHub Projects\Astrosol Unreal Main"
WORK = os.path.join(PROJECT, "temp", "_asset-dump", "droppod")
ART = os.path.join(PROJECT, "temp", "art_extras", "unused_art", "vehicles", "drop_pod")
TEX = os.path.join(ART, "textures")
MESH = os.path.join(ART, "meshes")

WALL = 0.07
FLOOR = 0.70
CAP_Z = 2.42
TOP_Z = 3.36

# Door opening in the YZ plane seen from +X.
DOOR_HW, DOOR_Z0, DOOR_Z1, DOOR_R = 0.56, 0.74, 2.32, 0.26
# Hatch window.
WIN_HW, WIN_Z0, WIN_Z1, WIN_R = 0.38, 1.50, 2.12, 0.15
# Side windows, angle from +X.
SIDE_ANG, SIDE_HW, SIDE_Z0, SIDE_Z1, SIDE_R = 68.0, 0.18, 1.68, 2.12, 0.11

EYE = (-0.20, 0.0, 1.90)
# Openings are laid out in arc length at this radius, so they follow the hull.
RREF = 1.15
THRUST_ANGS = (55.0, 125.0, 235.0, 305.0)
LEG_ANGS = (55.0, 125.0, 235.0, 305.0)


def body_r(z):
    """Nut-shaped lower body."""
    z = np.asarray(z, float)
    t = np.clip((z - 0.22) / 2.05, 0, 1)
    return 1.20 * (1 - (1 - t) ** 2.3) ** 0.48 * (1 - 0.02 * np.clip((z - 2.2) / 0.25, 0, 1))


def cap_r(z):
    t = np.clip((np.asarray(z, float) - (CAP_Z + 0.10)) / (TOP_Z - CAP_Z - 0.10), 0, 1)
    return 1.28 * np.sqrt(np.maximum(1 - t ** 1.9, 0))


def outer_profile():
    pts = []
    for z in np.concatenate([0.22 + 0.5 * np.linspace(0, 1, 16) ** 1.8, np.linspace(0.72, CAP_Z, 40)[1:]]):
        pts.append((float(body_r(z)), float(z)))
    rb = pts[-1][0]
    pts += [(1.24, CAP_Z + 0.004), (1.268, CAP_Z + 0.02), (1.28, CAP_Z + 0.055)]
    for s in np.linspace(0, 1, 22):
        z = CAP_Z + 0.10 + (TOP_Z - CAP_Z - 0.10) * math.sin(s * math.pi / 2 * 0.93)
        pts.append((float(cap_r(z)), z))
    pts.append((0.0, pts[-1][1]))
    return np.array(pts)


def inner_profile():
    pts = []
    for z in np.linspace(FLOOR - 0.04, CAP_Z + 0.05, 40):
        pts.append((float(body_r(z)) - WALL, float(z)))
    for s in np.linspace(0, 1, 16)[1:]:
        z = CAP_Z + 0.05 + (TOP_Z - 0.14 - CAP_Z - 0.05) * math.sin(s * math.pi / 2)
        t = (z - CAP_Z - 0.05) / (TOP_Z - 0.14 - CAP_Z - 0.05)
        r0 = float(body_r(CAP_Z)) - WALL
        pts.append((max(r0 * math.sqrt(max(1 - t ** 1.9, 0)), 0.0), z))
    pts[-1] = (0.0, pts[-1][1])
    return np.array(pts)


def arc(prof):
    return np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(prof, axis=0), axis=1))])


def hull_v(z, r=None):
    """Texture v for a point on the outer hull."""
    p = outer_profile(); a = arc(p)
    # z is monotonic except the lip; nudge duplicates
    zz = p[:, 1] + np.arange(len(p)) * 1e-6
    return np.interp(z, zz, a) / a[-1]


def log_failure(what, where, why):
    from datetime import datetime
    line = "{} | {} | where={} | why={}\n".format(datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), what, where, why)
    with open(os.path.join(PROJECT, "temp", "game.log"), "a", encoding="utf-8") as f:
        f.write(line)
    print(line)

# Trim atlas tiles (col,row) in a 4x4 grid, row 0 at the bottom.
TILES = {n: (i % 4, i // 4) for i, n in enumerate([
    'metal', 'dark', 'white', 'orange',
    'fabric', 'strap', 'rubber', 'hazard',
    'floor', 'vent', 'nozzle', 'inner',
    'buttons', 'supplies', 'eject', 'o2'])}
# Glow atlas 2x2.
GLOWS = {'nav': (0, 0), 'life': (1, 0), 'pwr': (0, 1), 'lights': (1, 1)}
LIGHTS = {'lamp': (0, 0), 'amber': (1, 0), 'red': (0, 1), 'cyan': (1, 1)}
