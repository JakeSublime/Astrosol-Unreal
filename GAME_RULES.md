# Game rules

This file is the current play contract for Astrosol. It is the game as it plays now: what is true, how you move, and what is still out of the game. Edit a line in place when a shipped change makes it true. It is not a design essay and not a build log. `CHANGELOG.docx` records what shipped. A shipped change adds one new section at the top of the changelog. Older changelog sections stay as they were written. When the changelog disagrees with this file, this file is the rule.

## What the game is

Astrosol is a first-person game in Unreal Engine 5.9. Gameplay work is C++. The engine install is `L:\UE5.9\UE_5.9`.

The world system is Voxel Plugin Free Legacy, installed in `addons/VoxelFree`. Terrain generation uses C++ generators. Voxel Graphs are not used. Terrain uses the plugin LODs. Nanite is not used for terrain. If Free Legacy cannot carry the moon, the fallback is a custom C++ voxel system.

The default map is `MoonWorld` (`/Game/Maps/MoonWorld`). The voxel world uses Marching Cubes, the C++ generator `UAstrosolMoonGenerator`, and voxel size 100. The game mode is `AAstrosolGameMode`. The pawn is `AAstrosolCharacter`, with a Voxel Invoker on the character.

## How you play

The camera is first-person. WASD moves. The mouse looks. Space jumps.

Suit, mining, survival, Grox, inventory, and saves are not in the game yet.

## World

The moon is smooth density terrain. It is not cube voxels. The world streams with LODs. High detail stays near the player. Distant ground is coarser. The ground uses the regolith material `MI_regolith`.

The sky is the starfield from `Content/Astrosol/Sky`. The sun is the art disc with its corona. The sun and the starfield turn together. One full turn takes 10 minutes. Looking at the starfield does not slowly brighten the view. Looking at the sun gives a short brighten, a glow, and a lens flare.

Mining, layers, and the deep column are not in the game yet.

## The frame

No new per-frame work unless it has to be on the frame. This setup uses Unreal's default first-person character tick. The sky rig also ticks so the star sphere and sun cards stay around the camera, the 10 minute sky turn advances, and the sun-look brighten can ramp.

Code written from now on writes a readable line to `temp/game.log` when it fails or when something unexpected happens, so a later read can say what it was, where it was, and why. The line is named so a person can tell what was recorded. Ordinary success is not logged every frame.

## Living files

These files stay current with the game:

- `GAME_RULES.md` — current play contract
- `Astrosol_Design_Diagram.drawio` — full design picture
- `ROADMAP.md` — destination still ahead
- `CHANGELOG.docx` — what shipped, newest section at the top
- `README.md` — project overview
