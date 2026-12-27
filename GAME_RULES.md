# Game rules

This file is the current play contract for Astrosol. It is the game as it plays now: what is true, how you move, and what is still out of the game. Edit a line in place when a shipped change makes it true. It is not a design essay and not a build log. `CHANGELOG.docx` records what shipped. A shipped change adds one new section at the top of the changelog. Older changelog sections stay as they were written. When the changelog disagrees with this file, this file is the rule.

## What the game is

Astrosol is a first-person game in Unreal Engine 5.9. Gameplay work is C++. The engine install is `L:\UE5.9\UE_5.9`.

The world system is Voxel Plugin Free Legacy, installed in `addons/VoxelFree`. Terrain generation uses C++ generators. Voxel Graphs are not used. Terrain uses the plugin LODs. Nanite is not used for terrain. If Free Legacy cannot carry the moon, the fallback is a custom C++ voxel system.

The default map is `MoonWorld` (`/Game/Maps/MoonWorld`). The voxel world uses Marching Cubes, the C++ generator `UAstrosolMoonGenerator`, and voxel size 100. The game mode is `AAstrosolGameMode`. The pawn is `AAstrosolCharacter`, with a Voxel Invoker on the character.

## How you play

The camera is first-person. WASD moves. The mouse looks. Space jumps. V-sync is on. The frame cap is unlocked, so FPS is not limited to 60. V-sync still tries to lock to the monitor refresh rate.

The HUD shows health, hunger, thirst, oxygen, suit energy, rads per second, dose, exposure, core temperature, and altitude, with change arrows. FPS sits at the top left. The clock sits at the top right and reads 06:00 at sunrise and 18:00 at sunset. A version string sits at the bottom left and reads `Config/game.cfg`. If that file stores the number without a leading `v`, the HUD adds it. If the file is missing or the version cannot be read, the HUD shows `v0.0.31`. A Grox text panel sits at the bottom right. A 9-slot hotbar sits at the bottom. 1-9 selects a hotbar slot. Left click uses the selected consumable.

Tab opens inventory. The mouse cursor appears in the center of the screen. The inventory card is 720 by 820. It shows suit integrity, a suit slot, a converter slot, 3 upgrade slots, and 24 backpack slots. Crafting → opens the crafting page. ← Inventory returns. Crafting shows a status line, 8 queue squares, and the survival recipes in two columns. Each recipe has Min, count, Max, and Craft. Recipes carry a tier. Survival is level 0, Basic is 1, Intermediate is 2, Advanced is 3, and Ultimate is 4. A crafter can use recipes of its tier or lower. The suit crafter is Survival and shows the Survival recipes. Those recipes are: 2 ice to 1 water (3 s); 2 ice to 1 oxygen and 1 hydrogen (3 s); 2 regolith to 1 regolith sand (5 s); 2 basalt to 1 basalt sand (5 s); 5 copper ore to 2 copper ingots (10 s); 5 iron ore to 2 iron ingots (10 s); 5 bauxite to 2 aluminum ingots (10 s); 1 sand and 1 water to 1 electrolyte (3 s, either sand); 2 copper ingots, 1 iron ingot, and 1 electrolyte to 1 basic suit recharger (8 s). While inventory is open, number keys assign the hovered backpack stack and do not change the selected hotbar slot. Right-click uses a usable backpack stack. Right-click clears a hotbar slot.

F1 opens instant craft, Pause all, Refill all, and Empty all, plus a row for each of the eight stats: a number field that applies on leave or Enter and is not overwritten while focused, Pause, Refill, and Empty. Temperature has no Empty. Refill sets the six bars to 100, temperature to 37, and radiation to 0. Empty sets the six bars to 0 and radiation to 100. Each stat pauses on its own row. Pause all pauses every pausable stat. A second Pause all when every stat is paused unpauses all. If some stats are paused and some are not, Pause all pauses the rest. Refill all refills every stat. Empty all empties every stat except temperature. While the menu is open, the mouse is shown, the cursor appears in the center of the screen, and the menu can be clicked. Instant mine and fly are not in the game.

A new run starts at 50 percent suit integrity, hunger 80, and thirst 70, with the suit and converter equipped. The hotbar starts empty. The backpack starts with 1 oxygen, 1 water, 1 recharger, 3 rations, 3 med kits, and 3 repair kits. Hunger drains 0.15 per second. Thirst drains 0.22 per second. Oxygen drains 0.35 per second, and twice that below 20 percent integrity. Suit energy does not drain on its own and does not recover. Any radiation above 0 wears integrity at 0.02 per second. The sun raises exposure from night -160°C toward sunlit 170°C and raises rads per second toward 7. Dose gains 0.10 per rad and recovers 0.20 per second. Core starts at 37 and follows exposure slowly. Recovery toward 37 is 10 times faster and stops on 37. Core is safe from 33 to 41 and heavy outside 30 to 42. Empty hunger or thirst deals 1 health per second. Empty oxygen deals 4 health per second. Light radiation damage starts at dose 50 and heavy damage at 80. A ration, oxygen, water, recharger, med kit, or repair kit restores 40 of its pool, capped at 100.

There is no global freeze of every stat. Each of health, hunger, thirst, oxygen, suit energy, suit integrity, temperature, and radiation can be paused on its own. A paused stat does not change and does not kill. Paused suit energy lets a spend succeed without moving the number. Paused health ignores damage. Paused suit integrity ignores wear and hits. Paused hunger, thirst, and oxygen skip their drain. Paused temperature skips core drift. Paused radiation skips dose gain and recovery.

Instant craft sets the running job's time to 0 on the next tick. Ingredients are still consumed. A full backpack still pauses.

Mining and saves are not in the game yet. Grox is text on the HUD only.

## World

The moon is smooth density terrain. It is not cube voxels. The world streams with LODs. High detail stays near the player. Distant ground is coarser. The ground uses the regolith material `MI_regolith`. Terrain uses the world seed from `Config/game.cfg`. Seed `0` rolls a new world each time the game loads, and the file stays `0`. Any other integer is a fixed seed. The same seed produces the same terrain.

The sky is the starfield from `Content/Astrosol/Sky`. The sun is the art disc with its corona. A glow sits around the sun and softens the corona edge. The sun and the starfield turn together. One full turn takes 10 minutes. Looking at the starfield does not slowly brighten the view. Looking at the sun brightens the view and adds a light lens flare.

Mining, layers, and the deep column are not in the game yet.

## The frame

No new per-frame work unless it has to be on the frame. This setup uses Unreal's default first-person character tick. The sky rig also ticks so the star sphere and sun cards stay around the camera, the 10 minute sky turn advances, and the sun-look brighten can ramp. Survival drain, crafting, HUD refresh, and the F1 cheat menu refresh run on a 0.25 second timer.

Code written from now on writes a readable line to `temp/game.log` when it fails or when something unexpected happens, so a later read can say what it was, where it was, and why. The line is named so a person can tell what was recorded. Ordinary success is not logged every frame.

## Living files

These files stay current with the game:

- `GAME_RULES.md` — current play contract
- `Astrosol_Design_Diagram.drawio` — full design picture
- `ROADMAP.md` — destination still ahead
- `CHANGELOG.docx` — what shipped, newest section at the top
- `README.md` — project overview
