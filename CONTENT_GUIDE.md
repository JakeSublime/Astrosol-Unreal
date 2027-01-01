# Astrosol content guide

This guide explains how to add content to Astrosol by hand. Each section opens with a **Quick version** for when you only need a reminder, followed by a **Full guide** with the details. Everything here describes how the game loads and uses content today. `GAME_RULES.md` describes how the game plays.

## Contents

1. [Getting started](#getting-started)
2. [Common fields and icons](#common-fields-and-icons)
3. [Voxels and terrain materials](#voxels-and-terrain-materials)
4. [Ore spawning](#ore-spawning)
5. [Rock layers](#rock-layers)
6. [Items and held models](#items-and-held-models)
7. [Consumables](#consumables)
8. [Equipment](#equipment)
9. [Recipes](#recipes)
10. [UI screens](#ui-screens)
11. [Starting supplies](#starting-supplies)
12. [Sounds](#sounds)
13. [Controls](#controls)
14. [Walkthrough: from new ore to usable consumable](#walkthrough-from-new-ore-to-usable-consumable)
15. [Testing, logging, and troubleshooting](#testing-logging-and-troubleshooting)
16. [Systems built in C++](#systems-built-in-c)
17. [What still needs C++](#what-still-needs-c)

---

## Getting started

### Quick version

Content lives in JSON files under `assets/content`, one file per thing, and the folder decides what kind of thing it is. Settings live in `Config/*.cfg`. To add something, copy a similar JSON file, rename it, edit it, and restart play. Nothing needs compiling.

### Full guide

#### Where things live

| Folder or file | Holds |
| --- | --- |
| `assets/content/` | Game content as JSON. The game reads it at the start of every run. |
| `Config/*.cfg` | Settings: tuning numbers, switches, key binds, and the starting loadout. |
| `Content/Astrosol/` | Imported Unreal assets: meshes, materials, textures, icons, fonts. JSON refers to it as `/Game/Astrosol/`. |
| `assets/art/` | Source art and the PNG icons for voxels. |
| `assets/audio/` | Sound files (`.ogg`) the game loads directly. |
| `assets/source/` | Scripts and inputs that generate art. The game never loads from here. See `assets/source/README.md`. |
| `Source/Astrosol/` | C++ code. Needed only for new behavior. |
| `temp/game.log` | Errors from loading and play. |

The content folders:

| Path in `assets/content` | Kind of content |
| --- | --- |
| `Voxels/` | Terrain materials, ores, ice, bedrock, and air |
| `layers.json` | Host rock layers from the surface down |
| `Items/` | Carried things with no use of their own, such as ingots |
| `Consumables/` | Carried things the player uses up |
| `Equipment/` | Suits, tools, and upgrades |
| `Recipes/` | Crafting recipes |
| `UI/` | Screen templates |
| `UI/Objects/` | Screens for things that have no content file |

You can organize files into subfolders, for example `Items/Metals/`. The game scans every subfolder.

#### Ids and references

The file name without `.json` is the id. `Items/iron_ingot.json` has the id `iron_ingot`. Inside the game it is stored as `astrosol:iron_ingot`, and references accept either form.

- Use lowercase `snake_case`: letters, digits, and underscores.
- Ids must be unique across `Voxels`, `Items`, `Consumables`, and `Equipment`, including subfolders. The game loads those folders in that order, and files inside a folder in path order. The first file keeps the id and later ones are skipped.
- Recipes have their own ids, so `Recipes/water.json` and `Consumables/water.json` can coexist. UI templates also have their own ids.
- A reference to an id that does not exist, or whose file failed to load, causes the referring file to be skipped too.
- Keep the ids `air`, `bedrock`, `rock`, `regolith`, and `survival_suit`. Code or config refers to them by name.

#### JSON rules

- Use strict JSON: double quotes, no comments, no trailing commas.
- Write booleans as `true` or `false` and numbers without quotes.
- Misspelled or unknown fields are ignored without a warning. If an edit seems to do nothing, check the spelling first.
- An optional number written as something unreadable falls back to its default.
- Whole-number fields such as `tier`, `order`, and recipe counts drop any fraction.
- Save as UTF-8 with the `.json` extension. On Windows, make sure the file did not become `.json.txt`.

#### Config rules

```ini
; A comment. Lines starting with ; or # are ignored.
[mining]
mine_reach_m=6.0
beam_color=Color(0.04, 0.32, 1.0, 1)
```

- One `key=value` per line. Put comments on their own line, because text after a value becomes part of the value.
- Quotes around text are optional. Switches use `1` for on and `0` for off.
- Keys are shared across every cfg file. If two files use the same key, the later file wins. `[section]` headers mostly organize a file. They matter for `new_game.cfg` and the key groups in `controls.cfg`.
- Most colors are `Color(r, g, b, a)` with values from 0 to 1. `Config/ui.cfg` uses `"#RRGGBB"` or `"#RRGGBBAA"`.
- A missing or unreadable value falls back to the built-in default.
- The game reads only the cfg files listed in `AstrosolGameConfig.cpp`. A new cfg file is ignored until it is added there.
- Leave settings marked `PROTECTED FIX` alone unless you have read "Protected fixes" in `GAME_RULES.md`.

| File | Controls |
| --- | --- |
| `game.cfg` | Version label and world seed |
| `controls.cfg` | Key binds and mouse sensitivity |
| `new_game.cfg` | Starting supplies and equipment |
| `player.cfg` | Movement, gravity, falls, drains, crafting energy |
| `mining.cfg` | Mining energy, reach, placing, converter beam |
| `inventory.cfg` | Drop pod locker and stack handling |
| `ui.cfg` | Interface colors, fonts, sizes, and effects |
| `ores.cfg` | Ore rarity range, default depth curve, multiplier, and visibility |
| `world_generation.cfg` | Terrain shape, column depth, ore sites, craters, ice |
| `caves.cfg`, `rocks.cfg`, `dust.cfg`, `footprints.cfg` | Caves, surface rocks, airborne dust, boot prints |
| `sky.cfg`, `terrain_shadow.cfg`, `light.cfg` | Day length and sky, terrain shadows, flashlight |
| `suit.cfg`, `jump_jet.cfg` | Suit animation, wrist display, and minimap, jump jet rules |
| `temperature.cfg`, `radiation.cfg` | Heat and cold, radiation |
| `drop_pod.cfg` | The opening descent |
| `audio.cfg` | Sound volumes and timing |
| `debug.cfg` | Cheat menu limits |
| `machines.cfg` | Machine placing, grid range, suit plug, solar, and lights |
| `rooms.cfg` | Sealed-room size, oxygen fill, heat leak, and cube mining |
| `save.cfg` | Autosave interval and the save folder under `temp` |

#### Adding your first piece

1. Pick a unique id.
2. Copy a similar file in the right folder and rename it to `<id>.json`.
3. Edit `name`, `description`, and the other fields.
4. Give it an icon. Borrowing an existing icon is fine while testing.
5. Give the player a way to get it: a `spawn` block, a recipe, or a line in `Config/new_game.cfg`.
6. Stop play and start it again. Edits never apply to a run already in progress.
7. Check `temp/game.log` if it does not appear. See [Testing, logging, and troubleshooting](#testing-logging-and-troubleshooting).

The examples in this guide borrow art from existing content so that they work as written. Replace those paths with your own art.

---

## Common fields and icons

### Quick version

Every voxel, item, consumable, and piece of equipment has a `name`, a `description`, and an `icon`. Only `name` is required. Voxel icons are PNG files in `assets/art/voxels`, and other icons are Unreal textures in an `Icons` folder inside that thing's own folder.

### Full guide

#### Fields

| Field | Meaning | Allowed values | Default | Required |
| --- | --- | --- | --- | --- |
| `name` | Name shown to the player. | Any non-empty text | None | Yes |
| `group` | Recipes with the same group share one icon and are offered as alternatives. | Any text | None | No |
| `enabled` | `false` hides the recipe from crafting and keeps the file. | `true` or `false` | `true` | No |
| `station` | Which station offers the recipe. | `suit`, `retort`, `crafter`, or `furnace` | `suit` | No |
| `description` | Text in the details panel. | Any text | Empty | No |
| `icon` | Picture in slots, the hotbar, and recipes. | A PNG path or an Unreal texture path | Empty, slot shows no picture | No, but expected |
| `ui` | The screen this piece opens. See [UI screens](#ui-screens). | Object | None | No |
| `key` | Replaces the id taken from the file name. | `id` or `namespace:id` | The file name | No |

Write names in sentence case, such as `Native iron`. Write descriptions as two plain sentences: what it is, then what it is for. Leave `key` out unless the id must differ from the file name.

#### Icon paths

| Form | Example | Notes |
| --- | --- | --- |
| PNG file | `assets/art/voxels/regolith/regolith.png` | Relative to the project folder. Must end in `.png`. Loaded directly, no import needed. |
| Unreal texture | `/Game/Astrosol/Items/Supplies/Water/Icons/T_Icon_Water` | `/Game/` means the `Content` folder. Leave off `.uasset`. Adding `.T_Icon_Water` also works. |

Either form works for any kind of piece. The convention is PNG files for voxels and Unreal textures for everything else. Icons are drawn square.

#### Icon conventions

| Kind | Location | Name | Format and size |
| --- | --- | --- | --- |
| Voxel | `assets/art/voxels/<id>/` | `<id>.png` | PNG, 1024×1024, usually the terrain color texture |
| Item or consumable | `Content/Astrosol/Items/<Group>/<Name>/Icons/` | `T_Icon_<Name>` | 512×512 PNG with transparent background |
| Equipment | `Content/Astrosol/Equipment/<Name>/Icons/` | `T_Icon_<Name>` | 512×512 PNG with transparent background |

Keep the source image for an item at `assets/art/items/<group>/<id>/<id>_item.png`. Existing item groups are `Ingots`, `Metals`, `Powders`, `Rechargers`, `Sands`, and `Supplies`. Never put item icons in `Content/Astrosol/UI`, which is only for the interface itself.

#### Importing an icon into Unreal

1. In the Content Browser, create the folder, for example `Content/Astrosol/Items/Metals/ZincIngot/Icons`.
2. Drag the PNG into that folder and rename the asset to `T_Icon_ZincIngot`.
3. Open the texture. Set **Texture Group** to `UI` and **Compression Settings** to `UserInterface2D (RGBA)`.
4. Save the asset.
5. Right-click it and choose **Copy Reference** to get its path. Use only the `/Game/...` part.

#### Related settings

In `Config/ui.cfg`, `ui_slot_px` (72) sets the slot size and `ui_icon_share` (0.8) sets how much of the slot the icon fills.

#### Testing and troubleshooting

Open the cheat menu with F1, go to **Player**, and find the piece under **Give items**. Give yourself one and hover it in the inventory.

| Problem | Cause and fix |
| --- | --- |
| `missing required field name` | Add a non-empty `name`. |
| `duplicate id astrosol:...` | Another file already uses the id. Rename one. |
| `AstrosolUiIcons missing` | `icon` is empty or the path is wrong. Check spelling and that the asset is saved. |
| `AstrosolUiIcons png` | The PNG path is wrong. It must start at the project folder, such as `assets/art/...`. |
| `AstrosolUiIcons png decode` | The file is not a real PNG. Export it again as PNG. |
| Blurry or blocky icon | Use the UI texture settings above. |

---

## Voxels and terrain materials

### Quick version

A voxel is one kind of ground. Create a JSON file in `assets/content/Voxels` with a `kind`, a `mine_seconds`, and a `material` that points at a material instance based on `M_MoonTerrain`. Host rock appears in the world through `layers.json`, and ore appears through its own `spawn` block.

### Full guide

#### How it works

The terrain is smooth ground sampled once per meter. Each sample holds one voxel material, and neighboring materials blend at their edges.

Holding the mine key breaks the aimed voxel after `mine_seconds × converter_multiplier` seconds. Each break gives one of the `yields` item and costs `mine_seconds × mine_energy_scale` suit energy. The converter multiplier changes time only, so a faster tool costs the same energy.

Placing uses one of the selected voxel from the backpack, costs half the mining energy, and is instant. The converter must be equipped for both mining and placing.

#### Fields

All [common fields](#common-fields-and-icons) apply.

| Field | Meaning | Allowed values | Default | Required |
| --- | --- | --- | --- | --- |
| `kind` | What sort of ground this is. | `host`, `ore`, `ice`, `bedrock`, `air` | None | Yes |
| `material` | Look of the ground. | `/Game/...` path to a material instance | None | Yes, except for `air` |
| `material_slot` | Index in the terrain material table. | Whole number 0–255 | Lowest free slot | No, but recommended |
| `mine_seconds` | Seconds to mine with a normal converter. | Number above 0. `0` or less cannot be mined. | `0` | No, but set it |
| `placeable` | Whether the player can place it as terrain. | `true`, `false` | `true` for host, ore, ice; otherwise `false` | No |
| `yields` | What one break gives. | Any voxel, item, consumable, or equipment id, or `""` for nothing | Itself; nothing for air and bedrock | No |
| `spawn` | Where an ore appears. See [Ore spawning](#ore-spawning). | Object, ore only | None | No |
| `radioactive` | Stored flag with no effect yet. | `true`, `false` | `false` | No |
| `volatile` | Stored flag with no effect yet. | `true`, `false` | `false` | No |
| `airtight` | Whether this ground can seal a room. | `true`, `false` | `true`, except air and regolith | No |
| `heat_leak` | How quickly a wall of this material lets a room return to its resting temperature. Higher is faster. | Number 0 or more | `1` for solids, `0` for air | No |

| Kind | Behavior |
| --- | --- |
| `host` | Bulk rock. Appears only where `layers.json` lists it. |
| `ore` | Pockets inside host rock. Appears only with a `spawn` block. |
| `ice` | A thin sheet on the shaded floor of craters. Only one ice voxel is used, always in slot 1. |
| `bedrock` | The unmineable floor of the world. Only one is used, always in slot 2. It can never be placed. |
| `air` | Empty space. Needs no material. |

Things to know:

- `yields: ""` lets the player mine the voxel away without getting anything. The break takes the usual time and energy and works even with a full backpack. To make a voxel unmineable, set `mine_seconds` to `0`.
- If a voxel yields a different item, the player cannot place that voxel again unless they get it some other way.
- Existing mine times run from 1.5 for ice to 8 for the deepest rock. Most ores take 3.
- Always set `mine_seconds`. Leaving it out silently makes the voxel unmineable.
- Keep `air` and `bedrock` as the ids for those two. Only those exact ids are hidden from the cheat menu's item list.

#### Material slots

The terrain holds at most 256 materials. Slots 1 and 2 belong to ice and bedrock. Existing voxels use 0–24, so **25 is the next free slot**.

Explicit slots are claimed first, in alphabetical id order. If two voxels ask for the same slot, the later one is moved to a free slot and a warning is logged. Voxels without a slot then fill the gaps in alphabetical order. Set the slot yourself so that adding another voxel later does not shift it.

To list used slots in PowerShell from the project folder:

```powershell
Get-ChildItem assets\content\Voxels -Recurse -Filter *.json | ForEach-Object { $j = Get-Content $_.FullName -Raw | ConvertFrom-Json; [pscustomobject]@{ Slot = $j.material_slot; Id = $_.BaseName } } | Sort-Object Slot
```

#### Making a terrain material

Every terrain material is a material instance of `/Game/Astrosol/Materials/Masters/M_MoonTerrain`. The game adds new instances to the terrain automatically at startup, so you do not edit `MC_MoonLayers` or `M_MoonLayersBlend`.

| Asset | Location and name | Settings |
| --- | --- | --- |
| Material instance | `Content/Astrosol/Terrain/<Name>/Materials/MI_<id>` | Parent `M_MoonTerrain` |
| Color texture | `Content/Astrosol/Terrain/<Name>/Textures/T_<id>_A` | 1024×1024, seamless, Default compression, sRGB on |
| Normal texture | `.../Textures/T_<id>_N` | 1024×1024, Normalmap compression |
| Roughness texture | `.../Textures/T_<id>_R` | 1024×1024, Masks compression, sRGB off |
| Icon | `assets/art/voxels/<id>/<id>.png` | 1024×1024 PNG |

| Parameter | Meaning |
| --- | --- |
| `BaseColor` | Color texture |
| `Normal` | Normal map |
| `Roughness` | Roughness map |
| `TileSize` | Size of one texture repeat in centimeters. The default 400 is 4 m. |

1. Import the three textures into the new `Textures` folder and apply the settings above.
2. Right-click an existing instance such as `MI_native_iron`, choose **Duplicate**, rename the copy, and move it to the new `Materials` folder.
3. Open the copy, assign your textures, and save.

`Content/Astrosol/Terrain/Graphite` and `NativeGold` already hold unused materials you can try.

#### Example: a new host rock

1. Create the material as above, or borrow one as this example does.
2. Save this file.
3. Add the voxel to `layers.json`. See [Rock layers](#rock-layers).
4. Restart play.

File: `assets/content/Voxels/example_shale.json`

```json
{
  "name": "Shale",
  "description": "Thin layered rock. Use it for building.",
  "icon": "assets/art/voxels/dark_basalt/dark_basalt.png",
  "kind": "host",
  "mine_seconds": 3,
  "placeable": true,
  "yields": "example_shale",
  "radioactive": false,
  "volatile": false,
  "material": "/Game/Astrosol/Terrain/DarkBasalt/Materials/MI_dark_basalt",
  "material_slot": 25
}
```

#### Related settings

| Setting | File | Effect |
| --- | --- | --- |
| `mine_energy_scale` (0.1) | `mining.cfg` | Energy per second of base mine time |
| `mine_reach_m` (6) | `mining.cfg` | Mining and placing reach in meters |
| `place_cooldown` (0.05) | `mining.cfg` | Seconds between placements |
| `footprint_materials` | `footprints.cfg` | Comma-separated voxels that take boot prints. Use the full `astrosol:<id>` form here. |
| `ice_min_radius`, `ice_volume_fraction` | `world_generation.cfg` | Crater ice. Marked as a protected fix. |
| `column_depth`, `bedrock_thickness` | `world_generation.cfg` | Depth of the world and its floor |

#### Testing and troubleshooting

Give yourself the voxel from the cheat menu, put it on the hotbar, and place it. Then mine it back to check its look, time, and yield.

| Problem | Cause and fix |
| --- | --- |
| `unknown kind` | Use one of the five kinds. |
| `missing required field material` | Add `material`. |
| `unknown yield` | The `yields` id is wrong or that file failed to load. |
| `material_slot is outside 0..255` | Pick a slot in range. |
| `wants slot N already used by` | Pick a free slot. |
| `AstrosolTerrainCollection missing material` | Wrong path, or the path is a full Material. It must be a material instance. |
| Cannot mine it | `mine_seconds` is missing or 0, the backpack is full, or suit energy is too low. |
| Never appears in the world | Add host rock to `layers.json` or give ore a `spawn` block. |

---

## Ore spawning

### Quick version

Add a `spawn` block with `min_depth`, `max_depth`, and `rarity` (1 rarest to 10 most common) to a voxel whose `kind` is `ore`. The ore then forms pockets in that depth range wherever the host layer allows ores. To tie an ore to one rock layer, match its depths to that layer.

### Full guide

#### How it works

The world is divided into cubes called ore sites, 10 m on a side. For each ore and each site:

1. The depth below the local surface must lie between `min_depth` and `max_depth`.
2. The host layer at that depth must allow ores.
3. The site is kept with a chance of `rarity share × curve percent × ore_spawn_multiplier`, up to 100%.
4. Inside a kept site, 3D noise picks which voxels become ore, forming small pockets.

If several ores claim the same voxel, one is chosen at random.

Ores are tied to depth only. There is no field that names a host rock.

#### Fields

These go inside `spawn`.

| Field | Meaning | Allowed values | Default | Required |
| --- | --- | --- | --- | --- |
| `min_depth` | Shallowest depth in meters. | Number | None | Yes |
| `max_depth` | Deepest depth in meters. | Number above `min_depth` | None | Yes |
| `rarity` | How often it spawns. Higher is more common. | Number 1–10, decimals allowed | None | Yes |
| `curve` | Chance by depth. | List of `[depth, percent]` pairs | Automatic peak | No |
| `salt` | Shifts this ore's pattern. | Positive whole number | Derived from the id | No |
| `order` | Position in the ore list. | Whole number | `1000` | No |

#### Rarity

`rarity` runs from 1 to 10 and accepts decimals such as `6.5`. **Higher is more common.** 10 is the most common and 1 is the rarest. Each step down makes an ore about 20% scarcer, so an ore at 10 appears seven times as often as one at 1.

With the default settings, this share of sites holds the ore at its best depth:

| `rarity` | Sites with this ore |
| --- | --- |
| 10 | 30.0% |
| 8 | 19.5% |
| 6 | 12.6% |
| 4 | 8.2% |
| 2 | 5.3% |
| 1 | 4.3% |

Existing ores for comparison: cristobalite 10, native iron 9, native copper 5.8, thorite 4.2, diamond 2.6, wolframite 1. A missing rarity, text, or a number outside 1–10 skips the voxel. The old `site_span` field is ignored and logged.

`order` does not give an ore priority. It only changes which ore wins when two overlap. Leave `salt` out for new ores. Two ores with the same salt land on the same sites.

#### Depth curves

The percent scales the chance from 0 to 100. Values between points blend in a straight line. Existing curves peak at 42 or less, which leaves room to raise one further. Native iron falls from 34 to 12 through layer 1, native copper rises from 12 to 34, and cristobalite stays at 42.

| Points given | Result |
| --- | --- |
| None | 6% at `min_depth`, 20% in the middle, 6% at `max_depth` |
| 1 | The voxel is rejected. |
| 2 | A 20% peak is inserted halfway between them. |
| 3 or more | Used exactly as written. |

List points from shallow to deep. Outside the first and last point the chance is 0. For an even spread, use three points with the same percent, because two points get a peak added.

#### Example

This ore is most common near the top of the breccia layer and thins out with depth.

File: `assets/content/Voxels/example_graphite.json`

```json
{
  "name": "Graphite",
  "description": "Soft black carbon. Useful for testing ore spawns.",
  "icon": "assets/art/voxels/dark_basalt/dark_basalt.png",
  "kind": "ore",
  "mine_seconds": 3,
  "material": "/Game/Astrosol/Terrain/Graphite/Materials/MI_graphite",
  "material_slot": 26,
  "spawn": {
    "min_depth": 5,
    "max_depth": 250,
    "rarity": 6.5,
    "curve": [[5, 25], [80, 15], [250, 3]]
  }
}
```

#### Related settings

| Setting | File | Effect |
| --- | --- | --- |
| `ore_rarity_10_percent` (37.5) | `ores.cfg` | Percent of sites open to a rarity 10 ore, before the curve |
| `ore_rarity_1_percent` (5.36) | `ores.cfg` | The same for a rarity 1 ore |
| `ore_curve_edge_percent` (12) | `ores.cfg` | Edge chance of the automatic curve |
| `ore_curve_peak_percent` (36) | `ores.cfg` | Peak chance of automatic and two-point curves |
| `ore_spawn_multiplier` (6) | `ores.cfg` | Multiplies every ore's chance. 0 or more, with no upper limit. |
| `ore_visibility` (0.80) | `ores.cfg` | 0.1–1. How much ore shows in its host rock. 1 is pure ore. |
| `ore_site_size` (8) | `world_generation.cfg` | Side of one ore site in meters |
| `ore_pocket_period` (3) | `world_generation.cfg` | Scale of the pocket noise. Higher gives larger pockets. |
| `ore_pocket_threshold` (0.74) | `world_generation.cfg` | 0–1. Lower fills more of each site with ore. |
| `world_seed` | `game.cfg` | A fixed seed keeps ore in the same places between runs. |

These settings affect every ore at once. For far more ore, raise `ore_spawn_multiplier` until every site holds ore, then lower `ore_pocket_threshold` to fill those sites.

#### Testing and troubleshooting

While testing, set `"rarity": 10` and a flat curve such as `[[5, 100], [100, 100], [250, 100]]`. Fix `world_seed`, turn on **Instant mine** in the cheat menu, and dig down. The **Info overlay** on the Debug tab shows your depth and the aimed target. Caves also expose ore on their walls.

| Problem | Cause and fix |
| --- | --- |
| `spawn is missing min_depth or max_depth` | Add both numbers. |
| `spawn.rarity must be a number` | Give an unquoted number from 1 to 10. |
| `spawn.site_span is no longer used` | Remove `site_span`. |
| `ore curve needs two points or more` | Add points or remove `curve`. |
| `spawn.curve point is not [depth, percent]` | Write each point as a two-number list. |
| Ore never appears | Check that `kind` is `ore`, the range overlaps a layer with ores on, `max_depth` is above `min_depth`, and the curve covers the range. The top 5 m and everything below 1750 m have ores off. |

---

## Rock layers

### Quick version

`assets/content/layers.json` lists host rock from the surface down. Each entry names a host voxel and the depth where it ends. The last entry continues to bedrock.

### Full guide

#### How it works

Depth is measured in meters down from the ground surface at that spot, so layers follow hills and craters. Each layer starts where the one above ends. The look of two layers blends over 1 m at the join. The same host voxel may appear in more than one layer.

#### Fields

The file has one `layers` list. Each entry has:

| Field | Meaning | Allowed values | Default | Required |
| --- | --- | --- | --- | --- |
| `voxel` | Host rock for this layer. | Id of a voxel with `kind` `host` | None | Yes |
| `end_depth` | Depth in meters where the layer ends. | Number greater than the previous entry | `0` | Yes |
| `ores` | Whether ores may spawn here. | `true`, `false` | `true` | No |

A bad entry is skipped and logged, and the next valid layer fills its place.

Current layers: regolith to 5 m (no ores), breccia 250, basalt 500, dark basalt 750, gabbro 1000, norite 1250, pyroxenite 1500, peridotite 1750, hot peridotite 2000 (no ores).

#### Example: insert a layer

To put the shale from the voxel example between 100 and 150 m, split the breccia entry in `assets/content/layers.json`:

```json
{
  "layers": [
    { "voxel": "regolith", "end_depth": 5, "ores": false },
    { "voxel": "breccia", "end_depth": 100 },
    { "voxel": "example_shale", "end_depth": 150 },
    { "voxel": "breccia", "end_depth": 250 }
  ]
}
```

Keep the remaining entries below these. If you move a boundary, update the `spawn` depths of ores that belong to those layers, since ores do not follow layers on their own.

#### Related settings

`column_depth` (2000) in `Config/world_generation.cfg` sets where bedrock begins. `bedrock_thickness` (3) sets how thick it is.

#### Testing and troubleshooting

Use **Instant mine** and the **Info overlay** to dig to the new layer. For a quick look, temporarily make it the first layer.

| Log message (`AstrosolContent layers`) | Fix |
| --- | --- |
| `layers.json is missing or invalid` | Restore the file or fix its JSON. |
| `is not a known host` | Check the id and that the voxel's `kind` is `host`. |
| `is not below the previous end` | Make each `end_depth` larger than the one before. |
| `has no voxel` | Add `voxel`. |

---

## Items and held models

### Quick version

An item is something the player carries and crafts with. A file in `assets/content/Items` needs only the common fields. Add a `held` block to show a 3D model in the player's hand when the item is selected on the hotbar.

### Full guide

#### How it works

The backpack has 30 slots. Each item takes one slot and stacks without limit. The 9 hotbar slots are shortcuts to backpack stacks: hover a stack in the inventory and press 1–9. Items do nothing on their own. They serve as mining drops and recipe ingredients.

#### Fields

| Field | Meaning | Allowed values | Default | Required |
| --- | --- | --- | --- | --- |
| Common fields | See [Common fields and icons](#common-fields-and-icons). | | | `name` only |
| `held` | Model shown in the hand. | Object | None | No |
| `held.meshes` | Folder of static meshes. | `/Game/...` folder path | None | Yes, inside `held` |
| `held.size_cm` | Length of the model's longest side in the hand. | Number above 0 | None | Yes, inside `held` |
| `held.offset` | Shift of the model's center from the palm, in cm. | `[forward, right, up]` | `[0, 0, 0]` | No |

Leave `placeable` off ordinary items. A `machine` block makes the item placeable as a machine. A `build` block makes the item placeable as a 1 m cube, a door, a ladder, or a gas line.

| Field | Meaning | Allowed values | Default | Required |
| --- | --- | --- | --- | --- |
| `machine.kind` | Machine behavior. | `crafter`, `furnace`, `generator`, `solar`, `battery`, `light`, `cable`, `tank`, `oxygenator`, `thermal`, `storage` | None | Yes, inside `machine` |
| `machine.station` | Recipe station this machine offers. | `crafter` or `furnace` | The kind | No |
| `machine.tier` | Highest recipe tier this machine can use. | 0–4 | `0` | No |
| `machine.suit_plug` | `true` lets the machine screen offer Power from suit when the grid cannot power it. Suit power stays on only while that screen is open. | `true` or `false` | `false` | No |
| `machine.power_draw` | Grid load while the machine is working. | Number 0 or more | `0` | No |
| `machine.power_make` | Grid generation. | Number 0 or more | `0` | No |
| `machine.battery_capacity` | Charge a battery can hold. | Number 0 or more | `0` | No |
| `machine.fuel_slots` | Fuel slots on a generator. | Whole number | `0` | No |
| `machine.fuel_a`, `machine.fuel_b` | The two fuel ids a generator burns together. | Item ids | None | No |
| `machine.fuel_seconds` | Seconds one fuel pair burns. | Number above 0 | `60` | No |
| `machine.size_cm` | Fallback box size when `mesh` is missing. | `[x, y, z]` | `[80, 80, 80]` | No |
| `machine.color` | Fallback box color when `mesh` is missing. | `#RRGGBB` | Gray | No |
| `machine.mesh` | Static mesh shown when the machine is placed. | `/Game/.../SM_Name` | None | No |

| Field | Meaning | Allowed values | Default | Required |
| --- | --- | --- | --- | --- |
| `build.kind` | Building piece. | `cube`, `door`, `ladder`, or `pipe` | None | Yes, inside `build` |
| `build.airtight` | Whether the placed piece can seal a room. A door seals only while closed. | `true`, `false` | `true` | No |
| `build.heat_leak` | How quickly this piece lets a room return to its resting temperature. | Number 0 or more | `1` | No |
| `build.size_cm` | Placed size. Cubes are 1 m. | `[x, y, z]` | `[100, 100, 100]` | No |
| `build.color` | Fallback box color when `mesh` is missing. | `#RRGGBB` | Gray | No |
| `build.mesh` | Static mesh shown when the piece is placed. | `/Game/.../SM_Name` | None | No |

#### Example

File: `assets/content/Items/example_glass.json`

```json
{
  "name": "Glass",
  "description": "Clear glass fused from silica. Used in visors and lamps.",
  "icon": "/Game/Astrosol/Items/Sands/SilicaSand/Icons/T_Icon_SilicaSand"
}
```

Then give the player a source, such as a recipe in [Recipes](#recipes) or a line in [Starting supplies](#starting-supplies).

#### Held models

When the selected hotbar item has a `held` block, the right hand raises its model. Any item or consumable can have one. Voxels and equipment ignore it.

- Every static mesh directly inside the `meshes` folder is loaded and assembled in place. Subfolders are ignored. Keep each model's parts in their own folder.
- The game centers the model on its bounds and scales it to `size_cm`, so the exported size does not matter.
- The model's +Z points up and its +Y side faces the camera. Put labels on the +Y side in Unreal. In Blender's default glTF export that is the -Y side, which faces you in front view.
- There is no rotation field. Rotate the model in your 3D tool before export.
- Existing items use `size_cm` 13–17 and offsets near `[2, -1.5, 5]`.
- A plain item with a model hides the converter, but the mine key still mines. Consumables block mining while held.

#### Making a held model

| Asset | Location and name |
| --- | --- |
| Source model | `assets/art/items/<group>/<id>/<id>.glb` |
| Static meshes | `Content/Astrosol/Items/<Group>/<Name>/Meshes/SM_<Name>` |
| Materials | `.../<Name>/Materials/MI_<Name>` |
| Textures | `.../<Name>/Textures/T_<Name>_A`, `_N`, `_R` |
| Icon | `.../<Name>/Icons/T_Icon_<Name>` |

1. Model the item upright with its front facing -Y in Blender. Apply transforms.
2. Export as `.glb` (or `.fbx`).
3. Drag the file into the `Meshes` folder in the Content Browser. Move imported materials and textures into their own folders so `Meshes` holds only static meshes.
4. Existing items use instances of `M_OpaquePBR` (`BaseColor`, `Normal`, `Roughness`, `Metallic`) and `M_Glass` from `Content/Astrosol/Materials/Masters`. Simple materials from the import also work.
5. Save all assets and point `held.meshes` at the folder.

#### Related settings

`Config/inventory.cfg` controls stack splitting and moving. Backpack size is fixed at 30 in code. Changing `backpack_slots` in `player.cfg` only logs a warning.

#### Testing and troubleshooting

Give yourself the item, assign it to the hotbar, select it, and look at the hand. Adjust `offset` a centimeter at a time, restarting play after each change.

| Problem | Cause and fix |
| --- | --- |
| `held is missing meshes or size_cm` | Both are required. The whole item is skipped. |
| `held is not an object` | Wrap the held fields in `{ }`. |
| `No meshes in ...` | Point at the folder, not at one mesh, and keep meshes out of subfolders. |
| Model faces sideways or away | Rotate it in the source file and reimport. |

---

## Consumables

### Quick version

A consumable is an item that restores one survival stat when used. Put it in `assets/content/Consumables` with `use` and `use_amount`. Add a `held` block so it shows in the hand.

### Full guide

#### How it works

The player uses a consumable by selecting it on the hotbar and pressing the mine key, with the **Use** button in the details panel, or from the middle-click menu. Each use consumes one immediately. Every stat runs from 0 to 100, and anything restored past 100 is lost. A consumable is used up even when the stat is already full.

#### Fields

All [item fields](#items-and-held-models), including `held`, apply.

| Field | Meaning | Allowed values | Default | Required |
| --- | --- | --- | --- | --- |
| `use` | Stat restored. | One value from the table below | None | Yes |
| `use_amount` | Points restored per use. | Number above 0 | None | Yes |

| `use` | Restores | Wrist display |
| --- | --- | --- |
| `health` | Health | Health |
| `hunger` | Food | FOOD |
| `thirst` | Water | WATER |
| `oxygen` | Oxygen | O2 |
| `energy` | Suit energy | POWER |
| `suit_integrity` | Suit integrity | SUIT |
| `hydrogen` | Jump jet fuel, as a percent of the tank | H2 |

Most existing consumables restore 40. The pale ration restores 15 food. A `use_amount` of 0 or less loads, but using it destroys the item with no effect.

#### Example

File: `assets/content/Consumables/example_trail_bar.json`

```json
{
  "name": "Trail bar",
  "description": "A dense snack bar. Eat it to restore some food.",
  "icon": "/Game/Astrosol/Items/Supplies/EmergencyRation/Icons/T_Icon_EmergencyRation",
  "held": {
    "meshes": "/Game/Astrosol/Items/Supplies/EmergencyRation/Meshes",
    "size_cm": 12,
    "offset": [2.0, -1.5, 5.0]
  },
  "use": "hunger",
  "use_amount": 20
}
```

#### Related settings

| Setting | File | Effect |
| --- | --- | --- |
| `hunger_drain` (0.075), `thirst_drain` (0.11), `oxygen_drain` (0.175) | `player.cfg` | Points lost per second. Divide `use_amount` by the drain to get seconds of supply. 40 oxygen lasts about 4 minutes. |
| `sprint_drain_multiplier` (1.5) | `player.cfg` | Faster drain while sprinting |
| `inventory_use_from_container` (1) | `inventory.cfg` | Allows use straight from a container |
| `mine`, `inventory_menu` | `controls.cfg` | Keys that use consumables |

#### Testing and troubleshooting

In the cheat menu's **Stats** tab, lower the stat, then use the item and watch the value.

| Problem | Cause and fix |
| --- | --- |
| `unknown use` | Use one of the seven values. |
| `missing required field use_amount` | Add the number. |
| `has no use kind or restore amount` | Set `use_amount` above 0. |
| Cannot be used | The file is in `Items` instead of `Consumables`. |

#### Limits

One consumable restores one stat. Timed effects, cures for radiation or temperature, and custom use animations need C++.

---

## Equipment

### Quick version

Equipment goes in `assets/content/Equipment` with a `slot` of `suit`, `tool`, or `upgrade`. A tool sets mining speed. A suit sets jump jet performance and the inventory screen. Upgrades load but cannot be equipped yet.

### Full guide

#### Fields

All [common fields](#common-fields-and-icons) apply. Equipment has no `held` block.

| Field | Slot | Meaning | Allowed values | Default | Required |
| --- | --- | --- | --- | --- | --- |
| `slot` | All | Where it is worn. | `suit`, `tool`, `upgrade` | None | Yes |
| `converter_multiplier` | tool | Multiplies mining time. Lower is faster. | Number above 0 | `1` | No |
| `jet_burn_seconds` | suit | Seconds of continuous thrust. `0` means no jet. | Number 0 or more | `0` | No |
| `jet_thrust` | suit | Upward push in m/s². | Number above gravity (5) | `0` | Set if the jet is on |
| `jet_max_climb_speed` | suit | Fastest climb in m/s. | Number above 0 | `0` | Set if the jet is on |
| `hydrogen_tank_seconds` | suit | Seconds of thrust in a full tank. | Number above 0 | `0` | Set if the jet is on |
| `suit_thermal_insulation` | suit | Stored, no effect yet. | Number | `0` | No |
| `suit_radiation_resistance` | suit | Stored, no effect yet. | Number | `0` | No |

#### Tools

Any `tool` works as a matter converter and enables mining and placing. The player equips one by picking it up in the inventory and clicking the Converter slot. `converter_multiplier` 0.5 halves mining time for terrain and rocks. Energy cost and placing are unchanged. Every tool shows the same converter model.

#### Suits

- For now a suit can only be equipped through `suit=` in `Config/new_game.cfg`. Players will take off and swap suits only inside a room pressurized with oxygen. Those rooms can hold oxygen now, and the suit still stays on.
- Net lift is `jet_thrust − gravity`. The survival suit has 9 − 5 = 4 m/s². Set all four jet fields together.
- The suit's `ui` block decides what Tab opens. Without one, the `crafter` template is used.
- Every suit uses the same `SuitV2` body model.
- Keep `survival_suit`. The jump jet falls back to it when no suit is worn.

#### Upgrades

The inventory shows three upgrade slots, but nothing can be put in them yet.

#### Examples

File: `assets/content/Equipment/example_fast_converter.json`

```json
{
  "name": "Tuned matter converter",
  "description": "A recalibrated plasma tool. It cuts twice as fast.",
  "icon": "/Game/Astrosol/Equipment/MatterConverter/Icons/T_Icon_MatterConverter",
  "slot": "tool",
  "converter_multiplier": 0.5
}
```

File: `assets/content/Equipment/example_scout_suit.json`

```json
{
  "name": "Scout suit",
  "description": "A light suit with a stronger jump jet. Built for long crossings.",
  "icon": "/Game/Astrosol/Equipment/SuitV2/Icons/T_Icon_Suit",
  "slot": "suit",
  "jet_burn_seconds": 5,
  "jet_thrust": 11,
  "jet_max_climb_speed": 6,
  "hydrogen_tank_seconds": 90,
  "ui": { "template": "crafter", "overrides": { "title": "Scout suit", "accent": "#6FD3E0" } }
}
```

#### Art

Store equipment assets in `Content/Astrosol/Equipment/<Name>/` with the usual `Icons`, `Materials`, `Meshes`, and `Textures` folders. Only the icon is chosen in JSON.

#### Related settings

`Config/jump_jet.cfg`: `jet_starts_on`, `jet_recharge_rate` (0.25), `jet_unlock_share` (0.5), `jet_air_control`, `jet_steer_air_control`. `gravity` in `player.cfg` opposes thrust. `Config/mining.cfg` holds beam settings.

#### Testing and troubleshooting

Set the piece as `tool=` or `suit=` in `new_game.cfg`. For a tool, time a dig. For a suit, press C, jump, and hold Space.

| Problem | Cause and fix |
| --- | --- |
| `unknown slot` | Use `suit`, `tool`, or `upgrade`. |
| `converter_multiplier must be a number above 0` | Use a positive number, or leave the field out for 1. |
| Jet does not lift | `jet_thrust` is at or below gravity, or `jet_max_climb_speed` is 0. |
| `Hydrogen tank capacity ... is not usable` | Set `hydrogen_tank_seconds` above 0. |

---

## Recipes

### Quick version

A recipe in `assets/content/Recipes` turns `inputs` into `outputs` over `seconds`. Only tier 0 recipes are craftable in normal play. The recipe's icon is built from its outputs.

### Full guide

#### How it works

The suit crafter sits beside the backpack. It lists every recipe at or below its tier, which is 0 in normal play.

- The queue holds 8 jobs. Each craft in a batch is one job.
- Ingredients come from the backpack and are taken when the job starts. Clicking a job that has not started cancels it at no cost. A started job cannot be cancelled.
- A running job uses suit energy and advances in quarter-second steps. It pauses when energy runs out.
- A job waits if ingredients are missing or the player is holding a stack on the cursor.
- If the outputs do not fit in the backpack, the finished job waits for space.

#### Fields

| Field | Meaning | Allowed values | Default | Required |
| --- | --- | --- | --- | --- |
| `name` | Name shown in the crafter. | Any non-empty text | None | Yes |
| `inputs` | Ingredients consumed. | `{ "id": count }` with at least one entry, counts 1 or more | None | Yes |
| `outputs` | Products made. | Same form as `inputs` | None | Yes |
| `seconds` | Time for one craft. | Number 0 or more | `0` (instant) | No, but set it |
| `tier` | Lowest crafter tier that can use it. | 0–4 | `0` | No |
| `category` | Crafter tab. | Any text | None, shown under All only | No |
| `description` | Text in the details panel. | Any text | Empty | No |
| `order` | Sort position within a tier. Lower comes first. | Whole number | `1000` | No |
| `key` | Replaces the id from the file name. | Text | File name | No |

Recipes take no `icon` or `ui`.

| `tier` | 0 | 1 | 2 | 3 | 4 |
| --- | --- | --- | --- | --- | --- |
| Name | Survival | Basic | Intermediate | Advanced | Ultimate |

**Categories.** Tabs appear in the order Survival, Materials, Power, Deployables. Metals belong in Materials. Use Deployables for storage, crafters, and other placeable objects. Any other name adds a new tab after those, alphabetically. A tab is hidden when it has no available recipes. Spell a category the same way every time, and keep the number of tabs small because the row does not wrap.

**Groups.** Give alternative recipes for one product the same `group`, such as `electrolyte`. The crafter shows one icon, lists the options with "or" between them, and hides options above its tier. It uses the first affordable option in sort order and moves through the rest when crafting more than one option allows. Clicking an option limits crafting to it, and clicking again returns to automatic. Give grouped recipes the same name and category.

**Disabled recipes.** Sands from basalt and deeper rock, and the recipes that use them, have `"enabled": false`.

**Order.** Recipes sort by tier, then `order`, then id. Existing tier 0 recipes use 0–1 for basics, 10s for sands, 20s for metals, 30s for electrolyte, and 40s for crafted gear.

**Icons.** One output fills the tile. Two outputs overlap with the first in front. Three or more form a small grid. List the main product first.

**Search** matches the recipe name, category, and output names.

#### Example

This uses the glass from the items example.

File: `assets/content/Recipes/example_glass.json`

```json
{
  "name": "Glass",
  "description": "Fuses silica sand into a pane of glass.",
  "category": "Materials",
  "tier": 0,
  "seconds": 6,
  "order": 15,
  "inputs": { "silica_sand": 2 },
  "outputs": { "example_glass": 1 }
}
```

For a second way to make the same product, add another file with a distinct name, such as `Glass from regolith` in `glass_from_regolith.json`. For byproducts, list more outputs: `{ "nickel_powder": 2, "iron_ingot": 2 }`.

For balance, existing recipes smelt 5 ore into 2 ingots in 10 s, grind 2 rock into 1 sand in 5 s, and take up to 30 s at high tiers.

#### Related settings

`craft_energy_per_sec` (0.1) in `Config/player.cfg` sets energy use. The queue length is fixed at 8 in code, and changing `craft_queue_slots` only logs a warning. `inventory_search` in `controls.cfg` sets the search key.

#### Testing and troubleshooting

Give yourself ingredients from the cheat menu. On the **Player** tab raise **Crafter** to reach higher tiers, and on the **Stats** tab turn on **Instant craft**.

| Problem | Cause and fix |
| --- | --- |
| `unknown input` or `unknown output` | The id is wrong or its file failed to load. Look for an earlier error. |
| `inputs is missing or is not an object` | Use `{ "id": 2 }` braces. |
| `has a bad entry` or `count ... is below 1` | Counts must be unquoted numbers of 1 or more. |
| `bad tier` | Use 0–4. |
| `duplicate recipe id` | Rename one recipe file. |
| Recipe is missing | Its tier is above the crafter's, or a search or filter hides it. |
| Job stays waiting | Free a backpack slot, put down the held stack, or restock ingredients. |

#### Limits

The suit crafter is the only crafter. Machine-specific recipes, unlocks, and fuel costs need C++.

---

## UI screens

### Quick version

Inventory, storage, and machine screens are assembled from blocks listed in JSON. A template in `assets/content/UI` describes a layout, and a `ui` block on an object picks a template and adjusts it. Colors, fonts, and sizes come from `Config/ui.cfg`.

### Full guide

#### How it works

Every screen has a header, up to three columns, and a footer of key hints. Each column stacks blocks from top to bottom. The frame scales down if it is too large for the window.

Two things open screens today:

- **Tab** opens the screen of the equipped suit, or the `crafter` template if the suit has none.
- **A container** opens the screen for the id it was given in C++, or the `storage` template. The drop pod locker uses `drop_pod_locker`.

Other content files accept a `ui` block, but nothing opens it yet. To try out a layout, attach it to the suit or the locker.

Included templates are `crafter`, `storage`, and `machine`. `machine` is a sample that no object uses yet.

#### Template fields

Save a template as `assets/content/UI/<id>.json`. All fields are optional.

| Field | Meaning | Allowed values | Default |
| --- | --- | --- | --- |
| `title` | Header title, shown in capitals. | Text | Container name, or `Inventory` |
| `subtitle` | Badge beside the title. | Text, or `{tier}` for the crafter tier | No badge |
| `accent` | Highlight color. | `"#RRGGBB"` or `"#RRGGBBAA"` | `ui_accent_color` |
| `left`, `middle`, `right` | Blocks in each column. | List of blocks | Empty, column hidden |

#### Object `ui` fields

| Field | Meaning | Allowed values | Default |
| --- | --- | --- | --- |
| `use_shared` | Build the screen from blocks. | `true`, `false` | `true` |
| `template` | Template to start from. | Template id | `crafter` for suits, `storage` for containers |
| `overrides` | Replaces template fields. A column given here replaces that whole column. | Any template fields | None |
| `add` | Extra blocks appended to columns. | List of blocks, each with optional `region` | None |
| `widget` | Custom screen class when `use_shared` is `false`. | `/Game/...` widget path or C++ class name | None |

`region` is `left`, `middle`, or `right` and defaults to `middle`.

For something without a content file, create `assets/content/UI/Objects/<id>.json` containing `{ "ui": { ... } }`. Files must sit directly in `Objects`.

#### Blocks

Every block has a `type`. Most show `label`. `width` (0–1200 pixels) widens the block's column.

| `type` | Shows | Fields and defaults |
| --- | --- | --- |
| `grid` | Inventory slots with a fill count | `bind`: `backpack` (default) or `container`. `columns`: 1–12, default 6. `max_rows`: 1–12 visible before scrolling, default 5. |
| `equipment` | Suit, converter, and upgrade slots with an integrity bar | `label`, default `Equipment` |
| `transfer` | Take all and Store all buttons | None |
| `recipes` | Search, filter, category tabs, recipe grid | `columns`: 1–12, default 7. `label`, default `Crafting`. |
| `queue` | Craft queue and progress | `label`, default `Queue` |
| `details` | Selected item or recipe, with Use and Craft buttons | `label`, default `Details` |
| `progress` | Thin bar with a number | `bind` required. `max`, default 100. `unit`. |
| `gauge` | Framed bar that turns orange at 30% and red at 15% | Same as `progress` |
| `readout` | Label and number | `bind` required. `unit`. |
| `switch` | On/off toggle | `bind` required. `action`, default same as `bind`. |
| `button` | Push button | `action` required. `label`. |
| `tabs` | Tabbed pages | `tabs`: list of `{ "label": "...", "blocks": [...] }` |
| `heading` | Section heading | `label` |
| `text` | Wrapped paragraph | `label`. Optional `bind` reads a live string. |

Layout rules:

- A column is as wide as its widest block. Without any sized block it is 320 pixels, or `ui_details_width_px` for the right column. Content wider than the column is cut off.
- Columns are `ui_body_height_px` tall. `recipes`, `details`, and `tabs` stretch to fill spare height. Other blocks that overflow are cut off.
- Include `details` with `recipes`, because the Craft button is in the details panel.
- Use each of `recipes`, `queue`, and `details` at most once per screen.
- `unit` is appended directly, so include a space if you want one: `" C"`.
- Tabs can nest three levels deep.

#### Values and actions

| `bind` | Value |
| --- | --- |
| `suit.health`, `suit.hunger`, `suit.thirst`, `suit.oxygen`, `suit.energy`, `suit.integrity`, `suit.hydrogen` | 0–100 |
| `suit.dose` | Radiation dose, 0–100 |
| `suit.rads` | Radiation in rads per second |
| `suit.core_temp` | Body temperature, °C |
| `world.temp` | Outside temperature, °C |
| `world.altitude` | Elevation in meters |
| `craft.progress` | Current craft, 0–100 |
| `craft.queued` | Jobs queued, 0–8 |
| `power.generation`, `power.load` | Open machine grid generation and load |
| `power.storage` | Open machine grid battery fill, 0–100 |
| `power.cables` | Cables on the open machine grid |
| `machine.powered` | 1 when the open machine has grid power or suit power |
| `room.cells` | Air cells in the open oxygenator's room |
| `room.volume` | Room volume in m³ |
| `room.oxygen` | Oxygen now in the room, in m³ |
| `room.temp` | Room temperature, °C |
| `room.status` | Text: Searching, Enclosed space, or Open space |
| `room.reason` | Text: why the space is still searching, enclosed, or open |

| Switch `bind` | Toggles |
| --- | --- |
| `suit.climate` | Climate control |
| `suit.flashlight` | Flashlight switch, even without power |
| `suit.jump_jet` | Jump jet |
| `machine.suit_power` | Power the open crafter or furnace from the suit |

| `action` | Does |
| --- | --- |
| `close` | Closes the screen |
| `take_all` | Moves everything from the container to the backpack |
| `store_all` | Moves everything from the backpack to the container |

Switch names also work as button actions. Gauges warn when low, so use `progress` for values like `suit.dose` where high is bad.

#### Example: a field kit screen

1. Save the template.
2. Point a suit at it with `"ui": { "template": "example_field_kit" }`, or temporarily change the template in `Equipment/survival_suit.json`.
3. Restart play and press Tab.

File: `assets/content/UI/example_field_kit.json`

```json
{
  "title": "Field kit",
  "subtitle": "{tier}",
  "accent": "#7BD88F",
  "left": [
    { "type": "equipment" },
    { "type": "grid", "bind": "backpack", "columns": 6 }
  ],
  "middle": [
    { "type": "tabs", "tabs": [
      { "label": "Crafting", "blocks": [
        { "type": "recipes", "columns": 6 },
        { "type": "queue" }
      ] },
      { "label": "Suit", "blocks": [
        { "type": "heading", "label": "Vitals" },
        { "type": "gauge", "label": "Oxygen", "bind": "suit.oxygen", "unit": "%" },
        { "type": "gauge", "label": "Power", "bind": "suit.energy", "unit": "%" },
        { "type": "readout", "label": "Outside", "bind": "world.temp", "unit": " C" },
        { "type": "switch", "label": "Flashlight", "bind": "suit.flashlight" },
        { "type": "text", "label": "Systems draw suit energy while on." },
        { "type": "button", "label": "Done", "action": "close" }
      ] }
    ] }
  ],
  "right": [ { "type": "details" } ]
}
```

To adjust an existing template without copying it, as on the locker in `UI/Objects/drop_pod_locker.json`:

```json
{
  "ui": {
    "template": "storage",
    "overrides": { "subtitle": "Cold storage", "accent": "#6FD3E0" },
    "add": [
      { "type": "readout", "label": "Outside", "bind": "world.temp", "unit": " C", "region": "right" }
    ]
  }
}
```

#### Custom screens and new bindings

These need editor or C++ work.

- **Custom screen.** Create a Widget Blueprint parented to `AstrosolUiCustomScreen` and save it in a `UI` folder inside the object's folder. Set `"ui": { "use_shared": false, "widget": "/Game/Astrosol/.../UI/WBP_Name" }`. Implement `ScreenOpened(Player, Owner)` and `ScreenClosed`, and call `CloseScreen` to leave. `Owner` is the container, or the inventory for a suit. If the class fails to load, the default template opens.
- **New values and actions.** Add them in `AstrosolUiData::Ensure` in `Source/Astrosol/AstrosolUi.cpp`, or call `RegisterValue` and `RegisterAction` before content loads. Templates are checked when play starts, so a binding registered later is rejected as unknown.
- **New block types.** Add the name to `BlockTypes` in `AstrosolUi.cpp` and build it in `UAstrosolInventoryWidget::BuildBlock`.

#### Interface art

Shared assets live in `Content/Astrosol/UI/Fonts` (`FF_<Font>_<Weight>`) and `Content/Astrosol/UI/Icons` (`T_Ui_<Name>`, 128×128 white on transparent). Sources are in `assets/source/ui`, and `import_ui.py` there imports them. Assets for a single object's screen go in that object's own `UI` folder. JSON blocks cannot show custom images.

#### Related settings

All in `Config/ui.cfg`. Out-of-range numbers are clamped and logged.

| Setting | Default | Range |
| --- | --- | --- |
| `ui_panel_color`, `ui_raised_color`, `ui_slot_color`, `ui_line_color` | Dark grays | Hex color |
| `ui_text_color`, `ui_muted_color` | `#F2F4F7`, `#A3A9B2` | Hex color |
| `ui_accent_color`, `ui_warning_color`, `ui_danger_color` | `#4DA3FF`, `#F2A33A`, `#F0605A` | Hex color |
| `ui_font_regular`, `_medium`, `_bold`, `_numbers` | Barlow and IBM Plex Mono | Font face asset or `.ttf` path in the project |
| `ui_text_title`, `_heading`, `_body`, `_small`, `_numbers` | 18, 12, 12, 10, 10 | 6–48 |
| `ui_slot_px` / `ui_slot_gap_px` / `ui_icon_share` | 72 / 6 / 0.8 | 40–160 / 0–24 / 0.3–1 |
| `ui_padding_px` / `ui_column_gap_px` / `ui_corner_px` | 20 / 24 / 3 | 0–64 / 0–96 / 0–24 |
| `ui_details_width_px` / `ui_body_height_px` / `ui_bottom_reserve_px` | 340 / 600 / 130 | 200–800 / 300–1400 / 0–500 |
| `ui_panel_opacity`, `ui_hud_opacity`, `ui_backdrop_opacity` | 0.97, 0.78, 0.35 | 0–1 |
| `ui_grox_opacity` | 0.4 | 0–1 |
| `ui_blur` | 6 | 0–50 |
| `ui_fade_s`, `ui_hover_s` | 0.14, 0.1 | 0–2 |
| `ui_click_volume` | 0.25 | 0–4 |

#### Testing and troubleshooting

Run the automatic capture described in [Testing](#testing-logging-and-troubleshooting). Errors start with `AstrosolUi`. A bad block is dropped and the rest of the screen still loads.

| Problem | Cause and fix |
| --- | --- |
| `unknown block type` | Check `type`. |
| `has unknown bind` or `has unknown action` | Use a name from the tables. |
| `no template assets/content/UI/...` | Fix the template id. The default is used meanwhile. |
| `is not a #RRGGBB color` | Fix the hex color. |
| `A container grid needs an open container` | Use `container` grids only on container screens. |
| `is not a UAstrosolUiCustomScreen` | Check the widget path and its parent class. |
| All text reverts to the default font | One of the four fonts failed to load. |

---

## Starting supplies

### Quick version

`Config/new_game.cfg` lists what a new run starts with. Under `[backpack]` write `id=count`. Under `[equipment]` set `suit` and `tool`. Supplies normally start in the drop pod locker.

### Full guide

| Entry | Section | Meaning | Allowed values |
| --- | --- | --- | --- |
| `<id>=<count>` | `[backpack]` | Gives that many of a piece. | Any content id and a whole number above 0 |
| `suit=` | `[equipment]` | Suit worn. | Equipment id with slot `suit` |
| `tool=` | `[equipment]` | Converter equipped. | Equipment id with slot `tool` |

- Supplies fill slots in the order listed. More than 30 different ids will not fit.
- With the drop pod on and `locker_holds_supplies=1`, supplies move to the locker. Anything beyond the locker's size stays in the backpack. Otherwise everything starts in the backpack.
- The hotbar always starts empty.
- Leaving out `tool` starts the player unable to mine. Leaving out `suit` leaves the slot empty, though the jump jet still uses `survival_suit` values.
- Avoid ids that match another config key, since keys are shared globally.

#### Example

```ini
[backpack]
water=2
example_trail_bar=3

[equipment]
suit="astrosol:survival_suit"
tool="astrosol:example_fast_converter"
```

#### Related settings

In `Config/inventory.cfg`: `locker_holds_supplies` (1), `locker_slots` (30, range 1–120), `locker_name`, `locker_prompt`, `locker_reach_m` (3), `locker_from_seat` (1). `drop_pod_enabled` in `drop_pod.cfg` turns the pod on or off.

#### Testing and troubleshooting

Set `drop_pod_enabled=0` to start with supplies in hand. Errors are logged as `AstrosolInventory starting kit`: `names unknown item`, `has count`, `is not a known suit`, or `is not a known tool`. An empty `[backpack]` also logs an error.

---

## Sounds

### Quick version

Sounds are Ogg Vorbis files in `assets/audio` with fixed names. Replace a file with one of the same name to change it, or drop extra files into `footsteps`, `low-health-grunts`, or `suit-fabric` for more variety. Volumes are in `Config/audio.cfg`.

### Full guide

The game reads `.ogg` files directly at startup. There are no per-item sounds in JSON, and a new kind of sound needs C++.

| Files | Use | Volume setting |
| --- | --- | --- |
| `bed.ogg` | Looping ambience | `bed_volume` |
| `jump.ogg`, `land.ogg`, `mine.ogg`, `place.ogg`, `damage.ogg`, `matter-converter.ogg` | Action cues and the converter loop | `one_shot_volume` |
| `flashlight.ogg` | Flashlight switch | `flashlight_volume` |
| `breathing/breath-calm.ogg`, `breath-labored.ogg`, `breath-strained.ogg` | Breathing loops | `breath_volume` |
| `suit-hum.ogg`, `gas-leak.ogg`, `jump-jet.ogg` | Suit loops. The hum stops without suit energy. | `suit_hum_volume`, `gas_leak_volume`, `jump_jet_volume` |
| `sunshade-down.ogg`, `sunshade-up.ogg`, `suit-click.ogg` | Suit cues. The click is also the UI click. | `sunshade_volume`, `suit_click_volume`, `ui_click_volume` |
| `suit-fabric/*.ogg` | Random rub on a fast head turn | `fabric_volume` |
| `inventory-open.ogg`, `inventory-close.ogg` | Backpack and containers | `inventory_volume` |
| `radiation-low.ogg`, `radiation-high.ogg` | Radiation loops | `radiation_low_volume`, `radiation_high_volume` |
| `hunger-growl.ogg`, `dry-mouth.ogg` | Body cues | `hunger_growl_volume`, `dry_mouth_volume` |
| `alarms/alarm-minor.ogg`, `alarm-major.ogg`, `alarm-critical.ogg` | Alarms | `alarm_*_volume` |
| `pod-sounds/pod-alarm.ogg`, `pod-rattle.ogg`, `pod-thrusters.ogg`, `pod-touchdown.ogg`, `pod-hatch-blast.ogg`, `pod-fall.ogg` | Drop pod. `pod-fall.ogg` starts with the carry out of the seat and is timed to the exit: 8.75 s, with the landing hit at 1.2 s. | `pod_volume` and `pod_*_volume` |
| `footsteps/*.ogg` | Random footsteps | `footstep_volume` |
| `low-health-grunts/*.ogg` | Random grunts | `grunt_volume` |

#### Adding or replacing a sound

1. Export Ogg Vorbis (`.ogg`). Most existing files are 44.1 kHz. WAV, MP3, and Opus are not read.
2. Make loops seamless. Trim silence from the start of short cues.
3. To replace, overwrite the file using exactly the same name. To add a footstep or grunt, put a new file in that folder, such as `footsteps/footstep-17.ogg`.
4. Restart play and adjust the volume in `Config/audio.cfg`. Suit volumes accept 0–4.

If a file of the same name exists in `Content/Astrosol/Audio`, that copy wins. That folder is not present now.

#### Testing and troubleshooting

Use the cheat menu's **Stats** tab to lower stats and trigger alarms and grunts. `Missing ... in Content/Astrosol/Audio and assets/audio` means a name is wrong. `Could not read ogg header` means the file is not Ogg Vorbis.

---

## Controls

### Quick version

Rebind keys in `Config/controls.cfg` by changing the key name, for example `flashlight="F"`. `[wrist]` and `[inventory]` binds apply only while that screen is in use and take priority over `[binds]`. Adding a brand-new action needs C++.

### Full guide

| Group | Active when |
| --- | --- |
| `[binds]` | Always, unless another group claims the key |
| `[wrist]` | The wrist display is raised |
| `[inventory]` | The inventory or a container is open |

**Key names** follow Unreal: `A`–`Z`, `One`, `Two`, `F1`–`F12`, `SpaceBar`, `Tab`, `Enter`, `Escape`, `LeftShift`, `LeftControl`, `LeftAlt`, `Up`, `Down`, `LeftMouseButton`, `RightMouseButton`, `MiddleMouseButton`, `ThumbMouseButton`, `MouseScrollUp`, `MouseScrollDown`. Shortcuts: `mouse_left`, `mouse_right`, `mouse_middle`, `Shift`, `Ctrl`, `Alt`, `Space`, and digits `0`–`9`. Each action has one key, and combinations like Ctrl+E are not supported.

| `[binds]` action | Default | Does |
| --- | --- | --- |
| `move_forward`, `move_back`, `move_left`, `move_right` | W, S, A, D | Move |
| `jump`, `sprint` | SpaceBar, LeftShift | Jump or fire jet, sprint |
| `toggle_jump_jet`, `flashlight`, `toggle_sunshade` | C, N, H | Suit toggles |
| `mine`, `place` | Left and right mouse | Mine or use consumable, place |
| `toggle_inventory`, `pause` | Tab, P | Menus |
| `slot_1`–`slot_9` | One–Nine | Select hotbar slot |
| `hotbar_next`, `hotbar_previous` | Scroll down, up | Cycle hotbar |
| `wrist_display` | Q | Raise wrist |
| `interact`, `eject` | E, E | Open container, leave pod |
| `toggle_cheat`, `toggle_cheat_alt`, `fly_down` | Slash, F1, LeftControl | Cheats |

| Group action | Default | Does |
| --- | --- | --- |
| `wrist_cursor` | R | Free or lock the cursor |
| `wrist_next_page`, `wrist_previous_page` | Scroll down, up | Flip pages |
| `inventory_close`, `inventory_interact_close` | Tab, E | Close |
| `inventory_pick`, `inventory_split` | Left and right mouse | Whole stack, part of stack |
| `inventory_quick_move` | LeftShift | Hold with pick to send across |
| `inventory_menu` | Middle mouse | Use menu |
| `inventory_clear_hotbar` | Right mouse | Clear hotbar slot |
| `inventory_search` | F | Search recipes |
| `inventory_scroll_up`, `inventory_scroll_down` | Scroll up, down | Scroll lists |

- Keep each action in its own group. P opens the pause menu or closes screens. Escape does the same outside the editor.
- In the editor, Escape stops play. The default `pause` key is P.
- The `slot_1`–`slot_9` keys also assign the hovered stack inside the inventory.
- `mouse_sensitivity` under `[controls]` is the default look scale. A value set with the pause menu slider (0.1–3) is saved in `GameUserSettings.ini` and wins over it.

#### Adding an action (C++)

Add the key to `controls.cfg`. For play, bind it with `BindPlayKey` in `AAstrosolCharacter::BindGroupedKeys` (`AstrosolCharacterControls.cpp`). Wrist keys go in the same function. Inventory keys are read in `AstrosolItemContainer.cpp` and handled in `AstrosolInventoryTransfer.cpp`.

#### Troubleshooting

`is not a known key` or `has no ... bind` means the default was used. `AstrosolControls conflict` names two actions in one group sharing a key.

---

## Walkthrough: from new ore to usable consumable

### Quick version

This walkthrough adds zinc ore near the surface, smelts it into zinc ingots, crafts those into a splint kit that heals, and gives the player a few kits at the start. It borrows existing art so every step works immediately.

### Full guide

#### 1. Prepare art

For real content, follow [Voxels](#voxels-and-terrain-materials) and [Items](#items-and-held-models) to create:

```
assets/art/voxels/zinc_ore/zinc_ore.png
Content/Astrosol/Terrain/ZincOre/Materials/MI_zinc_ore
Content/Astrosol/Terrain/ZincOre/Textures/T_zinc_ore_A, _N, _R
Content/Astrosol/Items/Ingots/ZincIngot/Icons/T_Icon_ZincIngot
Content/Astrosol/Items/Supplies/SplintKit/Icons/T_Icon_SplintKit
Content/Astrosol/Items/Supplies/SplintKit/Meshes/SM_SplintKit
```

#### 2. Add the ore and spawn it

The 5–250 m range puts it in breccia, the first layer that allows ores. To give it a layer of its own, add a host voxel and an entry in `layers.json` covering the same depths.

File: `assets/content/Voxels/zinc_ore.json`

```json
{
  "name": "Zinc ore",
  "description": "Pale zinc ore found in breccia. Smelt it into zinc ingots.",
  "icon": "assets/art/voxels/cristobalite/cristobalite.png",
  "kind": "ore",
  "mine_seconds": 3,
  "placeable": true,
  "material": "/Game/Astrosol/Terrain/NativeGold/Materials/MI_native_gold",
  "material_slot": 27,
  "spawn": { "min_depth": 5, "max_depth": 250, "rarity": 10 }
}
```

#### 3. Add the refined material

File: `assets/content/Items/zinc_ingot.json`

```json
{
  "name": "Zinc ingot",
  "description": "Smelted zinc. Used to make splint kits.",
  "icon": "/Game/Astrosol/Items/Ingots/AluminumIngot/Icons/T_Icon_AluminumIngot"
}
```

File: `assets/content/Recipes/zinc_ingots.json`

```json
{
  "name": "Zinc ingots",
  "description": "Smelts zinc ore into ingots.",
  "category": "Materials",
  "tier": 0,
  "seconds": 10,
  "order": 22,
  "inputs": { "zinc_ore": 5 },
  "outputs": { "zinc_ingot": 2 }
}
```

#### 4. Add the consumable with a held model

File: `assets/content/Consumables/splint_kit.json`

```json
{
  "name": "Splint kit",
  "description": "A zinc-braced field splint. Use it to restore health.",
  "icon": "/Game/Astrosol/Items/Supplies/MedKit/Icons/T_Icon_MedKit",
  "held": {
    "meshes": "/Game/Astrosol/Items/Supplies/MedKit/Meshes",
    "size_cm": 14,
    "offset": [2.0, -1.5, 5.0]
  },
  "use": "health",
  "use_amount": 25
}
```

File: `assets/content/Recipes/splint_kit.json`

```json
{
  "name": "Splint kit",
  "description": "Builds a splint kit from zinc and silica sand.",
  "category": "Survival",
  "tier": 0,
  "seconds": 8,
  "order": 42,
  "inputs": { "zinc_ingot": 2, "silica_sand": 1 },
  "outputs": { "splint_kit": 1 }
}
```

#### 5. Add it to starting supplies

Under `[backpack]` in `Config/new_game.cfg`:

```ini
splint_kit=2
zinc_ore=10
```

#### 6. Check it in game

1. Temporarily set `drop_pod_enabled=0` in `Config/drop_pod.cfg` and start play.
2. Press Tab. Confirm both items are in the backpack and both recipes appear.
3. Craft zinc ingots. Give yourself silica sand from the cheat menu and craft a kit.
4. Hover the kit, press 1, close the inventory, and select slot 1 to see the model.
5. Lower health on the **Stats** tab and left-click to use the kit.
6. Turn on **Instant mine** and dig below 5 m to find the ore.
7. Restore `drop_pod_enabled=1` and remove the test `zinc_ore` line.

When this content becomes permanent, record it in `GAME_RULES.md` and the changelog.

---

## Testing, logging, and troubleshooting

### Quick version

Restart play after every edit. If something is missing, open `temp/game.log` and search for `AstrosolContent`. Use the cheat menu (F1) to give items, unlock tiers, and speed things up.

### Full guide

#### A faster test setup

Change these temporarily and put them back afterward:

```ini
; Config/drop_pod.cfg
drop_pod_enabled=0
; Config/game.cfg
world_seed=12345
```

#### Cheat menu

| Tab | Useful for content |
| --- | --- |
| Stats | Instant craft, set or pause any stat |
| Player | Give items, clear backpack, crafter tier, instant mine, fly, noclip, unlimited jet |
| World | Teleport, time of day, copy the world seed |
| Debug | Info overlay with depth and aimed target, game speed |

#### Reading the log

Each line in `temp/game.log` reads `time | record | where=function | why=message`. The same lines appear in the editor's Output Log under `LogAstrosol`. Some routine startup notes about spawning are logged too and can be ignored. The file keeps growing across runs, so look at the end or delete it before a test. Fix the first error for a file first, since one broken item also breaks every recipe that uses it.

```powershell
Select-String -Path temp\game.log -Pattern 'AstrosolContent|AstrosolUi|AstrosolGameConfig' | Select-Object -Last 20
```

To find JSON syntax errors before launching, run `python -m json.tool assets\content\Items\my_item.json`.

| Record starts with | Area |
| --- | --- |
| `AstrosolContent` | JSON content |
| `AstrosolGameConfig`, `AstrosolControls` | Config and binds |
| `AstrosolUiIcons`, `AstrosolHeldItems` | Icons and held models |
| `AstrosolUi` | Screens |
| `AstrosolTerrainCollection` | Terrain materials |
| `AstrosolInventory`, `AstrosolMining` | Supplies, crafting, mining |
| `AstrosolSoundBoard` | Sounds |

#### Automatic screenshots

This launches the game without the drop pod, captures the HUD, crafter, storage, cheat menu, pause menu, wrist, ore on a cave wall, and the drop pod screens to `temp/ui_shots`, logs ore shares, and quits. Adjust the engine path if needed. `-nosound` fills the log with harmless `AstrosolSoundBoard` errors.

```powershell
& "L:\UE5.9\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe" "$PWD\Astrosol.uproject" /Game/Maps/MoonWorld -game -windowed -ResX=1920 -ResY=1080 -nosound -unattended -AstrosolUiShots
```

#### General problems

| Problem | Check |
| --- | --- |
| `invalid JSON` | Trailing comma, missing quote, comment, or single quotes. |
| Edit has no effect | Restart play, check field spelling, check the file is in the right folder. |
| Nothing from a folder loads | Check the top-level folder name. |
| Works in the editor but art is missing in a packaged build | Assets referenced only from JSON may be left out. Add their folder to **Additional Asset Directories to Cook** in Project Settings > Packaging. |

---

## Systems built in C++

These systems have no content files. You can tune them through config, and new behavior needs C++ in `Source/Astrosol`. Compile with:

```powershell
& "L:\UE5.9\UE_5.9\Engine\Build\BatchFiles\Build.bat" AstrosolEditor Win64 Development "-Project=$PWD\Astrosol.uproject" -WaitMutex
```

Close the editor first. Before editing, read "Protected fixes" and "The frame" in `GAME_RULES.md`.

### Suit, wrist, alarms, flashlight, and jet

- **Survival stats** drain and react in `AstrosolSurvivalComponent`. Tune in `player.cfg`, `temperature.cfg`, `radiation.cfg`.
- **Body and animation** are in `AstrosolSuitComponent` and `AstrosolSuitAnimInstance`, using `Content/Astrosol/Equipment/SuitV2`. Tune in `suit.cfg`.
- **Wrist display** pages (VITALS, ENV, SYSTEMS, MAP) are drawn in `AstrosolWristDisplay`.
- **Minimap** terrain is read in `AstrosolMinimap` and drawn by `PaintMap` in `AstrosolWristDisplay.cpp`. Add markers in `UAstrosolMinimapSubsystem::Update`. Tune with `minimap_range_m` (60, 10-300), `minimap_shade_m` (15, 1-500), and `minimap_hole_depth_m` (8, 1-100) in `suit.cfg`.
- **Alarms** play from `AstrosolSuitSounds`. Thresholds are the `warn_*` keys in `suit.cfg`, and volumes and repeat timing are in `audio.cfg`.
- **Flashlight** is `AstrosolFlashlightComponent`, tuned in `light.cfg`.
- **Jump jet** is `AstrosolJumpJetComponent`, tuned per suit and in `jump_jet.cfg`.

### Converter, mining, and placing

`AstrosolMiningComponent` handles aiming, mining, placing, and the converter model. `AstrosolConverterBeam` draws the beam. Tune reach, energy, and beam look in `mining.cfg`. The dig size is fixed and protected.

### Drop pod and containers

The game opens on a main menu in `AstrosolMainMenuWidget`. `AstrosolSave` writes one rolling autosave to `temp/saves`. Tune the interval in `save.cfg`. `AstrosolDropPod` runs the descent and owns the only container. Tune it in `drop_pod.cfg` and `inventory.cfg`. Its sounds are in `assets/audio/pod-sounds`. Its live screens are `UAstrosolWristDisplay` objects drawn by `PaintPod` in `AstrosolWristDisplay.cpp`, placed on the faces listed in `ScreenFaces` in `AstrosolDropPod.cpp`. Moving the screens in the pod model means updating that list. The exit plays the 8 s `A_SuitV2_pod_fall` clip, whose `WristScreenOn` and `WristScreenOff` sync markers light the wrist display. The clip aims at the sun for `drop_pod_sun_angle_deg=110` and the default start time, and `pod-fall.ogg` matches `drop_pod_exit_s=1.2`, so changing those values puts them out of step. To add another container, create a `UAstrosolContainerComponent` on an actor, call `Setup(Title, SlotCount, UiKey)`, call `AAstrosolCharacter::OpenContainer` from `InteractPressed`, and add `assets/content/UI/Objects/<UiKey>.json`.

### World

| System | Code | Config |
| --- | --- | --- |
| Terrain, craters, ice | `AstrosolMoonGenerator`, `AstrosolMoonInvoker` | `world_generation.cfg` |
| Caves | `AstrosolCaves` | `caves.cfg` |
| Surface rocks | `AstrosolRockField`, `AstrosolRockScatter` | `rocks.cfg`. A rock drops basalt or breccia, matching its mesh. |
| Sky and shadows | `AstrosolSkyRig`, `AstrosolTerrainShadow` | `sky.cfg`, `terrain_shadow.cfg` |
| Dust | `AstrosolDustComponent` | `dust.cfg` |
| Footprints | `AstrosolFootprints` | `footprints.cfg` |

New kinds of world features implement `IAstrosolWorldFeatureLayer` from `AstrosolWorldLayout.h` and register in `AstrosolWorldLayout::RegisterLayers`.

### HUD, menus, and cheats

`AstrosolHudWidget`, `AstrosolPauseWidget`, `AstrosolMainMenuWidget`, and `AstrosolCheatWidget` are built in code and share the theme in `ui.cfg`. The rolling autosave is in `AstrosolSave`. Death does not exist yet.

---

## What still needs C++

- New consumable effects, or more than one effect per consumable
- More than one item per mined voxel, except the diamond gemstone chance and boulder sphalerite chance
- Effects for `radioactive`, `volatile`, suit insulation, and radiation resistance
- Working upgrades, taking suits off and swapping them, and per-item suit or converter models
- Rotation on held models
- Ores tied to a specific host rock, biome, or cave, and a second kind of ice
- Opening a `ui` screen from anything besides the suit, coded containers, placed machines, and building cubes that are not doors
- New UI block types, values, and actions
- Per-item sounds and new sound events
- New key actions
- Larger backpack, hotbar, or craft queue
- New wrist pages, creatures, weather, or world features

To expose a new field, add it to the matching `Astrosol*Definition.h`, read it in `AstrosolContentRegistry.cpp`, use it in gameplay code, and document it here.
