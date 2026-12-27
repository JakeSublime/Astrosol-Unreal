using UnrealBuildTool;

public class Astrosol : ModuleRules
{
	public Astrosol(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"ProceduralMeshComponent",
			"Niagara",
			"Voxel",
			"UMG",
			"Slate",
			"SlateCore",
			"ImageWrapper",
			"Json",
			"JsonUtilities",
			"AssetRegistry",
			"AudioExtensions",
			"VorbisAudioDecoder"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });
	}
}
