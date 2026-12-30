using System.IO;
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

		PrivateDependencyModuleNames.AddRange(new string[] { "RHI", "ApplicationCore", "RenderCore", "PhysicsCore" });

		RequireMesherPatch();
	}

	// PROTECTED FIX: thin strip between neighboring mine holes.
	// Plugins/ is not in git, so a fresh plugin install silently drops the mesher fix
	// and the strip comes back. Stop the build until the patch is applied again.
	private void RequireMesherPatch()
	{
		string Mesher = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", "..", "Plugins", "VoxelFree",
			"Source", "Voxel", "Private", "VoxelRender", "Meshers", "VoxelMarchingCubeMesher.cpp"));
		if (!File.Exists(Mesher))
		{
			return;
		}
		ExternalDependencies.Add(Mesher);
		if (!File.ReadAllText(Mesher).Contains("AstrosolHasAmbiguousFace[CaseCode]"))
		{
			throw new BuildException("Voxel Plugin is missing the Astrosol fix for the thin strip between mine holes. "
				+ "From the project root run: git apply --ignore-whitespace --directory=Plugins/VoxelFree PluginPatches/VoxelFree/join-diagonal-holes.patch");
		}
	}
}
