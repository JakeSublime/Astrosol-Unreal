# Astrosol design

The full picture of the game, including what already plays and what is still ahead. Current play lives in `GAME_RULES.md`. Work still ahead lives in `ROADMAP.md`.

Top band is in the game now. Lower band is still ahead. Unreal Engine 5.9. Smooth mineable moon. Density terrain. LOD streaming.

## In the game

Top band of the design. These features play now.

### Movement

- Gravity is 5 m/s². Movement is a low-gravity lope.
- Walking off a ledge floats you on with your momentum.
- Sprinting drains hunger, thirst, and oxygen faster.
- Hard landings deal fall damage. A light fall stumbles. A heavy fall drops you to your knees.
- Steps leave footprints in regolith for one day.

### Jump jet

- Hydrogen fuels the jump jet. A full burn lasts 3 seconds and recharges slowly.
- With the jet on you can steer in the air.
- A gauge shows burn time left, and the wrist shows hydrogen.
- Hydrogen items refill the tank.

### Suit and survival

- Tracks health, hunger, thirst, oxygen, temperature, radiation, suit energy, integrity, and hydrogen.
- Energy does not recover. Falls and radiation wear the suit.
- Climate control holds core temperature with suit energy and switches on and off.
- Med kits heal and repair kits mend the suit.
- The flashlight starts off, drains suit energy, and relights when power returns.

### Drop pod

- A run opens with a descent from 500 m.
- You are safe while hooked up to the pod.
- Live cabin screens show vitals, NAV, and outside conditions until the hatch blows.
- Ejecting blows off the hatch and carries you outside.
- You tumble out, look at the sky and the sun, check your wrist, and stand over 8 s.
- The 30-slot locker holds the starting supplies: oxygen, water, a recharger, rations, med kits, and repair kits.

### Helmet and visor

- The camera looks out through the visor. The suit casts shadows.
- Glass has scratches and glints in the sun.
- A gold sunshade flips down and cuts glare.
- The visor cracks at 50% integrity. Below 20% it is badly cracked and oxygen leaks.

### Wrist display

- Hold Q to raise the wrist. R frees the cursor and the wheel flips pages. Tabs: VITALS, ENV, SYSTEMS, and MAP.
- The heart wave shifts from green to red and beats faster as health falls.
- SYSTEMS holds on/off switches such as climate.
- MAP shades ground by height, leaves holes black, and marks the pod.
- Minor, major, and critical alarms. An outlined warning triangle shows the worst one.
- Consumables are held in the right hand.

### World

- Smooth mineable ground with an LOD view. Deep ground loads only near the player or an opened dig.
- Craters from micro to basin.
- Caves are tunnels, ravines, and caverns.
- Ice sits on the shaded floor of larger craters.

### Deep moon and ores

- The column is 2000 m. Regolith 0–5 m, then eight rock layers of about 250 m, down to hot peridotite. Bedrock is the 3 m floor.
- Host rock is building stone. Ore sits in pockets inside it, clearly visible. Iron is common high in breccia, copper low, silica even.
- The Mine layers page lists each ore, depth, and rarity, from 1 (rarest) to 10 (most common).

### Rocks and boulders

- Basalt and breccia rocks and boulders cover the surface.
- Boulders sit partly buried. Dig around one until 80% is uncovered to mine it.
- A broken boulder drops small rocks. About 10% of broken boulders also leave 1 sphalerite pickup on the ground. There are no sphalerite boulders. Sphalerite terrain and those pickups have their own art.
- Small rocks stay basalt rocks or breccia rocks in the backpack, matching the rock. The smallest can be picked up. Two of those rocks make the matching sand. Looking at a small rock turns the crosshair cyan blue.
- Trying to mine a boulder that is too buried makes Grox say how buried it is and that it must be at most 20 percent covered.

### Sky

- Play starts at 14:00. A sun day is 10 minutes. The sun and stars turn together.
- The gas giant orbit is 11 minutes and tilted. It rises near sunset.
- When the giant covers the sun, an eclipse darkens it.
- Looking at the sun draws glare and flare. Sunlit terrain glows.

### Shade, heat, and dust

- The sun and gas giant bring light, warmth, and radiation. No background radiation. Dose rises from 0.5 rads/s and falls below 0.1.
- Terrain, boulders, and the pod give shade. Shelter pulls toward the underground temperature.
- Underground heat rises with depth, from -50°C to 225°C.
- Radiation lifts dust. The giant alone lifts about a third as much. Shade and night are clear.

### Converter

- The converter mines and places within 6 m and spends energy. Bedrock cannot be edited.
- A blue beam runs to the target. A circle grows with mine progress.
- Mining removes a volume of material.
- Each break gives one item. A voxel with no yield breaks and gives nothing.

### Inventory and crafting

- Backpack 30. Hotbar is 9 shortcuts.
- Click to pick up and place stacks.
- Shared UI from JSON templates. Backpack, crafter or container, and details sit side by side. P pauses and holds mouse sensitivity. The pause menu can force a save.
- Consumables restore their pools.
- Suit crafter, tier 0 Survival: sands, ingots, electrolyte, oxygen and hydrogen from electrolyte, pale ration, cable, recharger, repair kit, electrolytic battery, basic furnace, thermal generator, basic crafter, gas tank, oxygenator, thermal control unit, door, storage container, and ladder. Alternate recipes share one icon.
- Suit retort, on the Crafter and Retort tabs: water from ice, oxygen and hydrogen from water, carbon from graphite, nitrogen from regolith sand, and bricks from sand.
- Placed basic crafter, tier 1: Basic recipes, plastic, sulfur battery, solar panels, and lights.
- Placed arc furnace, tier 1: glass, silicone, silicon wafers, sulfuric acid, Basic repair kit, and med kit.
- Refining recipes exist up to tier 4.

### Sound

- Breathing: calm, labored, and strained.
- Life-support hum while powered, varied fabric, clicks, inventory, and sunshade.
- Hunger growls, thirst, low-health grunts, radiation noise, leak hiss, and alarms.
- Footsteps, jump, land, jump jet, converter, break, place, damage, and flashlight.
- Drop pod alarm, rattle, thrusters, touchdown, hatch, and falling out, from pod-sounds.

### Session

- The game opens on a main menu with New Game, Load Game, dimmed Settings, and Exit.
- One rolling autosave writes every 5 minutes to `temp/saves/autosave.sav`. Load Game reads it. Quit does not write a save of its own. An on-foot load returns the player to the saved spot on the ground. A load made in the drop pod returns them to the seat.
- Reaching 0 health does not end the run.
- Grox shows fixed boot text on a see-through panel, and a buried-boulder line when a mine is refused.
- Cheat menu on F1: stats, fly, noclip, items, crafter tier, time, teleport, and debug views. Debug can skip the drop-pod descent and land the seated player at once.

### Technical

- Unreal Engine 5.9 C++. Voxel Plugin Free Legacy. C++ generators.
- Smooth density terrain and LOD streaming. The full column is never loaded.
- One shared world layout. Config files hold tuning values.
- Loose objects use Unreal physics.
- Terrain materials, ores, layers, items, equipment, and recipes load from JSON content files.

## Still ahead

Lower band of the design. These features are not in the game yet.

### Arrival

- Grox boots damaged, survival only. Both memories start broken.
- Diagnostics and an emergency repair follow.
- Fragments come from new materials, first damage, research, and set experiences. Full recovery stays optional.

### World

- Rare radiation spikes. The dust card describes the coat and the wear.
- Deeper ground is richer. Extreme depths have their own materials. Anomalies: voids, crystals, geothermal.
- Surface finds are rare and are not buildings.
- The surface is split into biomes.

### Deep moon, later

- Thorite and zircon give off radiation that can be detected nearby while mining.
- Lithium brine starts in gabbro and follows the greenery.
- Hot peridotite holds a high reward and answers the crash.

### Meteorites

- Meteors are rock meshes, like boulders. Meteor width is 20% of the crater's radius, and never more than 23 m. The biggest basins have a radius of up to 113 m, so the largest meteor is about 23 m across. One third of medium-or-larger craters hold a meteor. Micro and small craters do not. A meteor can be partly buried.
- A meteor is basalt, breccia, or graphite.
- About 10% of graphite meteors hold gold. About 2% of graphite meteors hold diamond. Diamond also stays in layer 6.
- Basalt and breccia meteors can also hold a mixed-in metal: 45% graphite, 35% iron, 20% copper.
- A meteor is a solid 3D puzzle of uneven, angular pieces, about 1 m each at 5 m or smaller and about 2 m each above that. It is one mesh until the first mine. Mining removes exactly the aimed piece and shows the pieces behind it, so a hole can go right through. At 5 m or smaller the piece disappears and drops 2 to 6 small pickups on the ground.
- Above 5 m the mined 2 m piece comes loose where it sits and gravity starts. It does not slide out of the hole, so it can stay in the slot and still show the cut. Mining the chunk breaks the aimed half into small pickups, and the other half waits to be mined. Pieces cut off from the ground fall too.
- The 1 m pieces are not pickups. A basalt pickup is a basalt rock and uses a small landscape rock mesh. A breccia pickup is a breccia rock and uses a matching landscape mesh. Graphite, gold, diamond, iron, and copper pickups are rocks of that material and stay rocks in the backpack. Those materials still use their drop meshes until landscape-style art exists. Gold, diamond, iron, copper, or graphite can come as the extra drop. Pickups spawn from the center of the mined piece or chunk, spaced on a ring so they do not start inside each other, and fall.
- Graphite exists only in meteors. Graphite is refined into carbon before it is used.
- Meteors are in the game. There are 24 whole meshes: basalt, breccia, and graphite, each with small, medium, large, and extra large, two shapes each. Code scales a nearby mesh so its width is 20% of the crater radius, capped at 23 m, and cuts it into the same pieces every time for that meteor. Saves store only which pieces are gone and where the chunks lie. Pickup art exists for basalt, breccia, graphite, gold, diamond, iron, copper, and sphalerite.

### Creatures

- Surface through basalt stays empty of this life. It starts in dark basalt and thickens: insects, then biters.
- Some voids hold their own thin gas. Far enough down, there can be liquid.
- The surface stays empty.

### Companion

- Early on, a robot can travel with you.
- Later, the companion can be an insect.

### Suit modules

- Outer plates have their own integrity. They are swapped, crafted, and repaired.
- Inner slots: life support, shielding, thrusters, inventory, and tools. Modules wear down.
- Installed modules give thermal insulation and radiation resistance.
- The suit comes off only inside a room pressurized with oxygen.

### Movement, later

- A higher suit tier gives the jump jet more thrust and a longer burn. The jet gets an exhaust effect.
- Sprinting kicks dust up behind you and adds a little dust to the suit, including at night.

### Grox, later

- Names the cause when health starts dropping. One-time lines for the first mine, first place, a damaging fall, shade, and sunrise.
- Stays with you, so the moon feels less empty.
- Comments on mining, nearby materials and structures, and threats. Some are obvious. Sometimes unprompted.
- Voice, not only text. Player voice is possible later.
- A new material sends Grox to study its makeup.
- Upgrades sharpen notice, memory, suggestions, and dialogue.
- A find or a new craft can give Grox an idea. You send him to research it.

### Waypoints

- The wrist and pod minimap is in the game.
- From the wrist, set a waypoint. Grox remembers it.
- Choose one to return to, and a small arrow guides you.

### Inventory, later

- Mined material becomes energy of that material, and convert back only into it or a refined form.
- That energy has no physical bulk, so the pack can hold a lot.
- The pack uses mass. No cap on how many of one material or item. Full when the mass in use hits the limit. Entry count still open. A suit or suit upgrade can raise the mass limit.

### Crafting, later

- Food grows from simple production up to crops.
- Recipes run from refined materials through parts to higher tiers.
- Lithium carbonate, graphite powder, and gold ingots get sources.
- Every refined material gets a use, such as glass and optics from silica sand. Basalt sand is back on. Sands deeper than basalt return with uses.
- Pale ration is the new basic food: 1 carbon, 1 nitrogen, 1 hydrogen, and 1 oxygen make 2. Each restores 15 food. The emergency ration stays, with no recipe yet.
- The survival retort is on the suit, on the inventory Crafter and Retort tabs. It uses 0.25 suit energy per second and handles heated recipes: carbon from graphite, water from ice, oxygen and hydrogen from water, nitrogen from regolith sand, and bricks from sand.
- Electrolyte stays in the suit crafter: 1 water plus regolith sand, breccia sand, or basalt sand. The suit crafter still turns 1 electrolyte into oxygen and hydrogen.
- Cable: 1 copper ingot and 1 silicone make 3 cable. The art is an insulated copper power cable about 14 mm across. One unit is one meter. The first place click sets a tack and shows it, and the second click hangs spans to that point. Switching the hotbar item cancels a pending tack. Cable is held as a roll.
- The basic suit recharger takes 1 copper ingot, 1 iron ingot, and 1 electrolyte.
- Level 1 furnace: a placed arc furnace that runs on electricity. It makes glass, silicone, silicon wafers, sulfuric acid, the basic suit repair kit, and the med kit. The Survival suit repair kit stays. Silicone is the sealant. Silicon wafer is a separate item. The furnace recipe is 4 iron ingots, 12 basalt bricks, and 1 copper ingot.
- Sodium stays a later surface process. The tier 1 electrolyte recipe from sodium, sulfur, and water is removed.
- 5 merrillite and 1 sulfur make 3 rare earth concentrate. 2 concentrate make 1 neodymium oxide. 5 zircon and 2 sulfur make 2 uranium oxide.
- 2 carbon and 1 hydrogen make 2 plastic. Sulfuric acid is 1 sulfur and 1 water. Steel and hardened steel can wait.
- Galena makes lead. Sphalerite makes zinc. Cobaltite makes cobalt, for later batteries and hardened tools.
- Mining diamond ore always gives the ore, plus a 5% chance of a gemstone that can be crushed into diamond grit.
- Surface rocks stay as that rock in the backpack. The smallest can be picked up, and those rocks grind into sand.
- Crafted bricks are 1 m cubes with brick faces, separate from world terrain. Basalt, breccia, and regolith each have their own cube. Those cubes place on a 1 m grid. Each voxel and building cube says whether it is airtight and how quickly it leaks heat.
- Later, a machine can split water into oxygen and hydrogen.
- Mine times follow the table that shipped from `ROADMAP.md`. Energy on break stays mine seconds times 0.1.

### Tiers

- Tools, the suit, gear, machines, crafters, and compute cards share one ladder.
- 0 Survival is in the game. Recipes for 1 to 4 wait for crafters.
- 1 Basic. The first crafter you place.
- 2 Intermediate. 3 Advanced. 4 Ultimate.

### Power

- Tiered cables. Several grids. Charge runs from empty to full.
- Level 0 power is the thermal generator. It burns 1 carbon and 1 oxygen for 60 seconds and should run one basic crafter and a few lights. Solar panels are level 1. Thorium, then uranium, then plutonium from uranium. Each gets an RTG and can feed a reactor. Plutonium is never mined.
- The basic crafter and the arc furnace can run from suit energy at twice the normal craft cost. Their screen shows whether they are powered, a Power from suit switch, and remaining suit energy. Suit power stays on only while that screen is open. Closing it, turning the switch off, or losing power pauses the job and keeps the remaining time. They light up when they are on or powered. Lights need power.
- Storage: batteries, then capacitors and supercapacitors. Batteries, worst to best: electrolytic (1 electrolyte, 1 copper ingot, and 1 iron ingot), sulfur (1 sulfuric acid, 1 lead ingot, and 1 plastic), sodium, lithium-ion, and lithium graphite. The electrolytic battery is made in the suit crafter at Survival, so the first basic crafter can be built.
- A grid shows generation, load, storage, and cables.
- Research, automation, and base machines need power.

### Research

- Compute cards use the same five levels. Higher levels finish faster and draw more power.
- A new material or crafted item can give Grox an idea. You send him if you have the compute. One at a time.
- Each idea has a list. Draws spaced across the work pick a random remaining entry.
- When the research ends, the whole list is learned.

### Building and automation

- Shelters, storage, and machines. Sealed rooms can hold air, where the suit can come off.
- A dug room seals only in airtight rock. Regolith does not seal. A built room seals with airtight cubes and a closed door.
- An oxygenator checks whether its space is enclosed, fills it from oxygen, and reports Searching, Enclosed space, or Open space with the reason. Room size, wall leak, and oxygen amount decide how fast the room fills and how fast heat returns to the resting temperature. A thermal control unit heats or cools a powered room. The suit still stays on.
- Gas tanks, oxygenators, thermal control units, doors, gas lines, storage containers, and ladders place with their device meshes. Tanks, oxygenators, doors, and ladders sit on the floor of a 1 m cell. Gas lines sit at the cell center and rebuild when a neighbor changes. A gas tank holds one gas at a time. Gas lines join tanks to an oxygenator. A door opens away from the player. Walking into a ladder climbs it. Look up or walk toward the ladder to climb up. Look down or walk away to climb down.
- Conveyors carry raw material through parts to a finished item.
- Elevators are how you travel vertically.
- Automation shares compute with research. One research focus stays the default.

### Defense

- Weapons, turrets, barriers, and suit armor are researched and built for whatever lives deeper.

### Saves and settings

- Autosave every 5 minutes is in the game. The pause menu Save button writes that same file and restarts the five-minute timer. Separate manual save slots are still ahead.
- A save keeps the player, inventory, suit, and edits. Research and explored space are still ahead.
- Reaching 0 health kills you. If you die, you reload. There is no respawn. Death does not drop the backpack and does not reset stats.
- Settings covers display, audio, controls, and some balance values.

### UI

- A splash screen comes before the main menu.
- The main menu has New Game, Load Game, dimmed Settings, and Exit. Continue and a working Settings screen are still ahead. The pause menu can force a save.
- Grox keeps a dialogue log.
- The pack can show its energy list. Research status stays on a readout. A pressure gauge reads out on the HUD or the wrist display.

### Progression

- Early: last a day and night, seal the suit, get ice, oxygen, and power, finish the first research.
- Mid: more power and compute, refined materials, automation, deeper digging, threats.
- Late: extreme depths, ultimate compute, advanced fabrication. Full memory recovery stays optional.
- Depth, power, compute, and research are the gates.

### Leave or stay

- Around 1000 to 1200 m down you can build what you need to leave. Leaving ends the game.
- You can stay and go deeper to learn what anomaly caused the crash. Each choice has its own cost.

### Game tick

- An internal tick runs on game time, not on the frame rate.
- Electricity, machines, crop growth, and slow buildup such as water or dust on machines advance on that tick.

## Feel

### Suit state

- Soft lights inside the helmet edge. Past half power they dim as power falls.
- Low power or a falling temperature ices the inside of the visor.
- Oxygen and power are felt through the suit, not through bars left on screen.

### Look

- Equipment, tools, and other items are high quality.
- Galaxies in the sky are much smaller, and there are more of them. A hard look shows a galaxy where a star seemed to be.
- A Milky Way streak runs across the sky.

### Dust on the suit

- A faint coat on the visor, not a bar. It builds while you are exposed, slows as you go deeper, and stops fully underground.
- No integrity loss under 50% cover. Minor above 50%. Severe above 75%. Extreme above 90%.
- Suit energy shakes it off. A cleaning-room block does it better.

## Mine layers

The playable column is a compressed 2 km. Real lunar crust is much thicker. This scale is the game scale. Host rock is building stone. A layer is not itself the resource. Useful material comes from separate ore pockets inside that rock. Depths are meters down from the surface. Temperatures are the underground heat across each layer.

Read top to bottom. Each band is one layer. The note beside it is what that layer holds.

### Surface · Regolith — 0–5 m · -50 to -49.2°C

Host rock: regolith. Ice on crater floors supplies water. Meteors sit in impact sites. No cave life.

### Layer 1 · Breccia — 5–250 m · -49.2 to -10°C

Host rock: breccia, impact-welded broken rock. Building stone. Cristobalite (silicon), rarity 9, even. Native iron, rarity 7.8, most common high. Native copper, rarity 4.6, most common low. No cave life.

### Layer 2 · Basalt — 250–500 m · -10 to 30°C

Host rock: basalt. Building stone. Anorthite (aluminum), rarity 7. Troilite (sulfur), rarity 5. Galena (lead), rarity 5.0. Sphalerite (zinc), rarity 4.2. Basalt sand is on. No cave life.

### Layer 3 · Dark basalt — 500–750 m · 30 to 52.5°C

Host rock: dark basalt. Building stone. Ilmenite (titanium), rarity 5. Some fungus, moss, or algae in pockets and caves.

### Layer 4 · Gabbro — 750–1000 m · 52.5 to 75°C

Host rock: gabbro. Building stone. Taenite (nickel), rarity 5.8. Chromite (chromium), rarity 5.8. Thorite (thorium), rarity 3.6. Denser growth, almost every open pocket. Very low chance of small insects. Lithium brine starts here.

### Layer 5 · Norite — 1000–1250 m · 75 to 112.5°C

Host rock: norite. Building stone. Merrillite (rare earths), rarity 3.6. Cobaltite (cobalt), rarity 3.6. Growth always present. Higher chance of small insects. Low chance of small biters. Lithium brine continues.

### Layer 6 · Pyroxenite — 1250–1500 m · 112.5 to 150°C

Host rock: pyroxenite. Building stone. Olivine (magnesium), rarity 5.8. Diamond, rarity 2.2. Zircon (uranium), rarity 2.2. Lots of earlier life. Very low chance of large biters. Lithium brine continues.

### Layer 7 · Peridotite — 1500–1750 m · 150 to 187.5°C

Host rock: peridotite. Building stone. Wolframite (tungsten), rarity 1. Same life as above. High chance of biters. Lithium brine continues.

### Layer 8 · Hot peridotite — 1750–2000 m · 187.5 to 225°C

Host rock: hot peridotite. Hellish layer. High reward. Strange and alien. Answers the crash and the memory loss.

### Bedrock — Floor · 3 m

Host rock: bedrock. The floor of the column. Unmineable.

### Surface finds

- Ice stays on crater floors and supplies water.
- Meteors sit in impact sites. Crater sizes, smallest to largest: micro, small, medium, large, huge, wide, basin. Meteors are rock meshes, like boulders. Meteor width is 20% of the crater's radius, and never more than 23 m. The biggest basins have a radius of up to 113 m, so the largest meteor is about 23 m across. One third of medium-or-larger craters hold a meteor. Micro and small craters do not. A meteor can be partly buried. A meteor is basalt, breccia, or graphite. About 10% of graphite meteors hold gold. About 2% of graphite meteors hold diamond. Diamond also stays in layer 6. Basalt and breccia meteors can also hold a mixed-in metal: 45% graphite, 35% iron, 20% copper. Graphite exists only in meteors.

### Life, brine, and depth

- Surface through layer 2 stays empty of this life.
- Layer 3, dark basalt: some fungus, moss, or algae in pockets and caves.
- Layer 4, gabbro: denser growth, almost every open pocket. Very low chance of small insects.
- Layer 5, norite: growth always present. Higher chance of small insects. Low chance of small biters.
- Layer 6, pyroxenite: lots of the earlier life. Very low chance of large biters.
- Layer 7, peridotite: same life. High chance of biters.
- Layer 8, hot peridotite: hellish layer. High reward. Answers the crash and the memory loss.
- Lithium brine starts in gabbro and continues down. A cave with that greenery also holds brine. The brine gets more common as the greenery gets thicker.

### Refined materials

- Sodium is a later surface process, for the sodium battery. Lithium comes later, from the deep brine.
- Water from ice, in the retort. Oxygen and hydrogen from water in the retort, and from electrolyte in the suit crafter.
- Lead from galena. Zinc from sphalerite. Cobalt from cobaltite.
- Carbon from graphite. Silicone and glass from silica sand and carbon. Silicon wafer from silica sand. Plastic from carbon and hydrogen. Sulfuric acid from sulfur and water. Nitrogen from regolith sand.
- Rare earths from merrillite. Rare earths are one resource, the family that includes neodymium. Neodymium is the laser metal refined from that resource.
- Steel is iron and carbon.
- Chromium hardens gear. Nickel toughens it. Hardened steel is steel, nickel, and ferrochrome.
- Plutonium from uranium. Never mined.

### Power

Thorium is the milder first nuclear step. Uranium is the stronger later step. Plutonium is refined from uranium and is never mined. Thorium, uranium, and plutonium each get an RTG, and each can also feed a reactor.

### Mined materials, by depth

| Resource | Material | Depth | Rarity |
|---|---|---|---|
| Ice | Ice | Surface crater floors | Existing crater ice |
| Carbon | Graphite | Surface meteors | Graphite meteors |
| Gold | Native gold | Graphite meteors | About 10% of graphite meteors |
| Diamond | Diamond | Graphite meteors | About 2% of graphite meteors |
| Silicon | Cristobalite | Layer 1 | Rarity 9 |
| Iron | Native iron | Layer 1 | Rarity 7.8 |
| Copper | Native copper | Layer 1 | Rarity 4.6 |
| Aluminum | Anorthite | Layer 2 | Rarity 7 |
| Sulfur | Troilite | Layer 2 | Rarity 5 |
| Lead | Galena | Layer 2 | Rarity 5.0 |
| Zinc | Sphalerite | Layer 2, and about 10% of broken boulders as a pickup | Rarity 4.2 |
| Titanium | Ilmenite | Layer 3 | Rarity 5 |
| Lithium | Lithium brine | Layer 4 and down | Scales with greenery |
| Nickel | Taenite | Layer 4 | Rarity 5.8 |
| Chromium | Chromite | Layer 4 | Rarity 5.8 |
| Thorium | Thorite | Layer 4 | Rarity 3.6 |
| Rare earths | Merrillite | Layer 5 | Rarity 3.6 |
| Cobalt | Cobaltite | Layer 5 | Rarity 3.6 |
| Magnesium | Olivine | Layer 6 | Rarity 5.8 |
| Diamond | Diamond | Layer 6, and graphite meteors | Rarity 2.2 in layer 6 |
| Uranium | Zircon | Layer 6 | Rarity 2.2 |
| Tungsten | Wolframite | Layer 7 | Rarity 1 |

### Caves

- Caves run in stacked bands down to just above bedrock.
- **Tunnels:** winding passages 4–8 m wide and about 40–140 m long. They fork and join into networks and have flatter floors. Most slope less than 15 degrees, some climb 15–35 degrees, and about 1 in 20 is a steep shaft between bands.
- **Ravines:** curving cracks 4–12 m wide, 50–150 m long, and 15–60 m deep, tapering at both ends and toward the bottom.
- **Caverns:** chambers 20–60 m across and 8–20 m tall, made of merged lobes. Some have pillars and uneven floors.
- **Entrances:** about one every 125 m, as a ramp down, an open ravine, or a cavern with a broken roof. They stay at least 30 m from the landing site and off crater ice.
- Buried caves keep 5 m of rock overhead.

### Underground heat

Heat rises evenly from -50°C at 0 m to 30°C at 500 m, 75°C at 1000 m, and 225°C at 2000 m.

Read top to bottom. Each band is one layer. The note beside it is what that layer holds. The mined materials list names each material, its ore, its depth, and its rarity.
