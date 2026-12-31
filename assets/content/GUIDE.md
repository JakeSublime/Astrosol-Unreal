# Content guide

This folder is the game's content. Each `.json` file is one piece: a voxel, an item, a consumable, a piece of equipment, or a recipe. The file name without `.json` is the id. Internally the game uses `astrosol:<id>`. References may be written as `native_iron` or `astrosol:native_iron`.

`Config/*.cfg` holds settings: rates, binds, world generation numbers, and the starting loadout. JSON in this folder holds content: names, descriptions, mine times, recipes, and what a piece is. Edit a cfg file for a setting. Edit a JSON file here for a piece.

Changes apply on the next play start. Restart play after you edit a file.

Ids must be unique across `Voxels`, `Items`, `Consumables`, and `Equipment`. Recipes have their own id space, so a recipe may share an id with an item.

Folders:

- `Voxels/` — terrain materials and air
- `Items/` — carried pieces that are not used up
- `Consumables/` — pieces you use from the hotbar
- `Equipment/` — suit, tool, and upgrade pieces
- `Recipes/` — crafting recipes
- `layers.json` — host-rock layers, top to bottom

Subfolders under those folders are scanned too.

## Common fields

Every voxel, item, consumable, and equipment file uses these:

| Field | Meaning |
| --- | --- |
| `name` | Display name. Required. |
| `description` | Short text in the inventory info window. Two plain sentences: what it is, what it is for. |
| `icon` | Picture for inventory and crafting. Either a PNG path relative to the project, ending in `.png`, or an Unreal texture path `/Game/...` with or without `.ObjectName`. |
| `key` | Optional. Overrides the id from the file name. Leave it out unless you need a different key. |

Voxel icons live at `assets/art/voxels/<id>/<id>.png`. Item, consumable, and equipment icons are Unreal textures named `T_Icon_<PascalCase>`. Each one sits in an `Icons` folder inside that thing's own folder, beside `Materials`, `Meshes`, and `Textures`, for example `/Game/Astrosol/Items/Supplies/Water/Icons/T_Icon_Water`. `Content/Astrosol/UI` is only for assets that belong to the interface itself.

## Voxels

A voxel is a terrain material, or air.

| Field | Meaning | Default |
| --- | --- | --- |
| `kind` | `host`, `ore`, `ice`, `bedrock`, or `air`. Required. | — |
| `mine_seconds` | Seconds to mine with a converter of multiplier 1. | `0` |
| `placeable` | Whether the piece can be placed as terrain. | `true` for host, ore, and ice; `false` otherwise |
| `yields` | Id of the piece granted when mined. `""` means nothing. | itself; air and bedrock grant nothing |
| `radioactive` | Stored on the piece. | `false` |
| `volatile` | Stored on the piece. | `false` |
| `material` | Unreal path of a material instance. Required for host, ore, ice, and bedrock. | — |
| `material_slot` | Terrain material index, `0` to `255`. | next free slot in id order |
| `spawn` | Ore spawn block. Ore only. | omitted |

Ice always uses slot `1`. Bedrock always uses slot `2`. Those two slots are fixed.

`radioactive` and `volatile` are stored. They have no gameplay effect yet.

### Ore spawn

Put a `spawn` object on an ore voxel:

| Field | Meaning | Default |
| --- | --- | --- |
| `min_depth` | Shallowest spawn, meters below the local surface. Required. | — |
| `max_depth` | Deepest spawn, meters below the local surface. Required. | — |
| `rarity` | Diagram word. See the table below. | unknown words become site span `7` and are logged |
| `site_span` | How many ore sites skip before one can hold this ore. A lower number is more common. | from `rarity` |
| `salt` | Seed mix for this ore's pockets. | a stable hash of the id |
| `order` | Try order. Lower numbers are tried first, then id. | `1000` |
| `curve` | Optional list of `[depth, percent]` points. | missing or two points fills a middle peak from `ore_curve_edge_percent` and `ore_curve_peak_percent` in `Config/ores.cfg` |

Rarity words and the site span they give:

| Word | Site span |
| --- | --- |
| common | 4 |
| fairly common | 5 |
| somewhat common | 6 |
| uncommon | 8 |
| somewhat scarce | 10 |
| scarce | 14 |
| fairly rare | 20 |
| rare | 28 |

Example host voxel:

```json
{
  "name": "Regolith",
  "description": "Loose surface dust. Use it for cover, or grind it into sand.",
  "icon": "assets/art/voxels/regolith/regolith.png",
  "kind": "host",
  "mine_seconds": 2,
  "placeable": true,
  "yields": "regolith",
  "radioactive": false,
  "volatile": false,
  "material": "/Game/Astrosol/Terrain/Regolith/Materials/MI_regolith",
  "material_slot": 0
}
```

Example ore voxel:

```json
{
  "name": "Native iron",
  "description": "Iron metal in breccia. Smelt it into iron ingots.",
  "icon": "assets/art/voxels/native_iron/native_iron.png",
  "kind": "ore",
  "mine_seconds": 3,
  "placeable": true,
  "yields": "native_iron",
  "radioactive": false,
  "volatile": false,
  "material": "/Game/Astrosol/Terrain/NativeIron/Materials/MI_native_iron",
  "material_slot": 12,
  "spawn": {
    "min_depth": 5,
    "max_depth": 250,
    "rarity": "fairly common",
    "site_span": 5,
    "salt": 2207,
    "order": 1
  }
}
```

### Adding a terrain material

The terrain can hold at most 256 materials, slots `0` through `255`.

A new terrain material must be a material instance compatible with `M_MoonLayersBlend`. Duplicate an existing `MI_` under `Content/Astrosol/Terrain`, give the copy a new name, and point the voxel's `material` at that instance. Give it a free `material_slot`. Ice stays `1` and bedrock stays `2`.

Also add a PNG at `assets/art/voxels/<id>/<id>.png`.

If the new voxel is host rock, add it to `layers.json`. If it is an ore, give it a `spawn` block.

## layers.json

`layers.json` in this folder lists host rock from the local surface down.

```json
{
  "layers": [
    { "voxel": "regolith", "end_depth": 5, "ores": false },
    { "voxel": "breccia", "end_depth": 250 }
  ]
}
```

| Field | Meaning | Default |
| --- | --- | --- |
| `voxel` | Host voxel id. | — |
| `end_depth` | Depth in meters where this layer ends. | — |
| `ores` | Whether ore pockets may spawn in this layer. | `true` |

The last layer runs on to bedrock, whatever `end_depth` says.

## Items

An item is a carried piece that is not used up.

| Field | Meaning | Default |
| --- | --- | --- |
| common fields | `name`, `description`, `icon` | — |
| `held` | Optional held-in-hand block. Only consumables are held in practice. | omitted |

`held`:

| Field | Meaning |
| --- | --- |
| `meshes` | Unreal folder of the static meshes, for example `/Game/Astrosol/Items/Supplies/Water/Meshes`. |
| `size_cm` | Longest side in the hand, in centimeters. |
| `offset` | Center of the model from the palm, `[forward, right, up]` in centimeters. |

Example:

```json
{
  "name": "Iron ingot",
  "description": "Smelted iron. Used to craft the basic suit recharger and the suit repair kit.",
  "icon": "/Game/Astrosol/Items/Ingots/IronIngot/Icons/T_Icon_IronIngot"
}
```

## Consumables

A consumable is an item you use from the hotbar.

| Field | Meaning |
| --- | --- |
| item fields | `name`, `description`, `icon`, optional `held` |
| `use` | `oxygen`, `thirst`, `energy`, `hunger`, `health`, `suit_integrity`, or `hydrogen` |
| `use_amount` | How much of that pool one use restores |

Example:

```json
{
  "name": "Water",
  "description": "Drinking water. Use it to restore thirst.",
  "icon": "/Game/Astrosol/Items/Supplies/Water/Icons/T_Icon_Water",
  "held": {
    "meshes": "/Game/Astrosol/Items/Supplies/Water/Meshes",
    "size_cm": 15,
    "offset": [2.0, -1.5, 5.0]
  },
  "use": "thirst",
  "use_amount": 40
}
```

## Equipment

| Field | Meaning | Default |
| --- | --- | --- |
| common fields | `name`, `description`, `icon` | — |
| `slot` | `suit`, `tool`, or `upgrade` | — |
| `converter_multiplier` | Mine-time multiplier. `1` is normal speed. Lower is faster. | `1` |
| `suit_thermal_insulation` | Stored on the suit. | `0` |
| `suit_radiation_resistance` | Stored on the suit. | `0` |
| `jet_burn_seconds` | Jump-jet stamina, in seconds of burn. | `0` |
| `jet_thrust` | Jump-jet thrust, m/s². | `0` |
| `jet_max_climb_speed` | Fastest climb with the jet, m/s. | `0` |
| `hydrogen_tank_seconds` | Hydrogen tank size, in seconds of burn. | `0` |

`suit_thermal_insulation`, `suit_radiation_resistance`, and the upgrade slot are stored. They have no gameplay effect yet. No item fits the upgrade slots yet.

Example suit:

```json
{
  "name": "Survival suit",
  "description": "The suit you start in. Only a suit fits the suit slot.",
  "icon": "/Game/Astrosol/Equipment/SuitV2/Icons/T_Icon_Suit",
  "slot": "suit",
  "suit_thermal_insulation": 0,
  "suit_radiation_resistance": 0,
  "jet_burn_seconds": 3,
  "jet_thrust": 9,
  "jet_max_climb_speed": 4,
  "hydrogen_tank_seconds": 60
}
```

Example tool:

```json
{
  "name": "Survival matter converter",
  "description": "A short plasma tool. Mine and place need it in the tool slot. This one cuts at normal speed.",
  "icon": "/Game/Astrosol/Equipment/MatterConverter/Icons/T_Icon_MatterConverter",
  "slot": "tool",
  "converter_multiplier": 1
}
```

## Recipes

A recipe's icon shows every output together, with the first output in front. Do not put an `icon` field on a recipe.

| Field | Meaning | Default |
| --- | --- | --- |
| `name` | Display name. | — |
| `description` | Short text in the crafting info window. | — |
| `tier` | `0` Survival, `1` Basic, `2` Intermediate, `3` Advanced, `4` Ultimate. | `0` |
| `seconds` | Craft time. | — |
| `order` | Display order within a tier. Sorted by tier, then order, then id. | `1000` |
| `inputs` | `{ "native_iron": 5, "water": 1 }`. At least one entry. Counts are 1 or more. | — |
| `outputs` | Same form as `inputs`. | — |

A crafter can use recipes of its tier or lower. The suit crafter is Survival, tier 0. Tiers 1–4 can be tested with the crafter level in the F1 debug menu.

Give alternate recipes distinct short names, such as `Breccia sand from rocks`.

Example:

```json
{
  "name": "Water",
  "description": "Melts ice into drinking water. Use the water to restore thirst.",
  "tier": 0,
  "seconds": 3,
  "order": 0,
  "inputs": { "ice": 2 },
  "outputs": { "water": 1 }
}
```

## Starting supplies

Starting supplies are in `Config/new_game.cfg`, not in this folder. That file lists the backpack counts and the suit and tool a new run starts with.

## Adding a piece

1. Pick a unique id in `snake_case`.
2. Add the JSON file in the matching folder. The file name is the id.
3. Add the icon: a voxel PNG, or a `T_Icon_` texture in the `Icons` folder inside that thing's own folder under `Content/Astrosol`.
4. If it is a terrain material, add the material instance and a free slot.
5. If it is crafted, add a recipe that names it in `outputs`.
6. Restart play.
