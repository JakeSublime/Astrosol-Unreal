"""Copy the art build scripts and their inputs into temp/, where the scripts expect to run.

Usage: python assets/source/setup_workspace.py [--force]
Existing files in temp/ are kept unless --force is given.
"""
import os, re, shutil, sys
from datetime import datetime

HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.dirname(os.path.dirname(HERE))
TEMP = os.path.join(PROJECT, "temp")
OLD = re.compile(r"L:(\\+|/)GitHub Projects\1Astrosol Unreal Main")
LAYOUT = {"_asset-dump": "_asset-dump", "art_extras": "art_extras", "grip_extract": "grip_extract",
          "legacy_raw": "legacy_raw", "world_setup": ""}
OUTPUT_DIRS = ["art_extras/unused_art/equipment/suit_v2/" + d for d in ("meshes", "textures", "animations")] + \
              ["art_extras/unused_art/vehicles/drop_pod/" + d for d in ("meshes", "textures")] + \
              ["art_extras/suit_v2/preview", "_asset-dump/suit_v2/preview", "_asset-dump/rocks/preview",
               "_asset-dump/rocks/backup_pre_clean/textures", "_asset-dump/matter converter/finished",
               "_asset-dump/helmet/finished", "_asset-dump/suit/finished"]


def log_failure(what, where, why):
    os.makedirs(TEMP, exist_ok=True)
    with open(os.path.join(TEMP, "game.log"), "a", encoding="utf-8") as f:
        f.write("{} | {} | where={} | why={}\n".format(datetime.now().strftime("%Y.%m.%d-%H.%M.%S"), what, where, why))
    print(what, where, why)


def relocate(text):
    # Point the scripts at this checkout and at the working copy of the older sources.
    text = OLD.sub(lambda m: PROJECT.replace("\\", m.group(1)), text)
    text = re.sub(r'"assets",\s*"art",\s*"_raw"', '"temp", "legacy_raw"', text)
    text = re.sub(r"assets(\\+|/)art\1_raw", r"temp\1legacy_raw", text)
    return text.replace('os.path.join(ART, "_raw")', 'os.path.join(PROJECT_DIR, "temp", "legacy_raw")')


def main():
    force = "--force" in sys.argv
    copied = kept = 0
    for top, dest in LAYOUT.items():
        base = os.path.join(HERE, top)
        if not os.path.isdir(base):
            log_failure("Art source folder missing", base, "setup_workspace.py expected this folder")
            continue
        for d, _, files in os.walk(base):
            for name in files:
                src = os.path.join(d, name)
                dst = os.path.join(TEMP, dest, os.path.relpath(src, base))
                if os.path.exists(dst) and not force:
                    kept += 1
                    continue
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                if name.endswith(".py"):
                    with open(src, encoding="utf-8", newline="") as f:
                        text = relocate(f.read())
                    with open(dst, "w", encoding="utf-8", newline="") as f:
                        f.write(text)
                else:
                    shutil.copy2(src, dst)
                copied += 1
    helper = os.path.join(TEMP, "_asset-dump", "quantize_maps.py")
    if force or not os.path.exists(helper):
        shutil.copy2(os.path.join(HERE, "legacy_raw", "quantize_maps.py"), helper)
    for d in OUTPUT_DIRS:
        os.makedirs(os.path.join(TEMP, d), exist_ok=True)
    print("Copied {} files to {}. Kept {} that were already there.".format(copied, TEMP, kept))


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        log_failure("Art workspace setup failed", "setup_workspace.py", repr(e))
        raise
