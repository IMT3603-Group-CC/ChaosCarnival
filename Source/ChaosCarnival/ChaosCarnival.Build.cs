// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class ChaosCarnival : ModuleRules
{
	public ChaosCarnival(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "NetCore", "DeveloperSettings", "UMG" });
		

		// Slate UI, used by the slot machine choice prompt; UMG, used by the HUD
		PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Microphone input: AudioCapture loads the platform backend, AudioCaptureCore is the capture API
		PrivateDependencyModuleNames.AddRange(new string[] { "AudioCapture", "AudioCaptureCore" });
		// Procedural meshes, used by the Shrinking Carousel floor
		PrivateDependencyModuleNames.Add("ProceduralMeshComponent");

		// Enhanced Input, used by the Shrinking Carousel character
		PrivateDependencyModuleNames.Add("EnhancedInput");
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "ApplicationCore" });
		}

		// LAN multiplayer: sessions (finding and joining games on the network) and the host's network address
		PrivateDependencyModuleNames.AddRange(new string[] { "OnlineSubsystem", "OnlineSubsystemUtils", "Sockets" });

		// Online multiplayer: the online server's HTTP API, and the version setting that keeps different builds apart
		PrivateDependencyModuleNames.AddRange(new string[] { "HTTP", "Json", "EngineSettings" });

		// Lets includes start from the module root, e.g. "PlayerResources/TicketPlayerState.h"
		PublicIncludePaths.Add(ModuleDirectory);

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
