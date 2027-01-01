# Gas, door, thermal, storage, and ladder art

These meshes look like devices. Each one still fits inside its voxel space. Building blocks stay cubes. Content JSON still points at the old placeholders until the scripting agent wires these paths.

## Gas tank

Fits in one 1 m cell. Origin is the floor center of the cell. Ports sit on the four side faces at mid height, so a gas line in a neighboring cell can meet them.

- Body: `/Game/Astrosol/Items/Machines/GasTank/Meshes/SM_GasTank`
- Fill: `/Game/Astrosol/Items/Machines/GasTank/Meshes/SM_GasTankFill`
- Labels: `SM_GasTankLabelBlank`, `SM_GasTankLabelO2`, `SM_GasTankLabelH2`, `SM_GasTankLabelN2` in the same Meshes folder
- Icon: `/Game/Astrosol/Items/Machines/GasTank/Icons/T_Icon_GasTank`

The fill mesh origin is the bottom of the sight glass. Scale it on local Z from 0 to 1 for empty to full. Attach one label mesh for the gas currently in the tank. Blank when empty.

Suggested wiring: 4 slots, one gas at a time, oxygen or hydrogen or nitrogen. One gas item fills 16 m³. Recipe can stay 4 iron, 2 copper, 1 glass.

## Gas lines

Hard tubing, one voxel long. Origin is the center of the 1 m cell. Each mesh reaches the connected faces at ±0.5 m.

Pick the mesh from the six face neighbors. Bit 0 is +X, bit 1 is -X, bit 2 is +Y, bit 3 is -Y, bit 4 is +Z, bit 5 is -Z. Mesh name is `SM_GasLine_XX` with that mask as two digits, 00 through 63.

- Folder: `/Game/Astrosol/Items/Building/GasLine/Meshes/`
- Icon: `/Game/Astrosol/Items/Building/GasLine/Icons/T_Icon_GasLine`
- Example: a straight run on X uses `SM_GasLine_03`. A tee with +X, -X, and +Y uses `SM_GasLine_07`.

No diagonal connections. Rebuild the mesh when a neighboring line, tank, or oxygenator is placed or removed. Gas moves only along a connected run.

Suggested recipe: 1 copper ingot and 1 silicone make 4 lines.

## Oxygenator

Fits in one 1 m cell. Origin is the floor center. Intake is on -Y. Room vent is on +Y.

- Mesh: `/Game/Astrosol/Items/Machines/Oxygenator/Meshes/SM_Oxygenator`
- Icon: `/Game/Astrosol/Items/Machines/Oxygenator/Icons/T_Icon_Oxygenator`

Suggested wiring: keep it oxygen-only. Pull oxygen through connected gas lines, not from any nearby tank. Recipe can stay 6 iron, 2 copper, 1 glass, 1 electrolytic battery.

## Door

Fits a 1 m opening. Frame origin is the floor center of the doorway. Leaf origin is the left hinge at local `(-0.40, -0.08, 0)`.

- Closed preview: `/Game/Astrosol/Items/Building/Door/Meshes/SM_Door`
- Frame: `/Game/Astrosol/Items/Building/Door/Meshes/SM_DoorFrame`
- Leaf: `/Game/Astrosol/Items/Building/Door/Meshes/SM_DoorLeaf`
- Icon: `/Game/Astrosol/Items/Building/Door/Icons/T_Icon_Door`

Place the frame, then place the leaf at the hinge. Open by yawing the leaf away from the player. Mirror the leaf on X if the hinge should be on the right. Closed seals. Open does not. Recipe can stay 4 iron and 2 basalt bricks.

## Thermal control unit

Fits inside about 0.7 × 0.7 × 0.6 m. Origin is the floor center. Fan faces -Y. Hot and cold ducts sit on top.

- Mesh: `/Game/Astrosol/Items/Machines/ThermalControlUnit/Meshes/SM_ThermalControlUnit`
- Icon: `/Game/Astrosol/Items/Machines/ThermalControlUnit/Icons/T_Icon_ThermalControlUnit`

## Storage and ladder

- Storage: `/Game/Astrosol/Items/Storage/Storage/Meshes/SM_Storage`, icon `/Game/Astrosol/Items/Storage/Storage/Icons/T_Icon_Storage`. About 0.90 × 0.70 × 0.72 m. Origin is the floor center.
- Ladder: `/Game/Astrosol/Items/Building/Ladder/Meshes/SM_Ladder`, icon `/Game/Astrosol/Items/Building/Ladder/Icons/T_Icon_Ladder`. 2 m tall. Origin is the bottom center. Wall standoffs face +Y.

Placement and climbing still need code.

## Earlier meteor and machine art

Meteor, drop, machine, cable, brick, and sphalerite paths are in `assets/art/terrain/meteors/INTEGRATION.md` and `assets/art/items/roadmap/INTEGRATION.md`.
