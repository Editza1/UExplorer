using UnrealBuildTool;

public class UExplorer : ModuleRules
{
	public UExplorer(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"Json",
			"JsonUtilities",
			"DeveloperSettings"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate",
			"SlateCore",
			"UnrealEd",
			"AssetTools",
			"AssetDefinition",
			"AssetRegistry",
			"MaterialEditor",
			"HTTPServer",
			"ToolMenus",
			"LevelEditor",
			"Projects",
			"Niagara",
			"NiagaraEditor",
			"MeshDescription",
			"StaticMeshDescription",
			"SkeletalMeshDescription",
			"ImageWrapper",
			"Landscape",
			"PhysicsCore",
			"RHI",
			"RenderCore",
			"MovieScene",
			"MovieSceneTracks",
			"LevelSequence",
			"UMG",
			"UMGEditor",
			"Kismet",
			"ContentBrowser",
			"ContentBrowserData",
			"DesktopPlatform",
			"ApplicationCore",
			"InputCore",
			"WorkspaceMenuStructure",
			"CinematicCamera"
		});
	}
}
