# Astrosol near roadmap

Near-term work on the current Unreal playable. `GAME_RULES.md` is what plays now. `ROADMAP.md` is the long destination. This file is the next visual and feel work.

## Shadows

Suit and converter shadows sometimes clip. Cascaded shadow maps stay the shadow method. The near work is to stop those clips so the suit, converter, and ground shadows stay whole.

## Helmet light (done)

Done. The flashlight is useful out to 50 m and fades out by 60 m. `helmet_range`, `helmet_cutoff`, and `helmet_energy` in `Config/light.cfg` set its reach and brightness.

## Sky galaxies

The starfield still shows galaxies. The near work is to remove those galaxies from the skybox, or make them significantly smaller.

## Footprints

The moon has no footprints. The near work is to leave footprints on the moon as the player walks.

## Gas giant edge

The gas giant and its rings show a dark edge, so the giant reads as an image in the sky. The near work is to soften that edge so the giant and rings look natural.

## Jump, height, and gravity (done)

Done. Gravity is 5 m/s² and a jump rises 2.1 m, lasts about 1.8 seconds, and covers up to 11 m. `gravity` and `jump_height` in `Config/player.cfg` set them.

## Slope walking

The near work is to adjust how the player walks up slopes.

## Fall damage animation (done)

Done with the `SuitV2` suit. Below 20 fall damage the player stumbles with `fall_damage_light`. At 20 or more the player drops to the knees with `fall_damage_heavy`. `fall_heavy_damage` in `Config/player.cfg` sets that threshold.

## Sun under the ground

A terrain height map now blocks sunlight and gas giant light from shining through the ground, and the sun lamp stays off while the disc is below the horizon. The near work is to check that in play and tune where ordinary shadows hand off to the height map in dug tunnels.

## Surface rocks

Rocks and boulders now cover the surface, the converter mines them, and a growing circle where the beam hits shows mine progress. Rock placement now comes from the shared world layout that the terrain generator fills before it builds each chunk, and boulders draw out to 750 m. The near work is to check distant rocks in play and tune spacing, burial, drop counts, and draw distances in `Config/rocks.cfg`. The `Rock` item has no crafting use yet.

## Airborne dust

Radiation dust and floating motes now rise over lit ground. The near work is to check the look and frame rate in play and tune brightness, thickness, and mote counts in `Config/dust.cfg`. Lowering `dust_steps` makes the fog cheaper to draw.
