using UnrealBuildTool;
using System.Collections.Generic;

public class PrimalTribesTarget : TargetRules
{
	public PrimalTribesTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("PrimalTribes");
	}
}
