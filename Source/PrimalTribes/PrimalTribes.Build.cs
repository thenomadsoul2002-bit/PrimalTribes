using UnrealBuildTool;

public class PrimalTribes : ModuleRules
{
	public PrimalTribes(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] {
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput",
			"AIModule", "NavigationSystem", "GameplayTasks", "HairStrandsCore", "Niagara", "AnimationCore", "Landscape", "Water", "SlateCore", "Slate", "MoviePlayer", "RHI", "RenderCore"
		});
		bool bNv = System.IO.Directory.Exists(System.IO.Path.Combine(ModuleDirectory, "..", "..", "Plugins", "DLSS")); // NVIDIA build: plugins present
		// Streamline parts (Frame Generation, Reflex) are used only when enabled in the .uproject, so each can be switched off there on its own
		string Proj = Target.ProjectFile != null ? System.IO.File.ReadAllText(Target.ProjectFile.FullName).Replace(" ", "").Replace("\t", "") : "";
		bool bFG = bNv && Proj.Contains("\"Name\":\"StreamlineDLSSG\",\"Enabled\":true");
		bool bRfx = bNv && Proj.Contains("\"Name\":\"StreamlineReflex\",\"Enabled\":true");
		if (bNv) PrivateDependencyModuleNames.Add("DLSSBlueprint");
		if (bFG) PrivateDependencyModuleNames.Add("StreamlineDLSSGBlueprint");
		if (bRfx) PrivateDependencyModuleNames.Add("StreamlineReflexBlueprint");
		bool bEngRfx = !bRfx && Proj.Contains("\"Name\":\"Reflex\",\"Enabled\":true"); // 16 Dec: the engine's own Reflex (NVAPI) when Streamline is off
		if (bEngRfx) PrivateDependencyModuleNames.Add("Reflex");
		PublicDefinitions.Add(bEngRfx ? "PT_ENG_REFLEX=1" : "PT_ENG_REFLEX=0");
		PublicDefinitions.Add(bNv ? "PT_NVIDIA=1" : "PT_NVIDIA=0");
		PublicDefinitions.Add(bFG ? "PT_NV_FG=1" : "PT_NV_FG=0");
		PublicDefinitions.Add(bRfx ? "PT_NV_REFLEX=1" : "PT_NV_REFLEX=0");
		if (Target.bBuildEditor) PrivateDependencyModuleNames.AddRange(new string[] { "MeshDescription", "SkeletalMeshDescription", "UnrealEd" }); // S22: bake ChildFace morph
	}
}


