# Astrosol changelog

*Newest section at the top. A shipped change adds one new section. Older sections stay as they were written.*

## Cyan interact crosshair and centered meteor rocks

Looking at something E can use now turns the crosshair cyan blue. Meteor pickups spawn from the center of the mined piece or chunk and sit on a ring wide enough that they do not start inside each other. In-game tests now wait for an explicit yes from the user.

## Meteor chunks, rock pickups, and a red crosshair

A mined 2 m meteor piece now comes loose where it sits and falls under gravity, with no slide out of the hole. Basalt and breccia meteor bits spawn as the same small landscape rocks as the surface. Graphite, iron, copper, gold, and diamond pickups stay rocks in the backpack, and the matching recipes accept those rocks. Looking at something E can use turns the crosshair red. Trying to mine a buried boulder makes Grox say how buried it is.

## Meteor width follows the crater, up to 23 m

A meteor's width is now 20 percent of its crater's radius, and never more than 23 m. The old code doubled that share, so the largest basin meteors were about 45 m across. Smaller craters still make smaller meteors.

## Meteors rebuilt as solid 3D puzzles

All of the old meteor slicing, capping, and chunk code is gone. A meteor is now cut into closed, uneven, angular pieces that fill it completely, about 1 m each at 5 m or smaller and 2 m each above that. It shows as one mesh until the first mine. Mining removes exactly the aimed piece and shows the pieces behind it, so a hole can go right through. Small meteors throw their small rocks onto the ground. Larger meteors drop the mined piece as a chunk, and mining the chunk breaks the aimed half and leaves the other. Pieces cut off from the ground fall. Cutting runs on a worker thread, and hidden pieces are built a little at a time as the player gets close. Saves are version 2 and store which pieces are gone and where chunks lie. Version 1 saves still load, with their meteors whole. Crater ground now hides a meteor from mining unless the meteor is within 30 cm behind it. Launching with -game -AstrosolMeteorShots mines a small, a middle, and a large meteor, saves captures to temp/meteor_shots, and quits. It uses its own save file.

## Meteor cut remesh

Mining a meteor now seals the cut at once, redraws the remaining mesh, and rebuilds collision so the hole is closed and the inside stays shut. A large meteor's 2 m chunk gets simple collision and falls instead of staying in the hole. The quit warnings about ComplexAsSimple physics came from those stuck chunks.

## Load and large meteor mining

Load Game now puts an on-foot player back at the saved spot with walking and collision on, and holds them until the ground under that spot is solid. A large basin meteor now loses the aimed 2 m chunk. The earlier miss came from reading the aim in the wrong scale, which left the cell empty while the mine sound still played and the beam kept retrying.

## Pause key P and pause-menu save

P now opens and closes the pause menu, so play can be paused inside the Unreal editor. The pause menu has a Save button that writes the rolling autosave and starts the five-minute autosave timer again.

## Main menu, autosave, and skip descent

The game opens on a main menu with New Game, Load Game, dimmed Settings, and Exit. One rolling autosave writes every five minutes to temp/saves/autosave.sav and Load Game reads it. The save is a binary file: terrain edits use the voxel plugin compressed save, and the rest of the run is packed beside it. The Debug cheat tab can skip the drop-pod descent and land the seated player at once.

## Meteor cut faces and mine progress

A mined meteor cell now draws closed cut faces, the carved meteor stays in place, mining aim hits the meteor mesh on every side, and the beam shows meteor mine progress.

## Meteor face carve and falling pickups

Mining a meteor face now removes only that cell and redraws the rest as a closed mesh. The mined cell drops rocks from its outer surface, and those rocks use simple collision so they fall and roll.

## Meteor piece mining and rock pickups

Mining a meteor now hits the meteor through overlapping crater ground, sliced pieces keep capped cut faces, and breaking a 1 m piece drops basalt or breccia rocks from the outer surface so they can fall and roll.

## Pickup rocks, meteor mining, and seated locker

Looking at a small rock or a world pickup shows E beside the crosshair. A picked-up basalt or breccia rock stays that rock in the backpack, and two of those rocks grind into the matching sand. A whole meteor mines in the same time as a 1 m piece, and its collision follows the mesh so the side of a large meteor can be mined. E opens the drop pod locker from the seat after touchdown.

## Pickup meshes, cable placement, and ladder climb

Meteor and sphalerite pickups now load their drop meshes. The first cable click shows a tack, and switching items or opening inventory cancels that pending tack. Cable shows as a roll in the hand. Ladders climb up when you look up or walk toward them, and down when you look down or walk away. Electrolyte from basalt sand shares the electrolyte recipe group, and the lead ingot description names the sulfur battery.

## Crafting recipe click no longer crashes

Clicking a recipe in the crafting grid, including cable, rebuilds the details panel. The inventory widget now keeps its scroll boxes alive and skips any that were already cleared, so that click no longer crashes.

## Gas, door, and ladder art origins

Gas tanks, oxygenators, thermal control units, storage containers, doors, and ladders now sit on the floor of a 1 m cell, matching the art origins. Gas lines stay at the cell center and rebuild when a neighboring line, tank, or oxygenator is placed or removed. The tank sight glass scales from empty to full, the oxygenator takes only oxygen, and the door leaf swings away from the player on either hinge.

## Meteors, cable spans, storage, ladders, and gas lines

Broken boulders now leave a sphalerite pickup about 10 percent of the time. There are no sphalerite boulders. Cable hangs from tack to tack, one unit per meter. Meteors sit in medium-or-larger craters, scale to 20 percent of the crater radius, slice when mined, and drop pickups. Storage containers, ladders, gas tanks, gas lines, and the device door, oxygenator, and thermal control unit meshes are in play. A gas tank holds one gas at a time and feeds an oxygenator only through connected lines.

## Device art for gas gear, door, thermal unit, storage, and ladder

Device meshes for a 1 m gas tank, hard gas lines, a 1 m oxygenator, a sci-fi door, a thermal control unit, a storage container, and a ladder are in Content. Each piece fits its voxel space and looks like a machine or building part rather than a cube. Item files still point at the old placeholders until those meshes are wired.

## Pressurized rooms

Sealed rooms can now hold oxygen and heat. Regolith is not airtight. Other rock is airtight, and every rock wall leaks heat at the same rate. Basalt, breccia, and regolith bricks place as 1 m cubes, with a stand-in door. An oxygenator searches up to 32 m and 4096 air cells, says Searching, Enclosed space, or Open space with the reason, and fills the room from oxygen. One oxygen item fills 16 m3. A thermal control unit heats or cools a powered room. Underground temperature now starts at -50 C and still reaches 225 C at 2000 m. The suit stays on.

## Full machine, brick, storage, and ore art

Placeholder machine boxes are gone. Placed furnaces, crafters, generators, solar panels, lights, cables, and the first two batteries now draw their own meshes. Basalt, breccia, and regolith bricks are 1 m cubes with brick faces. Storage container and ladder meshes and icons are in Content. Sphalerite has its own terrain material, and boulder sphalerite drops keep the existing pickup meshes. Galena and cobaltite terrain maps were rebuilt with the same pass.

## Suit power pauses with the machine screen

Power from suit stays on only while that crafter or furnace screen is open. Closing the screen, turning the switch off, or losing power pauses the job and keeps the remaining time. Opening the screen and restoring power continues from there.

## Suit power switch on machines

A placed crafter or furnace screen shows whether it is powered. If the grid cannot supply it, Power from suit can be switched on. Suit power costs twice the normal craft energy, and the screen shows remaining suit energy.

## Roadmap item art

Placeholder icons are replaced for the bricks, carbon, nitrogen, silicone, glass, silicon wafer, plastic, sulfuric acid, pale ration, lead, zinc, cobalt, cable, batteries, light, solar panel, thermal generator, basic crafter, and basic furnace. Cable art is a handheld roll, a 1 m hanging span about 14 mm across, and a tack. Galena and cobaltite have their own voxel icons and terrain materials.

## Furnace, crafter, and power

Placed machines are in the game: basic crafter, arc furnace, thermal generator, solar panel, lights, cables, and the first two batteries. Recipes, power numbers, and screens live in JSON and Config/machines.cfg. Placeholder boxes and icons stand in until art arrives.

The electrolytic battery is a Survival suit recipe so the first crafter can be built. The furnace recipe is 4 iron ingots, 12 basalt bricks, and 1 copper ingot. The Survival suit repair kit stays. Carbon still has no world source; the cheat menu can give it.

## Meteor and drop art

Twenty-four whole meteor meshes are in Content under Terrain/Meteors: basalt, breccia, and graphite, each in small, medium, large, and extra large, with two shapes. They use new pitted meteor materials based on M_MoonRock. Pickup meshes and icons for basalt, breccia, graphite, gold, diamond, iron, copper, and sphalerite are in Content under Items/Drops. Meteors are not placed or mined in the game yet.

## Retort tabs, meteors taken out

The inventory crafting column now has Crafter and Retort tabs. The G bind is gone.

The stand-in meteor field is out of the game. Placement, sliced pieces, and meteor loot wait until that work is ready.

## Mine times, retort, ores, and meteors

Mine times now follow the decided table, from ice at 1.5 s through wolframite at 20 s. Surface rocks drop basalt or breccia, and the smallest rocks can be picked up with E.

The suit retort opens with G and spends 0.25 suit energy per second. It melts ice, splits water, refines graphite into carbon, draws nitrogen from regolith sand, and fires sand into bricks. The suit crafter keeps electrolyte, pale rations, cable, and the cheaper recharger.

Galena, sphalerite, and cobaltite spawn in their layers. Diamond ore can also drop a gemstone. Meteors sit in one third of medium-or-larger craters and break down into pickups. Graphite comes only from meteors.

## More ore in the ground

Ore curves are higher, the spawn multiplier is 6, and pocket noise fills more of each site. Rarity numbers were lowered a little, cristobalite stays more common than iron, and ore now shows 80 percent ore with 20 percent host rock.

## More ore sites, iron up, copper down

Ore sites are 8 m on a side instead of 10 m, so each chunk holds more sites. Native iron rarity rose from 9 to 9.4, and native copper rarity fell from 5.8 to 5.4.

## Roadmap and design picture moved to Markdown

NEAR_ROADMAP.md is gone. ROADMAP.md now holds the work still ahead in three sections: Needs to happen now or next, Critical additions, and General additions. The long roadmap sits under General additions. The first two sections are empty because the near roadmap had only the finished minimap.

Astrosol_Design.md is the full design picture, including the mine layers, caves, and the mined materials list. Astrosol_Design_Diagram.drawio is still in the project.

## Changelog converted to Markdown

CHANGELOG.md is now a Markdown file. A new section goes at the top with _grok-tools/changelog_add.py, and older sections stay as written.

## Minimap, louder suit sounds, and a flashlight that remembers

A minimap now has its own MAP tab on the wrist display and shows on the drop pod NAV screen. It turns with the player, shades ground white at the player's altitude and gray above or below, leaves holes black, shows tunnels underground, and marks the drop pod.

The flashlight click and the suit hum are louder. The hum stops while the suit has no energy.

When suit energy runs out, the flashlight goes dark silently and comes back on by itself once energy returns.

## Live drop pod screens, more ore, and grouped recipes

The drop pod now has live screens in the wrist display style. One shows suit vitals, the NAV screen reads MAP OFFLINE until the minimap exists, and two show altitude, descent speed, outside temperature and radiation, and the time. They go dark when the hatch blows.

Ore is three times as common and stands out more from its host rock. Native iron is most common high in the breccia, native copper low, and cristobalite is spread evenly. Curves were rescaled to leave room below 100, with a new ore_spawn_multiplier in Config/ores.cfg.

Only regolith, breccia, and silica sand can be crafted. Other sand recipes and the recipes that use them are switched off. Recipes that make the same thing share one icon with an or between the options. Metals and electrolyte moved to Materials.

The Grox panel background is more see-through, the warning triangle is now an outline, and the pause menu has a mouse sensitivity slider that is saved.

The fabric sound needs a faster turn and picks from three variations. Opening and closing the backpack or a container now makes a sound.

## Drop pod fall sound

Falling out of the drop pod now has its own sound, pod-fall.ogg. It starts as the player is carried out of the seat and follows the whole exit, from hitting the ground to standing up. pod_fall_volume in Config/audio.cfg sets its loudness.

All drop pod sounds now load from assets/audio/pod-sounds.

## Longer, cinematic drop pod exit

Falling out of the drop pod now takes about 8 seconds, up from 3. After tumbling out, the player looks at the sky away from the sun, turns toward the sun, props up on one hand to check vitals on the wrist display, and then stands up.

The wrist display lights during that check, and controls stay locked until the player is standing.

## Numeric ore rarity

Ore rarity is now a number from 1, the rarest, to 10, the most common, and accepts decimals. It replaces the rarity words and site_span. The 16 ores were converted to keep nearly the same spawn rates. Config/ores.cfg sets the chance at each end of the scale, and an ore with a missing or invalid rarity is skipped and logged.

## Converter multiplier cleanup

The unused matter_converter_multiplier setting is gone from Config/mining.cfg. Each tool's converter_multiplier in its equipment file is the only mining speed setting. A tool without one uses 1, and a tool with a value of 0 or less is skipped at load and logged.

## Voxels that yield nothing and refreshed docs

A voxel with an empty yields field can now be mined away. The break takes its usual time and energy and adds nothing to the backpack, so it works even when the backpack is full. No voxel in the game uses this yet.

The roadmap, design diagram, and README now say the suit can come off only inside a room pressurized with oxygen. That waits for pressurized rooms.

GAME_RULES.md now matches the current flashlight key and range, sound folder, sky tilts, glare dimming, and hidden torso. A project rule keeps all documentation current after every change.

## Full content creation guide

CONTENT_GUIDE.md in the project root replaces assets/content/GUIDE.md. It covers voxels, ore spawning, rock layers, items and held models, consumables, equipment, recipes, UI screens, starting supplies, sounds, and controls.

Each section has a short summary and a full guide with every field, art conventions, related settings, a working example, and troubleshooting. A walkthrough carries a new ore through to a usable consumable, and the closing sections describe the systems that still need C++.

## Shared UI, wrist cursor, and grouped controls

Inventory and container screens now come from one shared UI system. JSON templates in assets/content/UI arrange reusable blocks, and any content file can pick, adjust, or replace its screen with a ui block. Config/ui.cfg holds the new gray, white, and blue look, which the HUD and debug menu share.

Tab opens the backpack beside the crafter. Crafting has search, a craftable filter, category tabs, a progress bar, and cancelling of queued jobs. Amount controls and the Craft button sit in the details panel.

Escape opens a pause menu with Resume and Quit game.

Raising the wrist display keeps the mouse on the crosshair. R frees the cursor and locks it again, and the scroll wheel flips pages. With the wrist down, the wheel changes hotbar slots. Controls are grouped so a key can do different jobs in play, on the wrist, and in menus.

## Combined recipe icons and a larger held stack

A recipe with more than one output now shows all of them in its icon, both in the recipe list and in the crafting queue. Oxygen and hydrogen appear side by side.

The stack on the cursor was stuck at a small default size. It is now 10 percent smaller than the icon in an inventory slot.

## Radiation thresholds and a louder suit hum

Dose now rises only from 0.5 rads per second up, holds steady from 0.1 to 0.5, and recovers only below 0.1. Recovery no longer offsets gain, so dose climbs faster in the open.

The radiation sound stays silent below 0.5 rads per second.

The suit hum volume went from 0.08 to 0.12.

## Content files, new recipes, footprints, and a tabbed debug menu

Voxels, items, consumables, equipment, recipes, ore spawns, and rock layers now load from JSON files in assets/content. The fixed lists in C++ are gone. Adding a file adds content, and assets/content/GUIDE.md explains the fields. A broken file is skipped and named in the log. Config files hold settings from here on.

The eight retired ores are removed. Iron, copper, and aluminum ingots now come from native iron, native copper, and anorthite, with aluminum at Basic tier.

There are 34 recipes across all five tiers, covering every ore and rock layer, plus a suit repair kit. Recipes can have any number of ingredients and outputs. Tiers above Survival are reachable through the debug menu for now.

Radiation dose raises a minor alarm at 35, a major alarm at 50, and a critical alarm at 80. The dose bar is marked at 50 and 80, and heavy damage starts exactly at 80.

Steps and landings leave boot prints in regolith. Prints last one day cycle and fade near the end.

F1 or / opens a tabbed debug menu with fly, noclip, instant mine, unlimited jet, crafter tier, give items, time of day, sky speed, teleport, world seed, chunk borders, an info overlay, hide HUD and helmet, game speed, and clear footprints.

Item and equipment icons moved out of Content/Astrosol/UI/Icons into an Icons folder inside each thing's own folder.

## Longer jump jet burn

The survival suit's jump jet now burns for 3 seconds, up from 2. A full refill takes 12 seconds.

## Free air steering and step lift

Steering in the air with the jump jet on no longer costs stamina. Only firing the jet does.

The view now rises an extra 8 cm between footsteps, and 12 cm while sprinting, for a floatier feel.

## Suit sounds, alarms, and sprint animation

The suit now has sounds for the sunshade, a background hum, fabric on quick head turns, wrist switches, radiation, the jump jet, and footsteps. Footsteps lean slightly toward the side of the foot that lands.

Breathing is quieter at rest, labored while sprinting or low on oxygen, and strained when oxygen runs out. Low health brings grunts, hunger growls, and thirst brings a dry mouth.

Minor, major, and critical alarms sound as stats get worse. Hydrogen, food, and suit energy are the less urgent group. The warning triangle moved above the crosshair and shows white, orange, or red.

Sprinting works only forward and on forward diagonals, and uses its own sprint animation.

## Footstep markers on suit movement

The jog and sprint animations now carry a marker wherever a foot touches the ground. Game code can use those markers to play a random footstep sound. The sounds still need to be hooked up in game code.

## Moon walk and sprint animations

Walking in the suit is now a slower, low-gravity lope. Each step is a short push followed by a float to the next, about 1.4 steps a second instead of 3.7, and the view rises and falls gently with each hop. Movement speed is unchanged.

A forward sprint animation and a matching version with the wrist display raised were added as A_SuitV2_sprint_forward and A_SuitV2_wrist_sprint_forward. They still need to be hooked up in game code.

## Floating off ledges and jet steering

Moving over a drop now lifts you off the ground when following it down would take more than 1.5 m/s of downward speed, a quarter of normal walk speed. The drop has to be at least 1 m.

There is no steering in the air unless the jump jet is on. Steering with the jet on spends stamina at a fifth of the firing rate.

The breathing loop is slightly quieter, at volume 0.28.

## Jump jet, sprint, and climate control

C switches on the suit's jump jet. Press Space in midair, or hold it through the top of a jump, to fire it. The jet slows a fall and then lifts. The survival suit gives 2 seconds of burn, which refills over 8 seconds from a 60 second hydrogen tank. Running the burn out locks the jet until half has refilled.

A half circle under the crosshair shows the burn left, and an exclamation point warns of low hydrogen. An H2 bar sits under SUIT on the wrist display, hydrogen items refill 40 percent, and the cheat menu has a hydrogen row. Fall damage now uses landing speed.

Hold Left Shift to sprint at 1.5 times speed, using food, water, and oxygen 1.5 times as fast.

Food, water, oxygen, suit wear, flashlight drain, and radiation buildup are half as fast. Core temperature changes at one third of its old speed.

Raising the wrist display frees the mouse. Click the VITALS, ENV, and SYSTEMS tabs to change pages. The mouse wheel no longer does. SYSTEMS holds a CLIMATE switch that spends suit energy to keep core temperature at 37°C, costing more the further outside temperature is from it.

## Beam circle shows mine progress

The mining progress bar above the crosshair is gone. The circle where the beam hits now shows progress, growing evenly from a 6 cm radius to 40 cm at the break. Its sizes are in Config/mining.cfg.

Mine progress now belongs to one block or one rock. Moving the crosshair to a different one starts the mine over.

## New converter beam, pod alarm rhythm, and breathing

The matter converter has a new beam. A white-hot core sits inside a blue glow, wrapped in spiraling strands and drifting motes. Pulses flow toward the converter when mining and away from it when placing. Where it hits, a flare, rippling rings, sparks, and a soft blue light show, and they build as a mine nears its break. Settings are in Config/mining.cfg, and the build scripts are in assets/source/world_setup/converter_beam.

The drop pod alarm now plays and then rests for as long as the sound itself lasts, so a 1 second alarm gives 1 second on and 1 second off. It cuts off when the hatch blows open and the cabin air escapes.

Calm breathing now loops quietly inside the helmet. Its volume is breath_volume in Config/audio.cfg.

## Drop pod sounds and converter aim

The drop pod opening now has sound. An alarm loops in step with the red emergency light and fades out once the player is outside. Rattling plays through the descent, the thrusters roar from the moment they fire, and both ease off over the last 4 m. Touchdown and the hatch blast each have their own sound. Volumes are in Config/audio.cfg.

The new matter converter now attaches straight to the right hand as modeled, and the fitting code for the old model is gone. The beam starts at the front of the glowing bore, and the arm aims from that same point.

## Rebuilt matter converter

The matter converter has a new model: an off-white armored shell over a dark metal frame, an exposed glowing core, a round glowing muzzle, a top rail, and a curved black grip. All of its lights and accents are blue.

The new model replaces the old parts under the same names, so it sits in the right hand the same way. The inventory icon shows the new model too. Its build scripts are in assets/source/_asset-dump/converter_v2.

## Visible suit torso

The suit's torso now shows in first person, so looking down no longer reveals the open tops of the legs. It stays hidden inside the drop pod. suit_show_torso=0 in Config/suit.cfg hides it again.

## Converter hand nudged up and right

The hand holding the matter converter moved 2 cm up and 2.5 cm right. The grip is unchanged.

## Cool white vitals bars

All five vitals bars on the wrist display are now a cool white with a faint blue tint. They still turn orange when low and red when empty.

## Original converter grip restored

The matter converter sits in the hand the way it did before. The hand stays in its lower right position, so the converter rides a little lower on screen.

## Lower camera, tucked converter, and open-palm items

The camera inside the helmet moved down another 6 mm, which takes the helmet rim out of the top of the view. The wrist display keeps its place on screen. The matter converter sits further into the lower right corner, held so that mostly the tool and part of the thumb show while the wrist and forearm stay below the view. Held items now stand on a flat, open, palm-up hand placed further to the right.

## Wrist trend arrows, wrist clock, and warning triangle

The vitals page now lists health, O2, water, food, power, and suit. An arrow beside each number except health, and beside core temperature, shows whether it rose or fell over the last second. Steady values have no arrow.

The clock moved from the top right of the HUD to the environment page of the wrist display.

One warning triangle replaces the list of warnings at the bottom left. It is yellow when a stat nears trouble and red when a stat does harm or runs out. The matching wrist readout turns orange, then red. Dose and core temperature now warn before damage starts. The food bar is tan so orange stands out.

## Limited look from the drop pod seat

While seated in the drop pod, the player can look up to 80 degrees to either side of the hatch, 160 degrees in all. Look is free again after leaving. drop_pod_look_arc_deg in Config/drop_pod.cfg sets the arc.

## Suit view, wrist, and converter placement

The raised wrist display sits about 2.4 cm higher so the hotbar covers less of it. The matter converter is held further toward the lower right corner, and its barrel now points near the crosshair target so the arm swings less when aiming. The camera inside the helmet moved 5 mm toward the visor and 4 mm down, which shows less of the helmet rim.

## Stronger helmet lamp and restored converter handle

The helmet lamp now lights the ground out to its configured distance. Its brightness had been converted to a tiny Unreal value and fell off so fast that raising the settings barely helped, and helmet_range was ignored. The beam now fades gently like the old Godot lamp, keeps about 30 percent of its light at 50 m, ends at 60 m, and has a softer edge. helmet_energy 2.5 is about half of full daylight up close.

The matter converter handle sits in the glove again. Its mesh had been imported without the turn the other parts have, which left it floating about 7 cm to the side.

## Floatier jumps, terrain glow, caves, and shelter

Gravity is now 5 m/s2 for the player, falling rocks, and the drop pod hatch. A jump rises 2.1 m and lasts about 1.8 seconds. jump_height in Config/player.cfg replaces jump_speed. Fall damage keeps its speed limits, so it now starts near an 8 m drop and the heavy fall near 20 m.

Sunlit terrain, rocks, boulders, and dust give off a faint glow that fades with the sun and drops to 20 percent under the sunshade. The sky, suit, held items, mining beam, and drop pod are left out, and Unreal bloom stays off. Settings are in Config/sky.cfg and Config/dust.cfg.

A new cave generator replaces the old one. Winding tunnels join into networks through stacked bands down to bedrock, along with curving ravines and lobed caverns. An entrance appears about every 125 m, away from the landing site and crater ice. Rocks stay off entrances, streaming loads down to their floors, and the shadow and dust maps include them. Settings are in Config/caves.cfg.

Shade and cover now affect radiation and heat, following the old Godot game. Terrain, boulders, and the drop pod block the sun and the gas giant. Roofs, tight shafts, and deep pits pull temperature toward the underground value, which rises from -20 C at the surface to 225 C at 2000 m. Settings are in Config/temperature.cfg.

## Galaxies removed from the sky

The five galaxies are gone from the starfield. The stars and the background sky are unchanged.

## New suit and wrist display

The player now wears the SuitV2 suit built for Unreal. The suit and animation code was rewritten for its skeleton, which removes the workarounds for the old Godot rig. The camera, converter, flashlight, and oxygen leak attach straight to the suit's sockets. The old suit files stay in place because the new visor shares their materials.

Movement eases through a blend space between a new idle and jogs in four directions, diagonals included. Every animation change blends smoothly. The right arm holds the converter while the left arm moves the sunshade or raises the wrist, and the converter keeps working during both. Selecting a consumable puts the converter away and holds that item's model in the right hand.

Hold Q to raise the wrist display and use the mouse wheel to switch its two pages. The vitals page shows health as a heart wave that changes color, speed, and size, with oxygen, energy, food, water, and suit integrity. The environment page shows radiation, dose, outside and core temperature, and altitude. The HUD stats are gone, and a small warning appears at the bottom left only when a stat is critical.

Fall damage below 20 plays a stumble, and 20 or more drops the player to the knees. Leaving the drop pod plays its own 3 second tumble that starts at the doorway and tilts the view onto one side. The new settings are in Config/controls.cfg, Config/player.cfg, and the new Config/suit.cfg.

## Art build sources kept in assets

The scripts that build the game's art, along with the inputs they need, are now kept in assets/source. This covers the version 2 suit and its animations, the drop pod, the surface rocks, the visor, and older art. A README in that folder explains how to rebuild each one.

## Supply locker and inventory transfers

Starting supplies now begin in the drop pod's supply locker, and the backpack starts empty. Look at the locker and press E to open it, either from the seat after landing or later through the doorway. Items left inside stay there for the session. Without the drop pod, supplies start in the backpack.

Opening a container shows the backpack on the left and the container on the right. Shift and left click moves a stack across, and the Take all and Store all arrow buttons between the panels move a whole inventory.

Clicking replaces dragging in every inventory. Left click picks up and places a stack. Right click splits a stack in half, and while holding places one item per click. Each inventory keeps one stack per item, so matching items always merge. Middle click now opens the Use menu, and item info shows on hover.

Config/inventory.cfg holds the locker, stack, and layout settings. The new keys are in Config/controls.cfg.

## Unused art source files moved out of assets

assets/art now holds only the 56 files that the game code or assets/content names, mainly the terrain textures used as inventory icons. The other 603 source files, about 970 MB, moved to temp/art_extras/unused_art with the same folder layout. The game uses the copies already imported into Content. temp/art_extras/restore_unused_art.py puts the files back.

## Longer, gentler drop pod landing

The drop pod now starts 500 m up, hangs there for 4 seconds, and then falls at up to 28 m/s. The thrusters fire at 70 m and brake hard to 1.5 m/s by 4 m. From there the pod creeps down to a gentle touchdown, the shake eases off, and the rumble stops. The descent takes about 30 seconds.

In Config/drop_pod.cfg, drop_pod_hold_s, drop_pod_fall_speed, drop_pod_fall_ramp_s, drop_pod_brake_height_m, drop_pod_settle_height_m, drop_pod_settle_speed, and drop_pod_settle_shake replace the old fixed fall, descent, and dust timings.

## Version 2 suit hand poses and straight leak

On the version 2 suit, the fingers line up in a natural grip when pulling the sunshade, and the left hand closes into a fist while the wrist display is raised. The oxygen leak now goes straight out from the crack.

## Version 2 suit leak and wrist movement

The oxygen leak on the version 2 suit is now a faint plume outside the visor glass, and the starburst of streaks is gone. Four wrist_jog clips and BS_SuitV2_WristLocomotion let the player move in any direction while holding up the wrist display.

## Version 2 spacesuit animations

The version 2 spacesuit has 28 animations in /Game/Astrosol/Equipment/SuitV2/Animations, named A_SuitV2_ followed by the clip name. They cover a standing idle, jogging forward, backward, left, and right, jumping, floating, landing, holding the converter or an item, and pulling the sunshade down and up with the left hand. The game still uses the first suit.

Each jog direction has start and stop clips, and two more clips reverse between forward and backward. Ground clips begin and end in the same standing pose, and the head stays level while moving. BS_SuitV2_Locomotion blends idle with the four directions by speed.

Light fall damage is a 0.8 second stumble. Heavy fall damage drops to the knees and hands and recovers in under a second. pod_fall is a 3 second tumble out of the drop pod onto one side. The camera never pitches more than 80 degrees.

The wrist display is now a blank screen with its own material, MI_SuitV2_WristScreen, which shows whatever is set on ScreenTexture. wrist_raise, wrist_hold, and wrist_lower bring it into view. The sunshade now closes at 92 degrees, and the suit meshes have wider bounds so animated parts stay visible. The oxygen leak is SM_SuitV2_OxygenLeak, a small effect for LeakSocket whose gas moves in its material. Integration notes are in temp/art_extras/suit_v2/INTEGRATION.md, and previews are in temp/art_extras/suit_v2/preview.

## Version 2 spacesuit art

A second spacesuit is in /Game/Astrosol/Equipment/SuitV2. It has an off-white fabric body under separate hard armor plates, a chest pack, a backpack with an energy gauge and two thruster nozzles, braces along the arms and legs, a hose, and a display on the left wrist. The game still wears the first suit, and a backup of that suit is in temp/suit_v1_backup.

SKEL_SuitV2 uses the same bone names, positions, and rotations as the Unreal 5 mannequin, plus helmet, sunshade, and camera bones. Like the mannequin, the suit faces +Y with its root on the ground. The sunshade rests raised, and pitching the sunshade bone down 88 degrees lowers it. The skeleton has sockets CameraSocket, ToolSocket_R, HandSocket_L, HandSocket_R, FlashlightSocket, LeakSocket, WristDisplay_L, Thruster_L, and Thruster_R, each with +X forward and +Z up. ToolSocket_R is offset so the 32 cm converter sits with its grip near the palm.

The suit is split into SK_SuitV2_Body, ArmL, ArmR, LegL, LegR, Helmet, VisorGlass, VisorShade, CrackLight, CrackHeavy, and VisorOuter. The glass, shade, and cracks reuse the first suit's materials. VisorOuter is an optional dark visor for viewing from outside and should be left off in first person. Every part shares three small texture sets, tinted by vertex colors, for about 61,000 triangles and 13 MB in Unreal. There are no animations yet. Source files are in assets/art/equipment/suit_v2, and previews are in temp/art_extras/suit_v2/preview.

## Drop pod opening and afternoon start

A new game now opens inside the drop pod. Dust rushes up past the windows for 6 seconds while the pod hangs 100 m up, then the thrusters fire, the camera shakes, and the pod descends over 6 seconds as the rushing dust slows and fades. A red emergency light pulses above the doorway, and a dim white cabin light stays on.

After landing, the player can stay in the seat as long as they like. Inside the pod nothing drains, there is no radiation, and temperature stays safe. Looking at the eject button inside the hatch shows Press E to eject. E blows the hatch off the front with physics, then the player is carried out and tumbles with the hard landing animation, taking no damage.

The pod lands on the flattest ground within 12 m of the start, chosen in the shared world layout, with no rocks around it. The pod and hatch stay in the world. Config/drop_pod.cfg holds the settings and an on/off switch, and the eject key is in Config/controls.cfg. Sounds are not added yet; AAstrosolDropPod::PlayCue marks where they go.

Play now starts at 14:00, two thirds of the way through the day, with the gas giant opposite the sun. day_start_fraction replaces sun_start_elevation in Config/sky.cfg, and giant_start_offset_deg sets the giant's offset. World dust now appears at full strength after load.

## Boulder collision, coverage, and falling rocks

Boulder collision now follows each boulder's shape with a low-detail mesh of about 80 to 220 triangles. The old single hull stood up to 1.8 m off large boulders and blocked open space.

How uncovered a boulder is now comes from 128 points spread over its surface, leaving out the underside. A point also counts when dug-out space lies within 1.2 m outward from it. Before, ground trapped inside large boulders could keep them near 40 percent however much was dug around them.

Dropped rocks and rocks whose ground is dug away now fall with Unreal physics. They collide with the ground, boulders, and each other and stay where they come to rest, which fixes rocks clipping through the floor. New loose objects should use Unreal physics where it works well.

## Drop pod art

Art for the opening drop pod is in /Game/Astrosol/Vehicles/DropPod. SM_DropPod_Body is an acorn-shaped one-seat pod, about 3.4 m tall and 2.6 m wide, with a rounded armored cap, a heat shield, four landing feet, and four fixed landing thrusters. Inside are a padded seat with a harness, a console with glowing screens, wall panels, oxygen tanks, and a supply locker. The pod faces +X and its origin is on the ground under its center.

SM_DropPod_Hatch is a separate mesh with the front window and its own collision, so code can blow it off. SM_DropPod_ThrusterSmoke adds thin smoke rising from the thrusters. The smoke moves in its material, and its Opacity parameter fades it out.

The body has sockets SeatCamera, Seat, Hatch, DoorSill, ExitPoint, InteriorLight, SupplyLocker, ThrusterSmoke, and Thruster1 to Thruster4. Its collision leaves the doorway clear for the player capsule. The cabin needs a point light of about 15 candelas at InteriorLight. No game code places the pod yet. Source files are in assets/art/vehicles/drop_pod.

## Original dust fog restored with faster rise

The dust fog is back to its original pattern, which removes the layer lines from the 3D wisps. The pattern still drifts upward at 0.6 m/s, and the motes keep their latest changes.

## Rising dust wisps and twice as many motes

The dust fog now rises in soft vertical wisps at 0.6 m/s. Its pattern is truly three-dimensional and sampled at points fixed in the world, which addresses the way the dust seemed to rise or slide while walking.

There are twice as many dust motes, about 1200 with the sun up. Motes are now 4 cm across, a little more opaque, and climb about 1 to 3.5 m over 5 seconds.

## Radiation dust over lit ground

Radiation from the sun and the gas giant now lifts a 20 m layer of dust over lit ground across all rendered terrain. Each patch gets dust only from the lights that reach it, scaled by that light's radiation, so the gas giant alone lifts about a third as much as the sun. Dust fades in and out over 10 seconds and fills dug holes that light can reach.

The haze uses the regolith color, glows brighter toward the sun, and turns dimmer and slightly green under the gas giant alone. Fine grain and larger soft patches drift slowly upward. Round motes float near the ground around the player, and their number follows radiation.

Which ground is lit is worked out on background workers from the existing terrain height map, plus a coarser map for distant ground. The fog is drawn in one full-resolution pass with at most 32 samples per pixel, and the GPU animates the motes. Settings live in Config/dust.cfg.

## Cleaner boulder edges and seamless rock texture

The eight medium and large boulders no longer have rows of small spikes and thin flaps along the rims of their flat faces. Those rims are now slightly rounded. Each boulder keeps its overall shape, pits, and rough areas, and its size and volume stay close to the original.

All surface rocks now use a new material, M_MoonRock, that projects the texture onto each rock from three directions and blends them, which removes the hard texture seams. The texture stays fixed to each rock when it turns or changes size, and the rock textures now tile without visible joins. The texture repeats every 5 m on medium and large boulders and every 1.3 m on small rocks and the volcanic boulder, so large boulders look sharper up close.

## Inside-out rocks fixed and rock surfaces lightened

Large boulders B and D and the small basalt block were built inside out, so their outsides were see-through. Their faces now point outward. Shape, size, and collision are the same as before.

The basalt and breccia rock textures now reflect about 5 percent of the light that hits them, up from 0.6 percent, so the flashlight shows on the rocks. The rocks also look lighter in daylight and stay darker than the regolith.

## World features decided before terrain LODs, and farther rocks

The terrain generator now keeps one shared layout of everything placed in the world and fills it for each chunk before building that chunk, at every LOD. Each kind of feature sets the coarsest LOD it is prepared for.

Future features that change the shape of the ground can write into the terrain itself, so every LOD includes them. A standing rule now requires new world features to go through this layout.

Rocks come from that layout and stay meshes. Small rocks draw out to 125 m, volcanic boulders to 175 m, medium boulders to 350 m, and large boulders to 750 m.

Rocks appear only on built terrain, nearest first and in batches. Boulders on coarse terrain sit slightly lower. Collision reaches about 60 m and shadows about 200 m. Mined rocks stay gone at every distance.

## Surface rocks, boulders, and a mining progress bar

Rocks and boulders now cover the moon surface, including craters. Small rocks sit about 11 m apart, with 0.33 medium, 0.1 volcanic, and 0.1 large boulders per small rock. Sizes vary by up to 33 percent, and the same seed places the same rocks.

Boulders block movement and sit 10 to 80 percent buried. A boulder has to be 80 percent uncovered before it can be mined, and a hint shows how far along it is.

The converter mines rocks, taking about 1 second for an average small rock and longer for bigger ones. A small rock gives one Rock item. A broken boulder drops matching small rocks that fall to the ground.

Small rocks fall when the ground under them is dug away. Mined rocks stay gone for the session.

A thin bar above the crosshair shows mining progress for terrain and rocks. Rock settings live in Config/rocks.cfg.

## Sun glare fades in before growing and dims the skybox

The sun glare appears at 15 percent size near any screen edge, fades in, and then grows evenly as the sun moves toward the crosshair.

Looking at the sun dims the whole background skybox to 25 percent of its normal brightness.

The sunshade glare cut now starts and ends halfway through the visor animations.

## Starburst sun glare and terrain that blocks sunlight

Looking at the sun now draws a starburst glare with tapering rays and colored flare spots. It builds from the edge of the screen to the center, where the view is 2 stops brighter. Distant hills hide it.

The sunshade cuts that glare to 20 percent. The cut starts two thirds of the way through lowering the shade and ends one third of the way through raising it.

A terrain height map built in the background blocks sunlight and gas giant light from passing through the ground. Terrain casts shadows from both sides. Sunlight now follows how much of the disc is above the horizon, and neither light aims up from below. Heat and radiation keep their old timing.

## Sunshade 15 percent less yellow and cuts 15 percent more light

The sunshade gold is 15 percent less saturated. Shade opacity went from 0.74 to 0.851, so the pane blocks 15 percent more of the light behind it. The gold the pane adds to the view keeps its previous brightness. Code still does not cut sunlight.

## Long-fought fixes marked as protected

Fixes for mining, spawn, terrain streaming, uphill speed, and crater ice are marked PROTECTED FIX in the code and listed in GAME_RULES.md. The build now stops if the plugin mesher fix for the thin strip between mine holes is missing. Play is unchanged.

## Spike in the middle of a 2x2 dig trimmed

Four holes dug diagonally to each other on the voxel grid leave one solid voxel in the middle, which drew a thin spike up to the old ground height. That spike is now trimmed to a low point on top of the mound. The voxel stays solid and mineable. The same trim applies to a 2x2 dug into a wall or ceiling.

## Diagonal mine holes join, ridge reshape removed

Two holes that meet diagonally on the voxel grid now join into one opening with no thin strip of ground between them, and they share one floor. Collision follows that mesh. The solid voxels beside the gap stay solid and mineable. A single voxel left between two holes in a straight line stays as a narrow wall until it is mined. If the 80 cm sphere leaves the aimed voxel closed, the backup step opens only that voxel. Ordinary terrain is unchanged. The mesher change is saved as PluginPatches/VoxelFree/join-diagonal-holes.patch.

## Mining keeps ore and ice between holes

Mining no longer removes extra voxels between holes, so ore and ice are kept. A thin wall between two holes in a straight line is reshaped into a clean ridge.

## Temporary mine hole removed, thin walls cleared, slope slowdown, tighter remesh

The temporary hole effect that showed a black circle is gone. After a break, a thin wall between nearby holes is cleared, and when two holes meet diagonally the two corner voxels between them are cleared so the holes join. Walking uphill now slows, and downhill keeps normal walk speed. After a break, fewer neighboring chunks rebuild.

## Plugin moved, ranked chunk priorities, spawn hold on terrain collision

The Voxel Plugin Free Legacy install now lives in Plugins/VoxelFree. Stale duplicate binaries were removed, and the plugin and game were rebuilt clean. Before the voxel pool create, game mode writes ranked pool priorities so chunks appear as they generate: RenderOctree 1000000, MeshMerge 100000, AsyncEditFunctions 10000, CollisionCooking 5000, visible collision meshing 100, and visible meshing 10. Other categories stay at the plugin defaults. Mining does not write pool priorities. A break still holds queued LOD until the edited remesh is on screen. On first load the player stays held until a downward capsule sweep hits voxel terrain collision under the player. Spawn hold no longer waits for a visible mesh. Full-detail generator zones still gather accepted craters once. Coarser zones skip that gather and test the same crater cells per column. Finished columns still cache by X and Y, and terrain look stays the same.

## Spawn loads the underfoot surface, generator reuses columns

On first load, play caches the sky-facing surface under the player before spawn bounds are used. Spawn LOD and spawn collision then load the underfoot surface chunk plus air. Spawn depth does not use the 2000 m column fallback. After those bounds are set, play refreshes the invoker so that underfoot box actually loads. Spawn hold waits until that underfoot surface chunk is meshed and has collision, then still checks a downward trace. Hold does not release on a timer. After hold, surface play still loads nearest columns first, sky-facing surface out to 150 m, and the 3 by 3 surface chunk plus one below. The generator stores finished columns and reuses that height and ice. Terrain look stays the same. temp/game.log records the cached spawn surface height, the spawn bounds after that cache, underfoot mesh and collision ready, and spawn hold release.

## Play loads nearest player ground first

Play keeps the Voxel Invoker on the player. After the voxel world creates, play re-reads that invoker so the first load is the ground closest to the player. Spawn hold still waits for collision on the chunk under the feet. Spawn LOD and spawn collision reach the sky-facing surface under the feet, including a sky-visible crater floor. The plugin still meshes chunks closest to the invoker first, and that invoker is the player. The primary invoker keeps the short spawn box until underfoot collision exists. After hold ends, sky-facing surface columns start nearest player columns first: the 3 by 3 loads the sky-facing surface chunk plus one chunk below, and farther columns load only the sky-facing surface chunk. temp/game.log records the play invoker voxel position, the spawn LOD bounds, the spawn collision bounds, and the first underfoot collision hit, plus AstrosolCharacter spawn hold release and AstrosolMoonInvoker surface column start. Ice, blend, the mining hole, LOD 150 m, caves off, and the later underground switch stay as they were.

## Spawn hold waits for underfoot cook

Spawn hold still waits for collision on the chunk under the feet. Before the voxel pool create, visible mesh, visible collision mesh, mesh merge, and collision cooking all sit at 1000000, so the underfoot chunk can cook while the spawn mesh queue is still filling. Pool priorities freeze at create. After spawn, mine remesh stays first: edited-chunk mesh and merge stay at 1000000, and a break holds queued LOD until that remesh is on screen. The primary invoker still loads the short spawn box until that underfoot collision exists. After hold ends, sky-facing surface columns start as already built. temp/game.log records AstrosolCharacter spawn hold release and AstrosolMoonInvoker surface column start. Ice, blend, the mining hole, and the later underground switch stay as they were.

## Surface columns, mine remesh first, floor ice, and visible joins

After spawn, surface play loads sky-facing 32 m columns out to 150 m on the 0.25 s stream timer. The 3 by 3 around the player loads the sky-facing surface chunk plus one chunk below. Outside that ring, only the sky-facing surface chunk loads. Sky-visible crater floors and walls still load, at most 64 m down. There is no 192 m near load. Collision stays a 40 m box. Spawn still waits for underfoot collision. The frame does not wait on remesh. The voxel world stays on 2 threads. Before the pool create, visible mesh, visible collision mesh, and mesh merge sit at 1000000, and collision cooking sits at 1000. On a break, queued LOD work holds until the edited remesh is on screen. The local hole shows first. Cover is measured from the aimed voxel center, so the hole shows with no see-through. Inventory still waits until the aimed voxel is open. Ice sits on craters of radius 6 m and up, covering about 10 percent of the carved bowl, as a noisy blotch on the lowest shaded +Y floor. Ice stops at the floor-to-wall join. The wall and the rim stay bare. The blotch is not a squared pad. MC_MoonLayers is now an instanced collection that blends up to four materials through M_MoonLayersBlend, so ice-to-ground and host joins mix on screen. That blend material keeps the mine-hole clip. CreateGlobalPool stays fixed. The sun look is unchanged. Caves stay off. High detail stays within 150 m. The later underground survival switch is not built.

## Spawn cook, moon material, mine floor, and stop-play

Spawn writes collision-cooking priority 1000000 with the visible mesh, so the underfoot chunk can cook while the mesh queue is still filling. Pool priorities freeze at create. At world start, M_MoonTerrain binds its MineHole collection ids to MPC_MineHoles so the moon material compiles and the ground keeps its look. A failed remesh keeps the old floor. It does not replace that floor with an empty chunk. If a mine remesh reports no chunks, cancelled jobs requeue and the mine cancel ends. Stopping play cancels voxel jobs and waits for those workers before voxel data is released.

## Mine cancel, local hole cover, thinner surface load, floor ice, and blended joins

The frame does not wait on remesh. The voxel world stays on 2 threads. On a mine break, other voxel jobs cancel, including running mesh and cook that abort on cancel. Edited chunks remesh at the highest priority. Cancelled jobs requeue after that mine remesh. Old floors stay until remesh. The local hole shows first. Cover is measured from the voxel center, so the hole shows with no see-through. Inventory still waits until the aimed voxel is open. A solid fin thinner than 15 cm between mined holes is still removed. Surface load is the near 3 by 3 sky-facing surface chunk plus the chunk below. Outside that 3 by 3, only the sky-facing surface chunk loads. Sky-visible crater floors and walls still load. There is no 192 m near load. Collision stays a 40 m box. High detail stays within 150 m. Ice sits on craters of radius 6 m and up, covering about 10 percent of the carved bowl, as a noisy blotch on the lowest shaded +Y floor. Ice stops at the floor-to-wall join. The rim stays bare. The blotch is not a squared pad. Ice-to-ground and host joins mix across one voxel when the runtime blend path works. Ore stays 0.55 host and 0.45 ore. CreateGlobalPool stays fixed. The sun look is unchanged. Caves stay off. The later underground survival switch is not built.

## Mine hole on the break, ice blotch, blended joins, and a brighter sun look

A finished mine still opens the aimed voxel with the 80 cm sphere. After that voxel is open, a solid fin thinner than 15 cm between mined holes is removed. The local hole mesh then shows on the break. Only after that mesh is visible does a clip sphere draw, and that clip is no larger than the local mesh, so the hole shows with no see-through flash. If the local mesh fails, no clip is published and the old floor stays until remesh. When remesh finishes, the local mesh hides and that clip drops together. Inventory, energy, and the break still wait until the aimed voxel is open. The voxel world creates the pool once, with no CreateGlobalPool warning. Ice sits as a noisy blotch in the lowest shaded +Y bowl, following the crater floor-to-wall curve, covering about 10 percent of the carved bowl, with a bare rim. Ice-to-host and host-layer joins blend slightly across one voxel. Ore in host rock stays 0.55 host and 0.45 ore. Looking at the sun is a little brighter: the disc, the glow, and the look-at-sun glare sit about 15 percent above the previous look. The sun lamp and sunlit terrain stay as they were.

## Medium and large volcanic boulders

Four medium boulders about 2 to 3 m across and four large boulders about 6 to 8 m across are in Content under /Game/Astrosol/Terrain/SurfaceRocks/Meshes. They use the same dark volcanic basalt and breccia look as the smaller surface rocks. Scatter code can scale them when they are placed. They are not placed on the terrain yet.

## Spawn hold waits for underfoot collision, floor stays after mining

On first load the player stays held until collision exists on the chunk under the feet. Spawn hold waits for that underfoot chunk, not distant LOD. During the hold, high detail stays the short spawn range. After release, high detail expands to 150 m. After a mine, the floor stays solid. A solid fin thinner than 15 cm between mined holes is still removed. Inventory, energy, and the break still wait until the aimed voxel is open. The old mesh stays on screen until the edited chunks finish remeshing. The hole is still aimed at 40 ms.

## Dark volcanic surface rock set

A scatter-ready set of ten dark volcanic rocks is in Content under /Game/Astrosol/Terrain/SurfaceRocks. The rocks are almost black, jagged, and vesicular, with basalt and breccia materials, so they stand apart from the light gray-tan regolith. They are not placed on the terrain yet.

## Farther LOD, shaded ice splotch, mine hole, and brighter sun

High-detail terrain now stays within 150 m of the player. Collision stays a 40 m box. The far mesh still paints ice from the finished column. Ice sits on craters of radius 6 m and up as an irregular one-block splotch in the shaded +Y floor-wall crevice, covering about 10 percent of the carved bowl, with a bare rim. A finished mine opens the aimed voxel with the 80 cm sphere and does not draw a clip hole. Visible remesh of the edited chunks is prioritized, and solid slivers thinner than 15 cm in that edit are removed. The hole is aimed at 40 ms. That 40 ms is not guaranteed, because the frame does not wait. The sun path is tilted 23 degrees. The sun lamp, corona glow, look-at-sun glare, lens flare, and sunlit terrain are 25 percent brighter. The visor shows a slight warm glint when the sun is in front of the look.

## Sunshade less yellow and a little darker

The sunshade gold is less yellow than the last pane. The pane is a couple percent darker, and it cuts a couple percent more of the view when it is down. Code still does not cut sunlight.

## Rolling hills, rounded craters, and shaded +Y ice

Hills are about 2.5 m tall and more rolling, with one shorter wave on the long rolls so crater bowls stay readable. Every crater rounds the floor-to-wall join and the wall-to-rim join. Large, huge, wide, and basin walls carry hashed terraces and slumps, and those rims are slightly uneven. Overall climb stays at or under 45 degrees, and local terrace faces stay at or under 60 degrees. Bowl depth stays half the radius with a 2.5 m floor. Ice sits on craters of radius 6 m and up, covering about 10 percent of the carved bowl as a noisy one-block sheet on the shaded +Y floor band against that wall plus the lower wall. The rim stays bare.

## Crisp visor cracks and a darker sunshade

The visor scratches and the light and heavy crack lines now have hard edges, so they read as cracks instead of soft smudges. The sunshade gold is a little less yellow, and the pane cuts more of the view when it is down, so sunlit regolith stays easier to make out. Code still does not cut sunlight.

## Craters, 60 degree walk, and steadier converter arm

Crater spawn is 33 percent lower. Medium, large, huge, wide, and basin craters stay separate. Micro and small craters stay separate from each other and from medium and large craters. Micro and small craters may sit on huge, wide, and basin floors at 0.25 of the surface rate, and on those sloping walls at 1/12 of the surface rate. Crater and basin walls stay at or under 45 degrees. The player can walk up ground as steep as 60 degrees, and walking uphill slows from flat speed down to 50 percent slower at that 60 degree climb. The converter arm aim eases over 0.25 seconds, and a sudden crosshair jump, such as the ground opening under a mine, eases over that same 0.25 seconds. Bowl depth, rim height, and crater ice stay as they were.

## Mine floor stays until remesh, caves stay off, shallow wide load

A mine break no longer clips a black circle through the old floor. The old ground stays on screen until the edited chunks finish remeshing, then the new hole appears. Inventory, energy, and the break sound still wait until the aimed voxel is open. Caves stay off through caves_enabled=0, and the tunnel, ravine, and cavern code stays in place. Surface play loads 64 m down in the wide view, and a 40 m circle around the player loads 192 m down. Play start no longer recreates the voxel world to change thread count, so the CreateGlobalPool warning stays gone.

## Crater climb to 50 degrees

The player can walk up ground as steep as 50 degrees, so a regular crater wall no longer traps the suit. Walking uphill slows from flat speed down to 25 percent slower at that 50 degree climb. Flat ground and downhill keep normal walk speed. Ground steeper than 50 degrees stays unwalkable. Crater and basin walls lengthen as needed so the climb from the floor to the rim crest stays at or under 50 degrees, and at least 1 m of floor remains. Bowl depth, rim height, and crater ice stay as they were. The walk limit and uphill slowdown live in Config/player.cfg.

## Covered instant mine hole and faster edited-chunk remesh

A finished mine still opens the solid voxel under the crosshair hit with the 80 cm sphere. The break covers that opening with a local terrain fill, so the dug cell shows as a hole with walls instead of a see-through clip. The local fill stays until the edited 32 m chunk mesh is on screen, then hides. Remesh stays on the chunks that contain the edit, plus a neighbor only when the edit sits within 2 voxels of that chunk edge. Voxel workers run above the default 2 threads, the edited visible chunks take first priority, and collision may catch up after the screen already shows the dug cell. Inventory, energy, and mine.ogg still wait until that voxel is open. If the aimed voxel stays closed, inventory and energy stay.

## Caves are out of play for now

Cave tunnels, ravines, and caverns stay in the generator and in Config/caves.cfg. caves_enabled=0 keeps those caves from carving the moon. The same seed still produces the same terrain and ores. The cave numbers stay in caves.cfg for later.

## Break draws the hole this frame

A finished mine still opens the solid voxel under the crosshair hit with the 80 cm sphere. The break draws a local hole on that cell this frame, so the old surface is gone from the screen before the 32 m chunk remesh finishes. Those chunks remesh after the data edit without waiting on the game thread, and the local hole hides when that remesh lands. Inventory, energy, and mine.ogg still wait until that voxel is open. If the aimed voxel stays closed, inventory and energy stay.

## Mine hole shows on the break

A finished mine still opens the solid voxel under the crosshair hit with the 80 cm sphere. Those edited chunks remesh on the break, so the hole shows with the break instead of a brief moment later. The remesh stays on those chunks and does not wait on the game thread for a second or two. Mesh apply on a tick stays short, so a break does not hold the frame. Inventory, energy, and mine.ogg still wait until that voxel is open. If the aimed voxel stays closed, inventory and energy stay.

## Mine break no longer freezes

A finished mine still opens the solid voxel under the crosshair hit with the 80 cm sphere. Those chunks are asked to remesh without waiting on the game thread, so play no longer stalls for a second or two on each break. Inventory, energy, and mine.ogg still wait until that voxel is open. If the aimed voxel stays closed, inventory and energy stay.

## Mine aim and instant holes

A finished mine now opens the solid voxel under the crosshair hit. Aim no longer steps half a voxel into the surface, which could pick an open neighbor and refuse the break. The 80 cm sphere still centers on that solid cell. After the edit, those chunks remesh and collision updates before inventory, energy, and mine.ogg. Chunk dithering stays off so the hole does not fade in over a second or two. Collision stays on the short box around the player. If the aimed voxel stays closed, inventory and energy stay.

## Hold mining finishes the break

Holding the converter on regolith now finishes the mine. The 80 cm sphere edit runs on the break, remeshes those chunks, and opens the aimed voxel if that sphere left it closed. Inventory, energy, and mine.ogg still wait until that voxel is open. The mining beam stays only while left click is held, and it hides when the hold ends. A short click still shows the beam and does not mine.

## Visible mining and stop-play invokers

Mining now takes the aimed solid voxel out of the moon. The converter aims half a voxel into the hit, centers the 80 cm sphere on that cell, waits for the edit, and remeshes those chunks. Inventory, energy, and the break sound wait until that voxel is open. If the 80 cm sphere leaves the aimed voxel closed, that voxel is opened and the chunks are asked to remesh. If it still stays closed, inventory and energy stay, and temp/game.log records AstrosolMining break with the aimed voxel and density. Stopping play no longer raises Voxel Plugin PIE errors from tunnel look-ahead invokers. Those invokers now apply their stream settings, then register once, and they enable only if register did not already enable them.

## Spawn hold and player streaming

Play no longer drops the player into empty space at spawn. Terrain now loads around the player, starting with a short range under the spawn hold. The player stays held, with gravity and movement off, until collision exists under the feet. After that, surface play loads sky-visible terrain within chunk render distance around the player. After the player is underground by stream_underground_enter_m and the sky is blocked, chunks load in a sphere around the player so tunnel ends stay generated. Tunnel look-ahead uses collision traces on the stream timer. Stream distances live in Config/world_generation.cfg.

## Playable 2000 m mine

The moon is a playable 2000 m mine again. The solid column runs 2000 m below the local surface, with diagram host layers from regolith through hot peridotite and a 3 m bedrock floor. Cave tunnels, ravines, and caverns carve from Config/caves.cfg. Some open at the surface and some stay sealed. Diagram ores sit in pockets from Config/ores.cfg, and rarity words plus depth-curve percents scale spawn. A missing or two-point ore curve fills a middle peak. MoonWorld uses MultiIndex materials from MC_MoonLayers. Mining yields the host rock, crater ice, or the ore in a pocket. Bedrock cannot be mined. On first load the player stays held until collision exists under the feet. Surface play loads a surface band. Underground play loads a neighborhood. Looking through an open tunnel keeps the far end loaded. The whole 2000 m column is not generated at startup. Caves and ore pockets stay continuous across chunk borders because they come from the world seed. Vegetation, cave life, lithium brine, meteors, and Layer 8 ore stay out of the game.

## Regolith grain and visible mining

The moon surface draws MI_regolith again. Surface voxels still write MultiIndex 0, and MoonWorld still uses MC_MoonLayers. M_MoonTerrain now uses the world-aligned triplanar albedo as Base Color. Voxel Basic MultiIndex leaves vertex color RGB at 0 on those single-layer chunks, and multiplying albedo by that color had crushed the ground to flat gray. A finished mine waits for the 80 cm sphere edit, then grants the item, spends energy, and plays the break only when the aimed voxel is open and the edited chunks have been asked to remesh. If that voxel stays closed, inventory and energy stay, and temp/game.log records AstrosolMining break with the aimed voxel and density.

## Streaming stays off the 2000 m scan

The 2000 m moon no longer stalls the frame while chunks load. Terrain generation stays on Voxel workers. Streaming reads a short band around the player on the 0.25 s timer, and look-ahead runs only while the look starts inside an open cave, ravine, shaft, or dug tunnel. Column height, cave defs, and mouth floors are cached by world cell, so GetValues and GetMaterials sample each XY once. Tunnel mouths walk only the mouth air. Mining reads the aimed cell and the edit sphere in one batched voxel read. Spawn hold, the surface band, the underground neighborhood, and stream distances stay as they were. Caves, ravines, caverns, and ore pockets stay continuous across chunk borders.

## Editor load after voxel streaming

Unreal Editor can load Astrosol again. Spawn hold, surface-band streaming, the underground neighborhood, and tunnel look-ahead still read live voxel density, now through UVoxelDataTools instead of the unexported FVoxelData Get template. Play stays as it was.

## Spawn hold and player-band streaming

The 2000 m moon no longer tries to mesh as one huge volume. Fully air chunks above the surface skip, and fully solid chunks skip unless a cave can cut that box. On first load the player stays pinned until terrain collision exists under the spawn feet, then play starts, and that spawn drop still does not count as a landing. On the surface, high detail stays in a band around the player. Underground, load stays in a neighborhood around the player. Looking or walking into an open cave, ravine, shaft, or dug tunnel extends load along that open space. Stream distances live in Config/world_generation.cfg. The 2000 m layers, caves, and ores stay as they were.

## Caves, 2000 m layers, and diagram ores

The moon now carves cave tunnels, ravines, and caverns from Config/caves.cfg. The solid column goes 2000 m below the local surface, with diagram host layers from regolith through hot peridotite and a 3 m bedrock floor. Diagram ores sit in pockets from Config/ores.cfg. Mining yields the voxel that was hit. Bedrock cannot be mined or placed. Suit recipes now smelt native copper, native iron, and anorthite. Vegetation, cave life, lithium brine, and meteors stay out of the game.

## Config files, craters, and shaded ice

Play numbers now live in Config/\*.cfg, so rates, sky, mining, light, sound, start kit, and world generation can be edited and restarted without a code change. Config/controls.cfg remaps movement, look, jump, mine, place, inventory, hotbar, flashlight, sunshade, and the cheat key. Escape stays hardcoded. The moon generates micro through basin craters from world_generation.cfg. Huge radius tops out at 35 m and basin radius at 113 m. Medium and larger craters hold a shaded ice sheet on about 10 percent of the bowl, and mining that sheet yields ice.

## Helmet stays with look while walking

Walking forward or back no longer jumps the visor a couple of degrees and leaves it tilted. The helmet stays on the lagged look while jog_forward and jog_back keep playing on the legs, arms, and body. The camera still copies CameraSocket position, so walk bob stays, and ordinary look stays on the mouse.

## Sun glare follows the visible disc

Look-at-sun glare, brighten, and lens flare now follow how many of 30 points around the sun disc rim the camera can see. One visible point is about 3.3 percent. Thirty visible points is full glow. A partial sunrise, a wall edge, or a blocked center no longer waits for the disc center to clear.

## Cascaded shadows and visor mining lock

Sun and gas-giant shadows now use cascaded shadow maps. Virtual shadow maps stay off because the voxel moon is non-Nanite terrain and was overflowing the non-Nanite marking queue. While visor_down or visor_up is playing, the matter converter cannot mine or place.

## Inventory close, cheat key, and start sky

The inventory and crafting card has an X in the top right that closes the panel. The cheat menu opens with the / ? key. Play begins with the sun about to rise on the east and the gas giant setting on the west. The sun directional light keeps ForwardShadingPriority 1 and the giant lamp stays at 0.

## Gas giant visible again

The gas giant card draws gas_giant_2.png at picture brightness again. The last sky pass had scaled that card down with the sky exposure, and the giant disappeared. Bloom stays off so the sky view does not wash the picture.

## Converter aim socket world transform

The right arm aims from the live tool socket in world space. The socket transform now applies the bone pose first and the mesh world second, so left and right look keep the nozzle on the center crosshair.

## Giant picture color and sun glare

The gas giant card keeps the color of gas_giant_2.png. Sky bloom stays off, and the card brightness holds against the sky exposure, so the giant stays colorful. A white glow sits around the sun. Looking at the sun brightens the view, draws a warm white glare, and adds a light lens flare over the visor glass. Terrain in front of the sun hides that glare.

## Visor brightness cut and milder gold shade

The visor now cuts landscape brightness and keeps the handful of scratches. The sunshade gold is a little less yellow, stays unshaded, and the pane itself cuts the view when it is down. Code still does not cut sunlight. Crack panes stay clear from inside.

## Converter arm yaw and look sweep

The held converter arm now yaws from the muzzle heading toward the crosshair. A steep look falls back to camera or body heading only when the horizontal remainder of that unit heading drops below 0.05. Shoulder_R and UpperArm_R still clamp at 40 and 50 degrees and ease over 0.08 seconds. The nozzle stays on the center crosshair as look sweeps up and down. A miss puts that crosshair point 2 m along the look ray, and the beam ends on that same point.

## Converter hold facing, grip, and shoulder hinge

The held converter sits on ToolSocket_R with the muzzle pointing forward and the top facing up. The grip mesh is drawn with MI_grip. Shoulder_R and UpperArm_R still aim the converter at the crosshair, and look up and down hinges the right arm from the shoulder. The converter stays on the socket at identity. Aim still clamps at 40 and 50 degrees and eases over 0.08 seconds.

## Gas giant brightness and faint rings

The gas giant uses the original gas_giant_2.png again. The earlier card bake cut the faint rings and darkened the disc. Near-black on the giant still reads as transparent, and the faint rings stay on the card. Giant orbit, lamp fade, warmth, and radiation stay as they were.

## Godot gas giant picture

The gas giant is gas_giant_2.png again, the same picture as the old game. The disc keeps that picture’s color depth, and the rings stay faint on the same card. The separate heavy rings card stays hidden. Giant orbit, lamp fade, warmth, and radiation stay as they were.

## Converter socket lock, arm aim ease, and helmet horizon pitch

The held converter stays on ToolSocket_R at identity. The mining tick no longer turns the converter mesh in world space. The right arm still aims after hold_tool: Shoulder_R takes the coarse yaw and pitch, then UpperArm_R takes the rest. Those turns still clamp at 40 and 50 degrees and ease over 0.08 seconds. The first hold_tool pose no longer clears that ease, so the arm can leave the hold. Aim still pauses during visor_down and visor_up. The beam still starts at the live muzzle and ends on the crosshair. Helmet lag still eases over 0.05 seconds and stays within 12 degrees of the live look. Helmet pitch now follows the same signed look pitch as the camera, so crossing the horizon no longer snaps the helmet.

## Handful of visor scratches

VisorGlass stays mostly clear. A handful of scratches remain on the pane, and the field of tiny dots is gone. The light and heavy crack panes stay clear from inside, and the crack lines stay readable. Helmet lag, camera attach, look limits, the hidden torso, and the held converter stay as they were.

## Clear visor glass from inside

VisorGlass is unshaded clear glass with faint scratches and smudges, so sunlight does not wash the pane and the view stays see-through from inside. The light and heavy crack panes stay clear from inside, and only the crack lines raise opacity. The visor draws in front of the sun and the gas giant, so those sky cards are seen through the glass. Item glass stays on M_Glass. Helmet lag, camera attach, look limits, the hidden torso, and the held converter stay as they were.

## Visor edge, helmet ease, converter arm aim, and sun shading

Worn suit, helmet, visor, crack, and leak meshes no longer act as occluders, so terrain at the visor-helmet edge stays drawn during a lagged turn. Those meshes still cast shadows. World occlusion stays on. Near clip stays 5 cm. Helmet lag ease is 0.05 seconds. Yaw and pitch still stay within 12 degrees of the live look. While the converter is held, the right arm aims after hold_tool: Shoulder_R takes the coarse yaw and pitch, then UpperArm_R takes the rest. Those turns clamp at 40 and 50 degrees and ease over 0.08 seconds. The arm stays on the right. Aim pauses during visor_down and visor_up. ToolSocket_R stays at identity. After the arm aim, the nozzle still points at the center crosshair, and the beam still starts at the live muzzle. The sun is the forward-shading directional light. The giant lamp stays at priority 0. Both lamps still light and cast shadows.

## Gas giant and standing converter hold

The gas giant is in the sky. At play begin it is just crossing the western horizon, opposite sunrise, near +10 degrees and setting. The sun and stars stay locked on a 10 minute turn. The giant orbit is 11 minutes and tilted 15 degrees. The giant lamp is a faint green directional light that fades from -8 to 8 degrees and casts shadows while lit. When the giant covers the sun, the sun disc goes behind the giant and the sun lamp goes dark. The giant adds up to 12 C and 2.3 rads per second, scaled by its lamp fraction. Dust and motes stay out. Standing with the converter equipped now keeps the hold_tool arm, because a parked visor overlay no longer replaces the right arm. Converter aim runs after that frame's suit pose, so the nozzle stays on the center crosshair. The right arm stays on the right.

## Clear visor glass

VisorGlass is clear glass with faint scratches and smudges, and it stays see-through from inside. The light and heavy crack panes stay clear glass from inside, and the crack lines stay readable. A new run still starts at 50 percent suit integrity, so CrackLight is already showing. Helmet lag, camera attach, look limits, the hidden torso, and the held converter stay as they were.

## Helmet nod

Look up and down nods the helmet. Look left and right turns it. Helmet look yaws around mesh up, then nods around the lagged right axis, the same as the old game. The camera still sits at CameraSocket and looks out through the visor. Helmet lag stays 0.10 seconds, and yaw and pitch stay within 12 degrees of the live look. Look limits, visor materials, the hidden torso, and the held converter stay as they were.

## Suit skeletal materials

Suit masters M_Glass and M_OpaquePBR now compile for skeletal meshes, and the suit material instances were saved with that flag. VisorGlass and the crack panes stay see-through from inside, so the camera looks out through the visor instead of an opaque default surface. A new run still starts at 50 percent suit integrity, so CrackLight is already showing. Helmet lag, camera attach, look limits, the hidden torso, and the held converter stay as they were.

## Visor crack panes

A new run starts at 50 percent suit integrity, so CrackLight is showing. That pane sits on the visor and was opaque suit-shell, so the camera looked at the inside of the helmet even after CameraSocket sat at the eye. CrackLight and CrackHeavy now stay see-through from inside, the same as the old game. HelmetFloor draws both sides so the neck seal is visible from the camera. SuitBody stays hidden from the camera. Ordinary look stays on the mouse. During fall_damage the camera follows the visor. The player should see the helmet edge, both arms, and the legs through the visor. Look limits, helmet lag, the hidden torso, and the held converter stay as they were.

## Sound source import prompt

The editor no longer asks to import nine sound files on launch. The SoundWave assets in Content/Astrosol/Audio now read their source oggs from assets/audio. Play still loads those same nine sounds. The ogg copies stay out of Content, so Unreal does not treat them as new files to import.

## Visor camera

The worn suit now sits on the pawn at the pelvis, the same as the old game, so CameraSocket stays at the helmet eye. The camera sits at CameraSocket and looks out through the visor. Ordinary look stays on the mouse. During fall_damage the camera follows the visor. The player should see the helmet edge, both arms, and the legs, not the inside of the head or body. Look limits, helmet lag, the hidden torso, and the held converter stay as they were.

## Suit, helmet, unique hotbar, and visible F1

The player now wears the suit and helmet. The camera looks out through the visor from CameraSocket. The helmet, both arms, and the legs stay drawn, and the center torso stays hidden from the camera. The whole suit casts shadows onto the ground, the arms, the held converter, and the rest of the body, following the sun. Hidden parts, including the torso, still cast those shadows. Look down stops 5 degrees above straight down, and look up stops 5 degrees below straight up. The helmet follows look with a short lag and stays within 12 degrees of the live look. Jump, float, land, and fall_damage play from the suit clips. During fall_damage the camera follows the visor and movement stays locked until the clip finishes. H toggles visor_down and visor_up, and a second H waits until the current clip finishes. The shade stays rendered while parked. Code does not paint a yellow tint or cut sunlight. At or below 50 percent integrity CrackLight shows. Below 20 percent CrackHeavy shows, oxygen_leak loops, and gas-leak.ogg loops. The flashlight moved onto the upper right of the helmet, outside the shell, and still starts off, toggles with F, keeps the 42 degree cone, and drains suit energy. A faint red interior helmet light stays on, does not drain energy, and does not light terrain. The flashlight and the interior light cast no shadows. The held converter stays on ToolSocket_R, still points at the crosshair, and now casts shadows. A hop does not hurt. Landing faster than 9 m/s deals 4 health per extra m/s. The spawn drop does not count. Falls wear the suit at 5 percent of that damage. Dragging a backpack stack onto a hotbar slot assigns that stack. Pressing 1-9 while hovering a backpack stack does the same. One stack occupies only one hotbar slot. Assigning it to a new slot, by drag or by 1-9, clears the old slot and puts it on the new slot. The backpack stack itself stays in the backpack. Right-click still clears a hotbar slot. The inventory hotbar row and the HUD hotbar refresh after assign. F1 opens the visible cheat menu in the play window. The DEV panel shows instant craft, Pause all, Refill all, Empty all, and a row for each of the eight stats. Escape still closes it. F stays the flashlight.

## Flashlight light and mined wall grain

F now turns on the camera flashlight so the ground lights. The toggle cue already played. The lamp sits upper-right of the first-person camera, starts off, and keeps energy 1.84, a 42 degree cone, shadows off, listed range 25 m, and hard reach 40 m. Mined walls keep the same tiled regolith as the surface. The ground no longer paints the top texture and stretches it down a cut.

## Content, sounds, and flashlight

Voxel, item, consumable, equipment, and recipe pieces are class instances loaded at game start. Mine time, names, blurbs, pictures, and recipe facts come from those content assets. Stacks use stable piece keys such as astrosol:regolith. Current play still mines and places only regolith, and regolith mine time stays 2 s. Later voxels exist as content and do not spawn yet. A dropped-in mod folder is not in this build. bed.ogg loops at open volume 0.50 from play begin. matter-converter.ogg loops while mine is held with the converter out, even if the ray hits nothing. Place plays place.ogg and a 0.1 s converter blip on a separate player. mine.ogg plays on break. jump.ogg plays on jump. land.ogg plays on land. damage.ogg plays for hits that are not hunger, thirst, oxygen, heat, cold, or radiation. flashlight.ogg plays on flashlight toggle. gas-leak.ogg stays unused until the suit leak ships. There is no music. F toggles a near-white 42 degree flashlight that starts off. The lamp sits slightly upper-right of the first-person camera, follows look, casts no shadow, and is not a projector. Energy is 1.84. Listed range is 25 m and hard reach is 40 m. While the lamp is on it drains 0.02 suit energy per second on the 0.25 second survival timer. Paused suit energy lets that drain skip without turning the lamp off. Empty suit energy turns the lamp off. Each toggle plays the flashlight cue. F1 stays the cheat menu. The interior helmet fill light stays out until the helmet ships.

## Mining beam laser look

The mining and placing beam is an unlit laser. The cylinder glow, the core, and the oval pulses share the same blue. The beam and pulses cast no shadow and take no lighting or shading. Oval pulses travel 30 percent slower than before and are slightly longer along the beam. Beam thickness, the muzzle-to-crosshair path, and the mine and place travel directions stay as they were.

## Held converter aim nudge

The held converter still re-aims from the live muzzle on the mining tick. The visible nozzle now sits 3 degrees more to the right and 3 degrees more up in the first-person view. Mining and placing still shoot at the crosshair. The beam still starts at the muzzle and ends on the crosshair. Converter visibility, beam size, and oval pulses stay as they were.

## Converter aim and inventory layout

The held converter re-aims from the live muzzle until the barrel matches the center crosshair. The inventory card is 656 by 776 and fits the equipment row, backpack grid, and crafting queue. Slot cells stay 88. The gray info window stays 240 wide and is now 360 tall. It sits just to the right of the card. Crafting uses that same outside window. The inventory window shows on the inventory page, and the crafting window shows on the crafting page. Both stay visible when empty. Recipe icons sit in a square box, keep their aspect, and are 46 across.

## Converter aim, thinner beam, and persistent info windows

The held converter now reads the nozzle and pommel from the mesh bounds, so the barrel points at the center crosshair instead of facing camera right. The mining and placing beam is one third of its previous thickness. Oval pulses keep their size and travel at one third of the previous speed. Inventory and crafting each keep a small gray info window on the right. Clicking an item or recipe icon highlights it and fills that window. Clicking away clears the highlight and text, and the empty window stays.

## Crosshair, held converter aim, beam, and inventory info

A crosshair sits at the center of the screen. The held matter converter shows only while that mining tool is in the converter equipment slot, and it points toward the crosshair. Mining and placing shoot at the crosshair. The beam is a blue cylinder from the converter to the crosshair, with oval pulses that travel toward the converter when mining and away from the converter when placing. Clicking an inventory item opens a small info panel on the right with a short description and a basic use note. The regolith inventory icon now draws the same albedo as the world regolith.

## Held converter, beam, and inventory drag

The held matter converter now sits in the lower right of the first-person view. The imported parts kept the Blender scene offset, so the assembled tool sat about two meters from the camera. Mining and placing draw a cyan beam with oval pulses. Mining sends the ovals toward the gun. Placing sends them away. One place shows the beam for 0.25 seconds, and holding place keeps it looping. Inventory drag moves only the item icon, and the count stays in the old slot until the drop lands. Backpack slots now have a gap between them.

## First-person suit pieces

The suit in Content/Astrosol/Equipment/Suit is split into SuitBody, SuitArmL, SuitArmR, SuitLegL, SuitLegR, and the helmet pieces. All of those meshes share SKEL_Suit, face Unreal forward, and keep CameraSocket, HandSocket_R, and ToolSocket_R. The first-person camera can hide SuitBody and still draw the arms, legs, and head. The character does not wear the suit yet.

## Inventory drag, Escape, and mining

Right-click a usable backpack stack opens a Use menu. Escape closes inventory or the F1 menu and does not quit from game code. Stacks drag between backpack slots and onto the hotbar. The suit cannot be dragged off. The converter can be unequipped, and mining and placing need it equipped. The backpack has 30 slots. Hotbar counts sit inside the slot at the top right. The matter converter mines and places. A blue beam with balls runs toward the gun when mining and away when placing. Regolith mine time is 2 s. The converter multiplier is 1. Energy on break is the base seconds times 0.1. Place is instant, costs half energy, and waits 0.05 s. Current moon mine yields regolith because the generator is one regolith terrain.

## Unlocked FPS and survival crafting

V-sync stays on and the frame cap is unlocked, so FPS is not limited to 60. The suit crafter shows the Survival recipes in two columns, with Min, count, Max, and Craft. Recipes carry a tier, and a crafter can use its tier or lower. The Survival list is water, oxygen and hydrogen, both sands, copper, iron, and aluminum ingots, electrolyte from either sand, and the basic suit recharger.

## V-sync, world config, and centered cursor

V-sync is on. Config/game.cfg holds the HUD version and the world seed. Seed 0 rolls a new world each load and the file stays 0. Any other seed is fixed, and terrain uses that seed. Tab and F1 show the mouse in the center of the screen.

## F1 cheat menu

F1 opens a cheat menu with instant craft and a row for each of the eight stats. Each row has a number field, Pause, Refill, and Empty, except temperature, which has no Empty. Pause all, Refill all, and Empty all sit above the rows. A paused stat does not change and does not kill. Instant mine and fly stay out because mining and fly are not in the game.

## HUD alignment and inventory icons

HUD stat rows keep fixed slots for the name, bar, value, and arrow, so a change arrow no longer shifts the bars. Inventory slots stay square with a thin outline, and item icons sit inside the slot. The equipment row is centered. The suit icon shows the front of the suit, and the converter icon no longer includes the beam.

## Old survival rates and HUD look

Survival now follows the old suit rates: hunger 80, thirst 70, integrity 50, no idle suit-energy drain, slow core follow, dose gain 0.10, and the old thermal and radiation damage bands. The HUD uses bars, change arrows, FPS, clock, version, and a Grox text panel. Inventory and crafting use the old card, icons, integrity line, queue squares, and Min, Max, and Craft controls. The backpack starts with the old kit, and the hotbar starts empty.

## HUD, inventory, and suit crafting

The HUD shows health, hunger, thirst, oxygen, suit energy, core temperature, exposure temperature, radiation dose, rads per second, and elevation. A 9-slot hotbar sits at the bottom. Tab opens a 24-slot backpack with suit, converter, and 3 upgrade slots. Crafting holds 8 queue slots and the recipe 2 ice to 1 water. Survival drain, crafting, and HUD refresh run on a 0.25 second timer.

## Sun glow and flare

The sun disc and corona are bright enough to bloom. A glow sits around the sun and softens the corona edge. Looking at the sun brightens the view and adds a light lens flare. Motion blur is off, and the starfield rotation no longer converts through a rotator each frame.

## Starfield and sun

MoonWorld now uses the Content/Astrosol/Sky starfield, sun disc, and corona. The realtime sky light no longer asks for a sky atmosphere. The sun and stars stay fixed.

## Regolith ground

MoonWorld ground now uses MI_regolith, with the art albedo, normal, and roughness maps. The material tiles from world position on the smooth voxel surface.

## MoonWorld view

The moon surface sits above the sky ground plane, the player starts above that surface, and the sun lights the ground from above. The play view shows the terrain and horizon.

## Unreal Engine 5.9 setup

AstrosolEditor Win64 Development built on Unreal Engine 5.9. Voxel Plugin Free Legacy loads from addons/VoxelFree. The default map is /Game/Maps/MoonWorld.

MoonWorld uses Marching Cubes, the C++ generator UAstrosolMoonGenerator, and voxel size 100. The pawn is AAstrosolCharacter with a Voxel Invoker. The game mode is AAstrosolGameMode. WASD moves. The mouse looks. Space jumps.

The first compile needed a local VoxelFree VoxelData.cpp explicit-instantiation fix and an Astrosol.cpp log-name fix. Suit, mining, survival, Grox, inventory, and saves are still not in the game.
