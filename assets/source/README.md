# Art build sources

This folder holds the scripts that generate Astrosol's art, plus the inputs those scripts cannot recreate. The game does not load anything from here, and this folder is not packaged into builds.

## Getting started

Run `python assets/source/setup_workspace.py` from the project root. It copies everything into `temp/`, where the scripts expect to run, and updates the paths to match this checkout. Files already in `temp/` are kept unless you add `--force`.

After editing a script in `temp/`, copy it back here so the change is kept.

Run Blender scripts with `blender --background --python <script>`. Run Unreal import scripts with `UnrealEditor-Cmd.exe Astrosol.uproject -unattended -ExecutePythonScript="<script>"`.

## Version 2 suit (`_asset-dump/suit_v2`)

`model.py` and `geo.py` define the shape. `rig.py` and `clips.py` define the skeleton and animations. `manny.json` is the mannequin skeleton the suit is built on, `labels.png` holds the decals, and `conv.pkl` is the held tool used in previews.

1. `make_textures.py` in Blender.
2. `build_suit.py` in Blender. This also writes `suit.pkl`, which the preview scripts need.
3. `clips.py`, then `export_anim.py` in Blender.
4. `import_suit.py` in Unreal.

To adjust the first-person view, edit `EYE_SHIFT` in `rig.py` or `TOOL_HAND`, `ITEM`, and `WRIST` in `clips.py`. After rebaking, run `export_tracks.py` in Blender and `update_anims.py` in Unreal to update the existing clips in place. `rig.py` also fits `ToolSocket_R` and `HandSocket_R`, and those two scripts save the sockets, so run them after a fresh import too.

`GT`, `ST`, `GAIT`, and `SPRINT` in `clips.py` set the timing and shape of the moon walk and sprint. `update_anims.py` also resizes changed clips and creates new ones. `moon_prev.py` renders a preview video of them. `check_clips.py`, `preview_anim.py -- sheet <clip>`, and `render_suit.py` are for reviewing changes. `art_extras/suit_v2/INTEGRATION.md` explains how to hook the suit up in game. Output goes to `temp/art_extras/unused_art/equipment/suit_v2`.

## Drop pod (`_asset-dump/droppod`)

`pod_layout.py` holds the measurements and `tune.json` holds import settings. Run `make_textures.py` and `build_pod.py` in Blender, then `import_pod.py` in Unreal. Output goes to `temp/art_extras/unused_art/vehicles/drop_pod`.

## Surface rocks (`_asset-dump/rocks`)

1. `make_moon_rocks.py -- --overwrite-cleaned` in Blender. This writes to `assets/art/terrain/surface_rocks`.
2. Copy the generated textures to `backup_pre_clean/textures`, then run `material/tile_textures.py` in Blender.
3. Run `clean_boulders.py` in Blender and copy the results from `clean/meshes` over the generated boulders.
4. In Unreal, run `unreal/import_moon_rocks.py`, `unreal/flatten_moon_rocks.py`, and then `material/rebuild_moon_rock.py`.

## Matter converter (`_asset-dump/converter_v2`)

Run `build_converter.py -- full` in Blender to model the tool, bake its textures, and export the 23 parts the game loads. Use `-- draft` for quick previews or `-- icon` to re-render only the inventory icon. Then run `import_converter.py` in Unreal and copy `out/icon.png` to `assets/art/equipment/matter converter/matter_converter_item.png`.

`OX` and `OZ` move the tool within the hand. `tune.json` sets surface brightness and glow. `ref.png` is the reference image and `hand.pkl` is the posed hand used in previews. `pie_converter.py` shows the tool in game lighting.

## Other folders

- `_asset-dump/helmet` and `_asset-dump/sky`: visor, crack, and sunshade scripts with their textures. The original reference images for `make_helmet.py` were already gone, so start from the saved `.blend` files and textures.
- `_asset-dump/matter converter`: the original tool's Blender file, textures, and export scripts.
- `_asset-dump/suit`: the rigged Blender file for the first suit.
- `_asset-dump/unreal`: Unreal import and material fix-up scripts.
- `world_setup`: scripts that set up the MoonWorld map, sky, and terrain materials.
- `legacy_raw`: older scripts and source images for items, terrain textures, the sky, and the first suit. These were in `assets/art/_raw`.

## Older finished art

The finished models and textures for the older art are still in Git history. To get them back, run `git restore --source=74d9163 --worktree -- assets/art`. Some older import scripts expect those files to be in `assets/art`.
