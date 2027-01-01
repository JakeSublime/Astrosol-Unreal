# **Astrosol**

Astrosol is a first-person survival and building game set on a barren, airless moon orbiting a gas giant. The world is smooth mineable density terrain. The player crash-lands in a drop pod with severe memory damage. The suit’s onboard AI, Grox (Guided Response for Operator eXosuit), has also suffered core damage and retains only basic survival protocols. The two must work together to survive, explore, and rebuild capability on an empty, hostile world.

Inspiration for the overall experience draws from several existing titles in the survival, voxel, and industrial building space. The design below stands on its own.

## *Core Premise and Loop*
You wake outside the drop pod with limited resources and a damaged suit. Immediate priorities are sealing the suit, consuming emergency rations, and establishing basic life support. From there the loop is explore and mine, convert materials into type-specific energy stored in the suit’s backpack, place and craft structures, expand power and compute capacity, and pursue research under Grox’s guidance. Depth and industrial infrastructure drive long-term progression.

## *World and Environment*
The moon is smooth mineable density terrain. Mining removes small volumes. The surface stays mostly continuous until it is dug. The world streams with LODs. High detail stays near the player. Distant ground is coarser. The deep column is generated only where it is opened or approached. Surface is largely empty regolith and rock with sparse ice deposits. Gravity is lower than Earth’s, producing higher jumps and slower falls.  

Radiation comes primarily from the local star during daylight. The gas giant contributes a weaker secondary field while visible. When neither body is in the sky, radiation drops to near-background levels. Rare environmental events can temporarily spike radiation. Underground radioactive deposits exist; proximity produces detectable radiation spikes on the surface or while mining. These materials can later be processed into RTGs and other power sources.  

Dust and electrostatic effects are present. Fine regolith can reduce solar efficiency and interfere with unsealed equipment until mitigated. Subsurface layers contain denser materials, anomalies (voids, crystal formations, geothermal features), and increasingly valuable resources the deeper the player digs. Extreme depths contain unique materials and conditions. Surface structures, if present, remain rare and non-architectural.

## *Survival Systems*
Tracked needs include health, hunger, thirst, oxygen, radiation exposure, and temperature. Oxygen is initially produced by the suit from processed ice. Later technology allows pressurized volumes. The suit can be removed only inside a room pressurized with oxygen. Food production begins simple and advances to crop systems.  

The suit is a fully customizable exosuit. External plates determine protection and have their own integrity. Internal modular slots accept life-support, shielding, thruster, inventory, and tool modules. Modules degrade over time and can be repaired or replaced. Grox’s own processing capability can be upgraded, improving perceptiveness, memory fragment recovery, and analytical suggestions.

## *Inventory and Resources*
Mining converts mined material and volumes into type-specific energy stored in the backpack. That energy can only be converted back into the same material or its refined forms. This explains large storage capacity while preserving material identity. Ice and other volatiles serve multiple roles (oxygen, water, coolant, chemical feedstock, propellant).

## *Power Systems*
Power is managed through cables, generators, and storage. Early power comes from a thermal generator, solar arrays in daylight, and small batteries. Later options include RTGs from radioactive materials, other generators, and advanced capacitors/supercapacitors.  

A simplified electrical model tracks charge on a clear empty-to-full scale. Multiple independent grids are supported. A basic grid readout shows generation, load, storage levels, and cable status for any selected grid. Cable tiers affect capacity and range. Power is required for research compute, automation, and base systems.

## *Research and Compute*
Research is driven by dedicated compute hardware (compute cards/units arranged in farms). Grox identifies promising directions based on discoveries and guides the player toward a single active research focus. Compute is assigned to that focus. Over time, chance-based discoveries unlock new recipes, processes, and capabilities. Higher compute quantity and tier increase speed and the quality of results.  

Memory fragments can surface when new materials are found, certain experiences occur, or damage is taken for the first time. Grox attempts to resolve corruption and occasionally recovers useful prior knowledge. Upgrading Grox improves how readily these fragments are noticed and interpreted.

## *Building, Automation, and Progression*
Construction favors industrial solutions: elevators for vertical travel, power grids, storage containers, conveyors, and autocraft chains (raw materials → components → finished items → higher-tier items). Automation draws on the same compute pool used for research, though single-focus research remains the preferred default.  

Progression is gated by depth (better materials), power capacity, compute capacity, and research unlocks. Early goals center on suit integrity, basic oxygen and power, and the first research node. Mid-game expands sustainable bases, refined materials, and automation. Late-game reaches extreme depths, advanced fabrication, and higher-tier compute.

## *Threats and Defense*
The environment itself is the primary early threat (radiation, temperature, oxygen, hunger). Later opposition can appear deeper underground or in association with rare anomalies. Defensive options include weapons, turrets, barriers, and improved suit armor, unlocked through research and fabrication. 

# *Development*

Rebuild and advance in Unreal Engine 5.9. Gameplay work is C++. The world system is Voxel Plugin Free Legacy. Terrain uses LODs, not Nanite. World generation uses C++ generators, not Voxel Graphs. If Free Legacy cannot carry the moon, the fallback is a custom C++ voxel system. Engine install: `L:\UE5.9\UE_5.9`.

## How to open and play

1. Open `Astrosol.uproject` with Unreal Editor from `L:\UE5.9\UE_5.9`.
2. If the editor asks to rebuild missing or outdated modules, rebuild.
3. Play the default map, `MoonWorld` (`/Game/Maps/MoonWorld`). The game opens on a main menu. New Game starts a run. Load Game reads the autosave in `temp/saves`.

Controls: WASD moves. The mouse looks. Space jumps. Left click mines or uses an item, right click places, Tab opens the inventory, E interacts, Q raises the wrist display with vitals and the map, and N toggles the flashlight. All binds are in `Config/controls.cfg`.

Current play is in `GAME_RULES.md`. The full design picture is `Astrosol_Design.md`. Work still ahead is in `ROADMAP.md`. `CONTENT_GUIDE.md` explains how to add content. Plugins are listed in `DEPENDENCIES.md`. What shipped is in `CHANGELOG.md`.

# *Development Notes*

*Portions of this project were assisted by AI tools. All final code, design decisions, and copyright are owned by JakeSublime.*


# License

*Copyright (c) 2026 JakeSublime*

*This project is licensed under the [PolyForm Noncommercial License 1.0.0](https://polyformproject.org/licenses/noncommercial/1.0.0).*

*Source code is available so people can inspect it and make non-commercial mods.  
Commercial use of any kind requires a separate written agreement.*

*The intended way to play the game is through Steam.*
