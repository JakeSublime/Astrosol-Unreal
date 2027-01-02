# Astrosol roadmap

Features that are not in the game yet. `Astrosol_Design.md` is the full picture of the game, including what already plays. This file is only the work still ahead. Current play lives in `GAME_RULES.md`.

## Needs to happen now or next

These are decided. Mine times, sands, the retort, suit recipes, and the new ores are in the game. Current play is in `GAME_RULES.md`. Where this list disagrees with an older note, this list wins. Cable is craftable once silicone is made in the furnace. Cable hangs from tack to tack. Meteors are in the game.

#### Mine times
Ice stays 1.5 s. Energy on break stays mine seconds times 0.1.

| Rock | Seconds |
|---|---|
| Regolith | 2 |
| Breccia | 4 |
| Basalt | 6 |
| Dark basalt | 8 |
| Gabbro | 10 |
| Norite | 12 |
| Pyroxenite | 14 |
| Peridotite | 16 |
| Hot peridotite | 18 |

| Ore | Seconds |
|---|---|
| Cristobalite | 3 |
| Native iron | 4 |
| Native copper | 5 |
| Troilite | 4.5 |
| Galena | 4.5 |
| Sphalerite | 6 |
| Anorthite | 6 |
| Chromite | 7.5 |
| Ilmenite | 10 |
| Taenite | 10 |
| Olivine | 10.5 |
| Thorite | 12.5 |
| Diamond | 14 |
| Merrillite | 15 |
| Cobaltite | 15 |
| Zircon | 17.5 |
| Wolframite | 20 |
| Graphite | 2 |
| Native gold | 3 |

#### Names and materials
Graphite is not used raw. It is refined into carbon first.

Silicone is the sealant. Silicon wafer is a separate item.

Pale ration is the new basic food. The current emergency ration stays, with no recipe yet.

Sodium stays a later surface process. Deep materials that are not needed yet can wait.

Cobalt is for later batteries and hardened tools.

Layer 8 stays open. Casings come later.

Crafted bricks and later crafted blocks are square building pieces. They are separate from world terrain.

#### Sands and bricks
Basalt sand is back on.

- 2 basalt, or 2 basalt rocks, make 1 basalt sand. Level 0.
- 2 dark basalt make 1 basalt sand. Level 0.
- 2 regolith make 1 regolith sand.
- 2 breccia, or the matching rock, make 1 breccia sand.

Regolith sand, breccia sand, and basalt sand can substitute only when a recipe allows those sands. A recipe that names one sand uses only that sand. Nitrogen uses only regolith sand.

Each of those three sands makes its own brick in the retort: 2 sand make 1 brick in 10 seconds. That gives regolith brick, breccia brick, and basalt brick. Each brick is a 1 m cube with its own brick faces. Those cubes now place on a 1 m grid.

Surface rocks and boulders drop their own material. A basalt rock stays a basalt rock. A breccia rock stays a breccia rock. Those rocks grind into the matching sand. The smallest surface rocks can be picked up. They do not have to be mined.

#### Retort
The survival retort starts on the suit. It handles heated Survival recipes. It uses 0.25 suit energy per second.

- 2 graphite make 1 carbon in 15 seconds. Level 0.
- 2 ice make 1 water in 10 seconds. This leaves the suit crafter.
- 1 water makes 1 oxygen and 1 hydrogen in 20 seconds. This leaves the suit crafter.
- 2 regolith sand make 1 nitrogen in 30 seconds.
- 2 matching sand make 1 matching brick in 10 seconds.

Electrolyte stays in the suit crafter: 1 water plus 1 regolith sand, breccia sand, or basalt sand.

The suit crafter still turns 1 electrolyte into 1 oxygen and 1 hydrogen.

#### Suit crafter
- Pale ration: 1 carbon, 1 nitrogen, 1 hydrogen, and 1 oxygen make 2 pale rations. Each restores 15 food.
- Cable: 1 copper ingot and 1 silicone make 3 cable.
- The basic suit recharger takes 1 copper ingot, 1 iron ingot, and 1 electrolyte.

#### Other recipe changes
Sodium no longer comes from regolith sand.

The tier 1 recipe that makes 4 electrolyte from sodium, sulfur, and water is removed.

5 merrillite and 1 sulfur make 3 rare earth concentrate.

2 rare earth concentrate make 1 neodymium oxide.

5 zircon and 2 sulfur make 2 uranium oxide.

Aluminum, troilite into sulfur and iron, titanium sponge, nickel powder, ferrochrome, thorium oxide, magnesium powder, and tungsten powder stay.

Sands deeper than basalt stay switched off.

#### New ores
Galena sits in layer 2, basalt, from 250 to 500 m. Rarity 5.0. Mine time 4.5 s. Default depth curve. 5 galena make 2 lead ingots.

Cobaltite sits in layer 5, norite, from 1000 to 1250 m. Rarity 3.6. Mine time 15 s. Default depth curve. 5 cobaltite make 2 cobalt ingots.

Sphalerite sits in layer 2. Rarity 4.2. Mine time 6 s. 5 sphalerite make 2 zinc ingots. About 10% of broken boulders also leave 1 sphalerite pickup. There are no sphalerite boulders. Small rocks do not drop sphalerite.

#### Diamond
Mining diamond ore always gives the diamond ore, plus a 5% chance of a gemstone. The gemstone can be crushed into diamond grit, and it can have other uses later.

#### Meteors
Meteors are rock meshes, like boulders. Meteor width is 20% of the crater's radius, and never more than 23 m. The biggest basins have a radius of up to 113 m, so the largest meteor is about 23 m across. One third of medium-or-larger craters hold a meteor. Micro and small craters do not. A meteor can be partly buried.

A meteor is basalt, breccia, or graphite.

- About 10% of graphite meteors hold gold.
- About 2% of graphite meteors hold diamond. Diamond also stays in layer 6.
- Basalt and breccia meteors can also hold a mixed-in metal: 45% graphite, 35% iron, 20% copper.

Breaking:

- Done: a meteor is a solid 3D puzzle. Mining removes exactly the aimed piece, and a hole can be dug through. At 5 m or smaller the 1 m piece drops 2 to 6 small pickup pieces.
- Done: above 5 m the aimed 2 m piece comes loose where it sits and falls as a chunk. Mining the chunk breaks the aimed half into small pickups and leaves the other half to mine. Pieces cut off from the ground fall.
- The 1 m pieces are not pickups. The small pieces are, like small surface rocks.
- A basalt pickup is a basalt rock. A breccia pickup is a breccia rock. Graphite, gold, diamond, iron, and copper pickups are rocks of that material. Gold, diamond, iron, copper, or graphite can come as the extra drop. Landscape-style drop art for graphite, iron, copper, gold, diamond, and sphalerite is still ahead.

Graphite exists only in meteors.

Meteors place, scale, break into pieces, mine, drop, and save in the game.

## Critical additions

These are decided. The furnace, crafter, generator, solar panel, lights, batteries, and their recipes are in the game. Placed machines draw their own meshes. Cable hangs from tack to tack. Bricks, storage, and ladders place. Graphite comes from meteors. Current play is in `GAME_RULES.md`.

#### Level 1 furnace
Glass, silicone, silicon wafers, and the basic suit repair kit are level 1. They are made in the basic furnace, not the retort. The furnace is a placed arc furnace. Recipe: 4 iron ingots, 12 basalt bricks, and 1 copper ingot.

- Glass: 2 silica sand, 1 carbon, and 1 regolith sand or 1 breccia sand or 1 basalt sand make 3 glass.
- Silicone: 2 silica sand and 1 carbon make 2 silicone.
- Silicon wafer: 2 silica sand make 1 silicon wafer.
- Basic suit repair kit: 1 iron ingot, 1 silicone, and 1 glass.
- Med kit: 1 glass, 1 silicone, and 1 iron ingot. This can stay as the current med kit for now.

The suit starts at 50% integrity, and the locker holds 3 repair kits. The Survival repair kit stays. The Basic kit is made in the furnace. Graphite comes from meteors and refines into carbon.

#### Level 1 materials
2 carbon and 1 hydrogen make 2 plastic.

Plutonium comes from refined uranium and is never mined.

Sulfuric acid: 1 sulfur and 1 water.

Steel and hardened steel can wait.

#### Machines, power, and lights
The basic crafter and the arc furnace can run from suit energy. Their screen shows whether they are powered. If they are not, Power from suit can be switched on. Suit power stays on only while that screen is open. Closing it, turning the switch off, or losing power pauses the job and keeps the remaining time. Suit draw is twice the normal craft cost. The current craft cost is 0.1 energy per second, so the suit draw is 0.2. If the base cost changes, the suit draw stays twice that cost. The screen also shows remaining suit energy. The crafter lights up when it is on or powered.

Basic crafter recipe, for now: 10 iron ingots, 3 copper ingots, 1 glass, and 1 electrolytic battery. This recipe will change later.

Level 0 power is the thermal generator. It burns 1 carbon and 1 oxygen for 60 seconds. Recipe: 4 iron ingots, 12 basalt bricks, 1 copper ingot, and 1 glass. Its exact power can be tuned later. It should be able to run one basic crafter and a few lights.

Solar panels are level 1: 2 glass, 2 silicon wafers, 1 copper ingot, and 1 iron ingot.

Lights: 1 silicon wafer, 1 silicone, 1 glass, and 1 copper ingot make 5 lights. Lights need power.

#### Batteries
From worst to best:

1. Electrolytic battery: 1 electrolyte, 1 copper ingot, and 1 iron ingot. Made in the suit crafter so the first basic crafter can be built.
2. Sulfur battery: 1 sulfuric acid, 1 lead ingot, and 1 plastic.
3. Sodium battery.
4. Lithium-ion battery.
5. Lithium graphite battery.

## General additions

### Arrival

#### Memory fragments
New materials, first-time damage, research, and set experiences surface corrupted memories. Grox tries to reconstruct them. Upgrading Grox makes fragments easier to notice and read. Full recovery stays optional.

### World

#### Radiation events
Rare environmental events spike radiation above the normal sun and gas-giant rates, then fade.

#### Dust cover
Dust clings to the suit while you are exposed. A faint coat shows on the visor. It is not a bar. The same depth measure that knows when you are fully underground slows the buildup as you go deeper. Fully underground, it stops.

#### Dust and integrity
Cover does not harm the suit until it passes 50%. Above 50% integrity falls very slowly. Above 75% the loss is severe. Above 90% the dust rips the suit quickly. Fully underground, dust does not touch integrity.

#### Destatic
Spending suit energy knocks the charge off and the dust falls away.

#### Cleaning room
A placed block clears the suit more thoroughly than the personal destatic.

#### Biomes
The moon is divided into biomes.

#### Deep anomalies
Deeper ground holds better materials. Below the current ore bands: voids, crystal formations, geothermal features, and materials that exist only at extreme depth. Some radioactive deposits are extreme enough that they need research before they become an RTG.

#### Surface anomalies
Rare finds on an otherwise empty surface. They are not buildings.

### Deep moon layers

#### Meteorites
The decided meteor rule is under Needs to happen now or next.

#### Radioactive deposits
Thorite and zircon give off radiation that can be detected nearby while mining.

#### Lithium brine
Lithium is not a mined crystal. Brine starts in gabbro, not dark basalt, sits in caves that have the greenery, and gets more common as that greenery gets thicker. Exact rates are not set.

### Creatures

#### Deep life
The surface through basalt stays empty of this life. Dark basalt has some fungus, moss, or algae in pockets and caves. Gabbro has denser growth and a very low chance of small insects. Norite always has growth, a higher chance of small insects, and a low chance of small biters. Pyroxenite has lots of the earlier life and a very low chance of large biters. Peridotite has the same life and a high chance of biters. Hot peridotite is the hellish reward layer. Some voids hold their own thin gas. Far enough down, there can be liquid. The surface stays empty. Nothing in this implies a built civilization.

#### Early robot
Early on, a robot can travel with you.

#### Later insect
Later, the companion can be an insect.

### Suit

Survival drain, the wrist display, inventory, the survival suit recipes, climate control, the survival jump jet, and the sprint cost are in the game. The suit work below is still ahead.

#### Taking the suit off
The suit can be taken off and swapped, but only inside a room pressurized with oxygen. Everywhere else it stays on. Sealed rooms can now hold oxygen. Taking the suit off is still ahead.

#### Modular plates
External plates have their own integrity and set how well the suit takes hits. Plates are swapped, crafted, and repaired.

#### Suit modules
Internal slots hold life support, shielding, thrusters, inventory, and tools. Modules wear down and are repaired or replaced.

#### Insulation and shielding
Installed modules give the suit real thermal insulation and radiation resistance.

#### Hydrogen thrusters
A higher suit tier gives the jump jet more thrust and a longer burn. These stay short hops, not sustained flight. The jet gets an exhaust effect.

#### Sprint dust
Sprinting kicks dust up behind you and adds a little extra dust to the suit, including at night.

### Grox

#### Basic lines
Grox names the cause when health starts dropping: cold, heat, radiation, fall, hunger, thirst, or oxygen. One-time lines mark the first mine, first place, a damaging fall, shade, and sunrise.

#### Steady presence
Grox stays with you, so the moon feels less empty.

#### Running commentary
Grox comments on mining, nearby materials and structures, and threats. Some of those comments are obvious. Grox also speaks unprompted.

#### Voice
Grox is heard, not only printed. Player voice is possible later.

#### Material study
A newly found material sends Grox to study its makeup.

#### Grox upgrades
Raising Grox's processing improves how sharply it notices, how well it reads memory fragments, how useful its suggestions are, and how it talks.

#### Ideas
A find or a new craft can give Grox an idea. You send him to research it.

#### Waypoints
The minimap is in the game on the wrist and in the drop pod. From the wrist map, set a waypoint and Grox remembers it. Choose one to return to, and a small arrow guides you there.

### Inventory

The 30-slot backpack, 9-slot hotbar, equipment slots, and the survival suit recipes are in the game. Starting supplies, including med kits and repair kits, begin in the drop pod locker. The inventory work below is still ahead.

#### Material energy
Mined material becomes type-specific energy in the backpack. That energy converts back only into the same material or its refined forms. It has no physical bulk, which is why the pack can hold so much.

#### Backpack mass
The backpack uses mass. There is no limit on how many of one material or item you can hold, and no need for separate stacks of the same material. The pack is full when the mass in use reaches its limit. The most entries the backpack can hold is still open. A different suit, or a suit upgrade, can raise the mass limit.

### Crafting

Refining recipes for every ore are in the game, from tier 0 to tier 4, along with regolith, breccia, and silica sand and the suit repair kit. The decided sand, retort, and furnace changes are under Needs to happen now or next and Critical additions. The crafting work below is still ahead.

#### Food production
Pale ration is the decided basic food, under Needs to happen now or next. The emergency ration stays, with no recipe yet. Food grows past that, from simple production up to crops.

#### Fabrication chains
Recipes extend from refined materials through components and finished parts to higher tiers.

#### Water splitting
Later, a machine can split water into oxygen and hydrogen.

#### Sodium
Sodium stays a later surface process, for the sodium battery. Lithium comes later, from the deep brine, for the two best batteries.

#### Rare earths
Rare earth concentrate gets uses of its own. Neodymium oxide becomes the laser metal.

#### Steel
Steel and hardened steel can wait. Steel is iron and carbon. Hardened steel is steel, nickel, and ferrochrome. Chromium hardens gear. Nickel toughens it. Cobalt is for later hardened tools.

#### Plutonium
Plutonium is refined from uranium. It is never mined.

#### Refined materials
Lithium carbonate, graphite powder, and gold ingots get sources and uses. Art for these already exists in `Content/Astrosol/Items`.

#### Material uses
Every refined material gets a use, such as glass and optics from silica sand. Basalt sand is back on. Sands deeper than basalt can come back once they have uses. Zinc uses can wait.

#### Still later
Steel, hardened steel, plastic amounts beyond the existing level 1 recipes, sodium's later process, zinc's uses, gemstone uses beyond grit, light placement, casings, and crafted square building pieces can wait.

#### Kits
The decided med kit and basic suit repair kit recipes are under Critical additions.

### Tiers

Gear, tools, the suit, machines, crafters, and compute cards share one ladder. Level 0, Survival, is in the game. Recipes for levels 1 to 4 exist and wait for their crafters.

#### Basic
Level 1. The basic crafter is the first machine you place.

#### Intermediate
Level 2.

#### Advanced
Level 3.

#### Ultimate
Level 4.

### Power

#### Cable grids
Cables connect machines. Tiers set capacity and range. Several grids can run at once, each with its own charge from empty to full.

#### Generators
The thermal generator and solar panels are under Critical additions. Solar works in daylight only. Thorium is the milder first nuclear step. Uranium is the stronger later step. Plutonium is refined from uranium and is never mined. Each gets an RTG and can feed a reactor. Later generators follow.

#### Power storage
Batteries, then capacitors and supercapacitors, hold charge on the same empty-to-full scale.

The decided battery ladder and the first two recipes are under Critical additions. Capacitors and supercapacitors still follow the batteries.

#### Grid readout
Selecting a grid shows generation, load, storage, and cable status.

#### What power feeds
Research, automation, and base machines need power.

### Research

#### Compute farms
Compute cards sit in farms and use the same five levels as the other gear. A higher level finishes work faster and draws more power.

#### Research ideas
Finding a new material, or crafting a new item, can give Grox an idea.

#### Sending Grox
If the compute is there, you can send Grox to work that idea. One project runs at a time.

#### Unlock list
Each idea carries a list of recipes, processes, and capabilities it can teach.

#### Chance draws
While the research runs, draws land across the work, spaced fairly evenly. Each draw picks one remaining entry from that list at random.

#### Conclusion
When the research ends, every entry on the list has been learned.

### Building

#### Stations
Placed shelters, storage, and fabrication machines take over work the suit panel cannot do. Storage containers and ladders place. Sealed rooms can hold oxygen and heat. Brick cubes, a door, a gas tank, an oxygenator, a thermal control unit, and gas lines are in the game and use their device meshes. A room pressurized with oxygen is the only place the suit can come off, and taking the suit off is still ahead.

#### Conveyors
Ducts move materials from raw to component to finished part to the next tier.

#### Ladders
Ladders place as 2 m metal sections. Walking into a ladder climbs it. Look up or walk toward the ladder to climb up. Look down or walk away to climb down.

#### Elevators
Long vertical travel is industrial lifts, not flight boots.

#### Automation
Machines run those chains on their own. They share the compute pool with research. The single research focus stays the default.

### Defense

#### Defenses
Weapons, turrets, barriers, and suit armor are researched and built for the deeper opposition.

### Saves

#### Save files
One rolling autosave every 5 minutes is in the game, at `temp/saves/autosave.sav`. It keeps the player, inventory, suit, and edits. Manual saves, research progress, and explored space are still ahead. Load Game reads the autosave. Continue is still ahead.

#### Death
Reaching 0 health kills the player. If you die, you reload. There is no respawn. Death does not drop the backpack and does not reset stats.

#### Settings
Display, audio, and controls from the main menu. Some balance values can be changed here too.

### UI

The shared UI system, with JSON templates and per-object screens, is in the game. Future storage units and machines describe their screens with it.

#### Splash
A splash screen comes before the main menu.

#### Main menu
The game opens on a main menu with New Game, Load Game, dimmed Settings, and Exit. Continue and a working Settings screen are still ahead.

#### Pause menu
The pause menu has Resume, Save, a mouse sensitivity slider, and Quit game. Save writes the rolling autosave and restarts the five-minute timer. Settings will join it.

#### Readouts
Grox keeps a dialogue log. The pack can show its energy list. Research status stays on a readout.

#### Pressure gauge
A pressure gauge reads out on the HUD or the wrist display.

### Progression

#### Gates
Depth, power, compute, and research decide what opens next.

#### Early
Last the first day and night, seal the suit, get ice, oxygen, and power, and finish the first research node.

#### Mid
Grow power and compute, refine materials, automate, dig deeper, and handle threats.

#### Late
Extreme depths, the ultimate compute level, and advanced fabrication. Full memory recovery stays optional.

#### Leave
Around 1000 to 1200 m down, in a column about 2000 m deep, you have the resources and technology to leave the moon. Leaving ends the game.

#### Stay
You can stay instead. The crash came from an anomaly, and going deeper is how you learn what it was. Leaving and staying each have their own cost.

### Feel

#### Suit state
A soft light runs along the inside edge of the helmet. Past about half power, it dims as power falls. Low power, or a falling temperature, forms ice on the inside of the visor. Oxygen and power are felt through the suit, not through bars left on screen.

#### Look
Equipment, tools, and other items are high quality. The galaxies in the sky are much smaller. There are more of them, small enough that a hard look shows a galaxy where a star seemed to be. A streak of the galaxy runs across the sky.

### Game tick

#### Timed tick
An internal tick runs on game time. It is not tied to the frame rate. Electricity, machines, crop growth, and slow buildup such as water or dust on machines advance on that tick.

### Still open

#### Layer 8
Layer 8 contents are still open. No ore is assigned yet.

#### Backpack entries
The most entries the backpack can hold is still open.
