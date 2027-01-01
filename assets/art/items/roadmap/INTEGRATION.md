# Roadmap art

Full icons and meshes are in Content under `Astrosol/Items`. Placed machines read `machine.mesh` from their item JSON.

- Furnace, crafter, generator, solar panel, lights, and the first two batteries use those meshes.
- Cable: `/Game/Astrosol/Items/Power/Cable/Meshes/SM_Cable` is the handheld roll. `SM_CableSpan` is 1 m of cable, about 14 mm across, with a shallow hang. `SM_CableTack` is the wall tack. One cable unit is one meter.
- Basalt, breccia, and regolith bricks are 1 m cubes. Their materials are `MI_BasaltBrick`, `MI_BrecciaBrick`, and `MI_RegolithBrick`.
- Storage: `/Game/Astrosol/Items/Storage/Storage/Meshes/SM_Storage`
- Ladder: `/Game/Astrosol/Items/Building/Ladder/Meshes/SM_Ladder`, 2 m tall.
- Rebuilt storage, ladder, gas tank, oxygenator, thermal control unit, door, and gas-line art is listed in `assets/art/items/gas/INTEGRATION.md`.

Sphalerite terrain uses `/Game/Astrosol/Terrain/Sphalerite/Materials/MI_sphalerite`. Boulder and meteor sphalerite pickups stay in `/Game/Astrosol/Items/Drops/Sphalerite`. Galena and cobaltite keep `MI_galena` and `MI_cobaltite`.

Storage and ladders have item files and held models. Placement and climbing still need code.
