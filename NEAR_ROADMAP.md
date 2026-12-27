# Astrosol near roadmap

Near-term work on the current Unreal playable. `GAME_RULES.md` is what plays now. `ROADMAP.md` is the long destination. This file is the next visual and feel work.

## Shadows

Suit and converter shadows sometimes clip. Cascaded shadow maps stay the shadow method. The near work is to stop those clips so the suit, converter, and ground shadows stay whole.

## Helmet light

The flashlight listed range is 25 m, with a hard reach of 40 m. The near work is to increase how far the helmet light shines.

## Sky galaxies

The starfield still shows galaxies. The near work is to remove those galaxies from the skybox, or make them significantly smaller.

## Footprints

The moon has no footprints. The near work is to leave footprints on the moon as the player walks.

## Gas giant edge

The gas giant and its rings show a dark edge, so the giant reads as an image in the sky. The near work is to soften that edge so the giant and rings look natural.

## Jump, height, and gravity

Gravity stays 9.8 m/s² and jump takeoff stays 4.2 m/s unless `Config/player.cfg` changes them. The near work is to adjust jump distance, jump height, and gravity.

## Slope walking

The near work is to adjust how the player walks up slopes.

## Fall damage animation

A damaging landing plays `fall_damage`. During that clip the camera follows the visor and movement stays locked until the clip finishes. The near work is to adjust the fall-damage animation so it is less cumbersome.
