# Astrosol roadmap

Features that are not in the game yet. `Astrosol_Design.md` is the full picture of the game, including what already plays. This file is only the work still ahead. Current play lives in `GAME_RULES.md`.

## Needs to happen now or next

Nothing is queued here right now.

## Critical additions

Nothing is queued here right now.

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
From the chosen crater size upward, half the impact sites hold a meteor. The meteor is a sphere about 25% of the crater width, half buried. 97% are graphite. 3% are native gold. Graphite exists only in meteors.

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
The suit can be taken off and swapped, but only inside a room pressurized with oxygen. Everywhere else it stays on. This arrives with the sealed rooms under Building.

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

Refining recipes for every ore are in the game, from tier 0 to tier 4, along with regolith, breccia, and silica sand and the suit repair kit. Sands from the deeper rock layers are switched off. The crafting work below is still ahead.

#### Food production
Food grows past emergency rations, from simple production up to crops.

#### Fabrication chains
Recipes extend from refined materials through components and finished parts to higher tiers.

#### Sodium
Sodium goes into the sodium battery, the third step on the battery ladder. Lithium comes later, from the deep brine, for the two best batteries.

#### Rare earths
Rare earth concentrate gets uses of its own. Neodymium oxide becomes the laser metal.

#### Steel
Steel is iron and carbon. Chromium hardens gear. Nickel toughens it. Hardened steel is steel, chromium, and nickel.

#### Plutonium
Plutonium is refined from uranium. It is never mined.

#### Refined materials
Lithium carbonate, graphite powder, and gold ingots get sources and uses. Art for these already exists in `Content/Astrosol/Items`.

#### Material uses
Every refined material gets a use, such as glass and optics from silica sand. The switched-off rock sands can come back once they have uses.

#### Kits
Med kits get a recipe.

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
Solar works in daylight only. Thorium is the milder first nuclear step. Uranium is the stronger later step. Plutonium is refined from uranium and is never mined. Each gets an RTG and can feed a reactor. Later generators follow.

#### Power storage
Batteries, then capacitors and supercapacitors, hold charge on the same empty-to-full scale.

Batteries, from worst to best:

1. Basic electrolytic battery
2. Sulfuric acid battery
3. Sodium battery
4. Lithium-ion battery
5. Lithium graphite battery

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
Placed shelters, storage, and fabrication machines take over work the suit panel cannot do. Sealed rooms can hold atmosphere. A room pressurized with oxygen is the only place the suit can come off.

#### Conveyors
Ducts move materials from raw to component to finished part to the next tier.

#### Ladders
Ladders can be placed in the world and climbed up and down.

#### Elevators
Long vertical travel is industrial lifts, not flight boots.

#### Automation
Machines run those chains on their own. They share the compute pool with research. The single research focus stays the default.

### Defense

#### Defenses
Weapons, turrets, barriers, and suit armor are researched and built for the deeper opposition.

### Saves

#### Save files
One rolling autosave, about every 5 to 10 minutes, plus as many manual saves as you want. A save keeps the player, inventory, suit configuration, research progress, explored space, and edits. Continue and Load read it.

#### Death
Reaching 0 health kills the player. If you die, you reload. There is no respawn. Death does not drop the backpack and does not reset stats.

#### Settings
Display, audio, and controls from the main menu. Some balance values can be changed here too.

### UI

The shared UI system, with JSON templates and per-object screens, is in the game. Future storage units and machines describe their screens with it.

#### Splash
A splash screen comes before the main menu.

#### Main menu
The game opens on a main menu with New Game, Continue, Load, Settings, and Exit.

#### Pause menu
A basic pause menu with Resume and Quit game is in the game. Saving and settings will join it.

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

#### Meteor cutoff
The meteor cutoff is still open: small, or medium.

#### Backpack entries
The most entries the backpack can hold is still open.
