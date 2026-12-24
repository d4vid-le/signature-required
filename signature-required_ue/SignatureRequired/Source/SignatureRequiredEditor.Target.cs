// Copyright (c) dblab. Signature Required.

using UnrealBuildTool;
using System.Collections.Generic;

public class SignatureRequiredEditorTarget : TargetRules
{
	public SignatureRequiredEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("SignatureRequired");
	}
}
