// Copyright (c) dblab. Signature Required.

using UnrealBuildTool;
using System.Collections.Generic;

public class SignatureRequiredTarget : TargetRules
{
	public SignatureRequiredTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("SignatureRequired");
	}
}
