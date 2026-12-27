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
			"ImageWrapper"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { });
	}
}
