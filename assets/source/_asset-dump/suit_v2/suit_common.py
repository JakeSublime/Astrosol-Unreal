import os
PROJECT = r"L:\GitHub Projects\Astrosol Unreal Main"
WORK = os.path.join(PROJECT, "temp", "_asset-dump", "suit_v2")
ART = os.path.join(PROJECT, "temp", "art_extras", "unused_art", "equipment", "suit_v2")
TEX = os.path.join(ART, "textures")
MESH = os.path.join(ART, "meshes")
EXTRA = os.path.join(PROJECT, "temp", "art_extras", "suit_v2")

# 4x4 trim atlas, row 0 at the bottom.
TILES = {n: (i % 4, i // 4) for i, n in enumerate([
    'metal', 'dark', 'rubber', 'rib',
    'strap', 'vent', 'port', 'gauge',
    'screen', 'buttons', 'l07', 'lexo',
    'lights', 'hazard', 'tread', 'patch'])}
LIGHTS = {'cyan': (0, 0), 'green': (1, 0), 'amber': (0, 1), 'red': (1, 1)}


def log_failure(what, where, why):
    from datetime import datetime
    line = "{} | {} | where={} | why={}\n".format(datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), what, where, why)
    with open(os.path.join(PROJECT, "temp", "game.log"), "a", encoding="utf-8") as f:
        f.write(line)
    print(line)
