# Dependencies

What this game needs in order to rebuild later. Local plugin installs and downloaded source files stay out of git.

## Unreal Engine 5.9

- Engine: Unreal Engine 5.9
- Project file: `Astrosol.uproject`

## Unreal plugins

Unreal plugins are installed in `Plugins/`. Unreal finds plugins in that folder automatically. `Plugins/` and `addons/` are excluded from git. `addons/` holds downloaded source files such as audio.

A plugin installed from a download that includes `Binaries/` and `Intermediate/` should have those folders deleted before the first build.

## Voxel Plugin Free Legacy

- Name: Voxel Plugin Free Legacy
- Version: 436 (`6afe8ee0b`)
- Source: https://github.com/VoxelPlugin/VoxelPluginFreeLegacy
- Marketplace: https://free.voxelplugin.com/
- License: MIT
- Install: `Plugins/VoxelFree`

Both local source fixes below are required. Reinstalling or updating the plugin erases them, so apply them again each time.

This 5.9 build needs one local source fix after install. In `Plugins/VoxelFree/Source/Voxel/Private/VoxelData/VoxelData.cpp`, add these explicit `FVoxelValue` and `FVoxelMaterial` Get/Set instantiations so `UnrealEditor-Voxel.dll` can link:

```
template VOXEL_API FVoxelValue FVoxelData::Get<FVoxelValue>(int32, int32, int32, int32) const;
template VOXEL_API FVoxelMaterial FVoxelData::Get<FVoxelMaterial>(int32, int32, int32, int32) const;
template VOXEL_API void FVoxelData::Set<FVoxelValue>(int32, int32, int32, const FVoxelValue&);
template VOXEL_API void FVoxelData::Set<FVoxelMaterial>(int32, int32, int32, const FVoxelMaterial&);
```

A second local source fix joins diagonally meeting mined holes. The unmodified marching cubes mesher connects the two solid corners of an ambiguous cube face, which leaves a thin strip of ground between the holes. The patch looks up the complement Transvoxel case and reverses triangle winding for any cell that has an ambiguous face, so the open space connects. Ordinary terrain is unchanged. Patch: `PluginPatches/VoxelFree/join-diagonal-holes.patch`. Apply it from the project root with `git apply --ignore-whitespace --directory=Plugins/VoxelFree PluginPatches/VoxelFree/join-diagonal-holes.patch`. `Source/Astrosol/Astrosol.Build.cs` stops the build while this fix is missing. If the fix in the plugin changes, regenerate the patch.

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
