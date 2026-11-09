// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ChaosCarnival : ModuleRules
{
	public ChaosCarnival(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "NetCore", "DeveloperSettings" });

		// Slate UI, used by the slot machine choice prompt
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Lets includes start from the module root, e.g. "PlayerResources/TicketPlayerState.h"
		PublicIncludePaths.Add(ModuleDirectory);

<<<<<<< HEAD
=======
		// Slate is used for the slot machine's move choice prompt
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
>>>>>>> origin/19-connect-reel-to-board-movement
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}