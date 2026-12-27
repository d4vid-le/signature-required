// Copyright (c) dblab. Signature Required.

using UnrealBuildTool;

public class SignatureRequired : ModuleRules
{
	public SignatureRequired(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"EnhancedInput",
			"AssetRegistry",
			"Slate",
			"SlateCore"
		});
	}
}
