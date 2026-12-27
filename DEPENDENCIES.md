# Dependencies

What this game needs in order to rebuild later. Local plugin installs and downloaded source files stay out of git.

## Unreal Engine 5.9

- Engine: Unreal Engine 5.9
- Project file: `Astrosol.uproject`

## Voxel Plugin Free Legacy

- Name: Voxel Plugin Free Legacy
- Version: 436 (`6afe8ee0b`)
- Source: https://github.com/VoxelPlugin/VoxelPluginFreeLegacy
- Marketplace: https://free.voxelplugin.com/
- License: MIT
- Install: `addons/VoxelFree`
- `Astrosol.uproject` looks for plugins in `addons`

This 5.9 build needs one local source fix after install. In `addons/VoxelFree/Source/Voxel/Private/VoxelData/VoxelData.cpp`, add explicit `FVoxelValue` and `FVoxelMaterial` Get/Set instantiations so `UnrealEditor-Voxel.dll` can link.

## Audio

Original downloads from Freesound. Edited `_CUT`, `_MOD`, and `_CUT&MOD` copies are local only.

### 257928__kane53126__body-thud

Body Thud.wav by Kane53126 -- https://freesound.org/s/257928/ -- License: Creative Commons 0

### 260440__roganmcdougald__sci-fi-horror-ambience

Sci-Fi Horror Ambience by RoganMcDougald -- https://freesound.org/s/260440/ -- License: Attribution 3.0

### 275999__odilonmarcenaro__hiss-of-a-tilley-pressurised-paraffin-kerosene-lamp

Hiss of a Tilley pressurised paraffin (kerosene) lamp by odilonmarcenaro -- https://freesound.org/s/275999/ -- License: Attribution 4.0

### 678839__cartchaos__jump

jump.wav by cartchaos -- https://freesound.org/s/678839/ -- License: Creative Commons 0

### 794590__cpfcfan10__sci-fi-laser-beams-3

Sci-Fi Laser Beams 3 by Cpfcfan10 -- https://freesound.org/s/794590/ -- License: Attribution 4.0

### 795468__aulix24__grunt-3

Grunt 3 by aulix24 -- https://freesound.org/s/795468/ -- License: Creative Commons 0
