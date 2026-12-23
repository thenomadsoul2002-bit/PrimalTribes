using UnrealBuildTool;
using System.Collections.Generic;

public class PrimalTribesEditorTarget : TargetRules
{
	public PrimalTribesEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("PrimalTribes");
	}
}
