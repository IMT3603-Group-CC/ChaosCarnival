#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Editor.h"
#include "FileHelpers.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Engine/NetDriver.h"
#include "UnrealClient.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "InputMappingContext.h"
#include "EnhancedPlayerInput.h"
#include "SafeRaceManager.h"
#include "CrackableSafe.h"
#include "Components/PoseableMeshComponent.h"
#include "SafeCrackingPawn.h"
#include "SafeCrackingWidget.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/TicketComponent.h"

class FSafePIEScenario : public IAutomationLatentCommand
{
public:
	/** Starts the scenario's wall-clock timeout and records whether to simulate network impairment. */
	explicit FSafePIEScenario(FAutomationTestBase* InTest, bool Emulate) : Test(InTest), Started(FPlatformTime::Seconds()), bEmulate(Emulate) {}
	/** Advances the four-player PIE scenario across frames and signals completion after cleanup checks or timeout. */
	virtual bool Update() override
	{
		if (FPlatformTime::Seconds()-Started>65) { Test->AddError(TEXT("Four-player PIE race did not complete within 65 seconds.")); return true; }
		ASafeRaceManager* Server=nullptr;
		TArray<ASafeRaceManager*> Copies;
		TArray<ASafeCrackingPawn*> LocalPawns;
		for (const auto& Context : GEngine->GetWorldContexts())
		{
			UWorld* World=Context.World();
			if (!World || World->WorldType!=EWorldType::PIE) continue;
			for (TActorIterator<ASafeRaceManager> It(World);It;++It) { Copies.Add(*It); if(It->HasAuthority()) Server=*It; }
			for (TActorIterator<ASafeCrackingPawn> It(World);It;++It) if(It->IsLocallyControlled()) LocalPawns.Add(*It);
		}
		if (!Server || LocalPawns.Num()!=4 || Server->Standings.Num()!=4) return false;
		if (FPlatformTime::Seconds()-LastDiagnostic>5)
		{
			LastDiagnostic=FPlatformTime::Seconds();
			UE_LOG(LogTemp, Display, TEXT("SAFE_PIE phase=%d status=%d stage=%d direction=%d dial=%.1f"),int32(Server->Phase),int32(Server->Standings[0].Status),Server->Standings[0].Stage,Server->Secrets[0].Rotation,Server->Secrets[0].Dial);
		}
		if (bEmulate && !bEmulationSet)
		{
			FPacketSimulationSettings Net; Net.PktLag=80; Net.PktLoss=3;
			for (auto* Copy:Copies) if(auto* Driver=Copy->GetWorld()->GetNetDriver()) Driver->SetPacketSimulationSettings(Net);
			bEmulationSet=true;
		}
		if (Server->Phase >= ESafeRacePhase::Countdown && FixedSlots.Num() < 4)
		{
			for (auto* Pawn : LocalPawns)
			{
				const int32 Slot = Pawn->Slot;
				if (!Pawn->Race || !Server->Safes.IsValidIndex(Slot) || FixedSlots.Contains(Slot)) continue;
				auto* PC = CastChecked<APlayerController>(Pawn->GetController());
				const FKey Key = Slot % 2 == 0 ? EKeys::W : EKeys::Up;
				const ASafeCrackingPawn* ServerPawn = Server->Secrets[Slot].Pawn.Get();
				const FVector Position = ServerPawn->GetActorLocation();
				if (!StartPositions.Contains(Slot))
				{
					Test->TestTrue(TEXT("Player starts within reach of their assigned safe"),
						FVector::Dist(Position, Server->Safes[Slot]->GetActorLocation()) < 360.f);
					StartPositions.Add(Slot, Position);
					FirstKeyTime = Server->Now();
					SendKey(PC, Key, IE_Pressed);
				}
				else if (Server->Now() - FirstKeyTime > 0.75)
				{
					SendKey(PC, Key, IE_Released);
					Test->TestTrue(TEXT("Walking input leaves the player at the safe"), Position.Equals(StartPositions[Slot], 1.f));
					auto* Safe = Pawn->Race->Safes[Slot].Get();
					Test->TestTrue(TEXT("Player faces their own dial"),
						FVector::DotProduct(Pawn->GetActorForwardVector(), (Safe->GetGripLocation() - Pawn->GetActorLocation()).GetSafeNormal2D()) > .9);
					Test->TestTrue(*FString::Printf(TEXT("Slot %d hand %s reaches grip %s (mesh %s)"), Slot, *Pawn->StationMesh->GetSocketLocation(TEXT("hand_r")).ToString(), *Safe->GetGripLocation().ToString(), *GetNameSafe(Pawn->StationMesh->GetSkinnedAsset())),
						Pawn->StationMesh->GetSocketLocation(TEXT("hand_r")).Equals(Safe->GetGripLocation(), 2.f));
					FixedSlots.Add(Slot);
				}
			}
			return false;
		}
		if (Server->Phase==ESafeRacePhase::Active)
		{
			for (auto* Pawn:LocalPawns)
			{
				if(Pawn->Slot!=0 || !Pawn->Race || Pawn->Race->Phase!=ESafeRacePhase::Active) continue;
				const int32 Stage=Server->Standings[0].Stage;
				auto& Secret=Server->Secrets[0];
				auto* PC=CastChecked<APlayerController>(Pawn->GetController());
				if (ControlsChecked < 3)
				{
					if (ControlCheckAt == 0)
					{
						ControlCheckAt = FPlatformTime::Seconds();
						SendKey(PC,EKeys::A,IE_Pressed);
						SendKey(PC,EKeys::Left,IE_Pressed);
						SendKey(PC,EKeys::D,IE_Pressed);
					}
					if (FPlatformTime::Seconds()-ControlCheckAt < .5) continue;
					if (ControlsChecked == 0)
					{
						Test->TestEqual(TEXT("Opposing directions cancel even with duplicate aliases"),int32(Pawn->Direction),0);
						SendKey(PC,EKeys::Left,IE_Released); SendKey(PC,EKeys::D,IE_Released);
					}
					else if (ControlsChecked == 1)
					{
						Test->TestEqual(TEXT("A rotates counterclockwise"),int32(Pawn->Direction),-1);
						SendKey(PC,EKeys::A,IE_Released);
					}
					else Test->TestEqual(TEXT("Releasing keys stops rotation"),int32(Pawn->Direction),0);
					++ControlsChecked; ControlCheckAt=FPlatformTime::Seconds();
					continue;
				}
				if (FPlatformTime::Seconds()-LastInputDiagnostic>5)
				{
					LastInputDiagnostic=FPlatformTime::Seconds();
					const auto* EI=Cast<UEnhancedPlayerInput>(PC->PlayerInput);
					UE_LOG(LogTemp,Display,TEXT("SAFE_KEYS class=%s playerinput=%s D=%d Left=%d direction=%d value=%.1f"),*GetNameSafe(Pawn->InputComponent->GetClass()),*GetNameSafe(PC->PlayerInput->GetClass()),PC->IsInputKeyDown(EKeys::D),PC->IsInputKeyDown(EKeys::Left),Pawn->Direction,EI?EI->GetActionValue(Pawn->RotateAction).Get<FVector2D>().Size():-99.f);
				}
				if (!bInputInspected)
				{
					UE_LOG(LogTemp,Display,TEXT("SAFE_INPUT component=%s mapping=%s count=%d rotate=%s mapped=%d"),*GetNameSafe(Pawn->InputComponent),*GetNameSafe(Pawn->Mapping),Pawn->Mapping?Pawn->Mapping->GetMappings().Num():-1,*GetNameSafe(Pawn->RotateAction),Pawn->bMapped);
					bInputInspected=true;
				}
				if (!FParse::Param(FCommandLine::Get(),TEXT("nullrhi")) && !bInitialCapture)
				{
					FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("SafeCracking/initial-gameplay.png"),true,false);
					bInitialCapture=true;
				}
				if (bReleaseConfirm) { SendKey(PC,EKeys::Enter,IE_Released); bReleaseConfirm=false; }
				if(Stage==2 && !bCaptured)
				{
					if(!FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("SafeCracking/gameplay.png"),true,false);
					bCaptured=true;
				}
				if(Stage>=3) continue;
				if(LastConfirmedStage==Stage && Server->Now()-Secret.LastConfirm>1.0) LastConfirmedStage=INDEX_NONE;
				if(SafeRules::Distance(Secret.Dial,Secret.Targets[Stage])<.8f && Secret.Travel>1)
				{
					SetDirection(PC,0,Stage);
					if(LastConfirmedStage!=Stage) { SendKey(PC,EKeys::Enter,IE_Pressed); bReleaseConfirm=true; LastConfirmedStage=Stage; }
				}
				else SetDirection(PC,SafeRules::Direction(Stage),Stage);
			}
			return false;
		}
		if(Server->Phase==ESafeRacePhase::Finished)
		{
			if(FinishedAt==0)
			{
				FinishedAt=FPlatformTime::Seconds();
				if(!FParse::Param(FCommandLine::Get(),TEXT("nullrhi"))) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("SafeCracking/results.png"),true,false);
				return false;
			}
			if(FPlatformTime::Seconds()-FinishedAt<1.0) return false;
			Test->TestEqual(TEXT("Four local network players"),LocalPawns.Num(),4);
			Test->TestEqual(TEXT("Winner chosen by server"),Server->WinnerSlot,0);
			for(auto* Copy:Copies)
			{
				Test->TestEqual(TEXT("All clients agree on winner"),Copy->WinnerSlot,0);
				Test->TestEqual(TEXT("All clients received four standings"),Copy->Standings.Num(),4);
				Test->TestEqual(TEXT("Synchronized start timestamp"),Copy->StartTime,Server->StartTime);
				for(int32 I=0;I<Copy->Standings.Num();++I)
				{
					Test->TestEqual(TEXT("Ranks agree across clients"),Copy->Standings[I].Rank,Server->Standings[I].Rank);
					Test->TestEqual(TEXT("Progress agrees across clients"),Copy->Standings[I].Stage,Server->Standings[I].Stage);
				}
			}
			for(auto* Pawn:LocalPawns)
			{
				Test->TestNotNull(TEXT("Every player has a UMG screen"),Pawn->Screen.Get());
				Test->TestFalse(TEXT("Local character remains visible at the safe"),CastChecked<APlayerController>(Pawn->GetController())->HiddenActors.Contains(Pawn));
			}
			const int32 Balance=Server->Secrets[0].Pawn->GetPlayerState<AChaosCarnivalPlayerState>()->GetTicketComponent()->GetTickets();
			Server->Finalize(1);
			Test->TestEqual(TEXT("Duplicate finalization does not reward twice"),Server->Secrets[0].Pawn->GetPlayerState<AChaosCarnivalPlayerState>()->GetTicketComponent()->GetTickets(),Balance);
			Server->Cleanup();
			CleanupAt=FPlatformTime::Seconds();
			return false;
		}
		if(Server->Phase==ESafeRacePhase::CleaningUp && CleanupAt>0 && FPlatformTime::Seconds()-CleanupAt>2)
		{
			for(auto* Pawn:LocalPawns)
			{
				Test->TestFalse(TEXT("Every client releases the session lock"),Pawn->bCracking);
				Test->TestFalse(TEXT("Every client removes safe mapping"),Pawn->bMapped);
				Test->TestFalse(TEXT("Every client restores character visibility"),CastChecked<APlayerController>(Pawn->GetController())->HiddenActors.Contains(Pawn));
			}
			return true;
		}
		return false;
	}
private:
	/** Injects a press or release through the local controller's player input on the default input device. */
	void SendKey(APlayerController* PC,FKey Key,EInputEvent Event)
	{
		if(PC->PlayerInput) PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr,IPlatformInputDeviceMapper::Get().GetDefaultInputDevice(),Key,Event,Event==IE_Pressed?1.f:0.f,false,FPlatformTime::Cycles64()));
	}
	/** Releases the previous turn keys and exercises the stage-specific keyboard binding when direction changes. */
	void SetDirection(APlayerController* PC,int32 Desired,int32 Stage)
	{
		if(Desired==LastDirection) return;
		for(const FKey Key:{EKeys::D,EKeys::Left,EKeys::Right}) SendKey(PC,Key,IE_Released);
		if(Desired) SendKey(PC,Stage==1?EKeys::Left:(Stage==0?EKeys::D:EKeys::Right),IE_Pressed);
		LastDirection=Desired;
	}
	FAutomationTestBase* Test;
	double Started;
	double FinishedAt=0;
	double CleanupAt=0;
	int32 LastConfirmedStage=INDEX_NONE;
	int32 LastDirection=0;
	bool bEmulate=false;
	bool bEmulationSet=false;
	bool bReleaseConfirm=false;
	bool bCaptured=false;
	TMap<int32, FVector> StartPositions;
	TSet<int32> FixedSlots;
	double FirstKeyTime = 0;
	bool bInputInspected=false;
	bool bInitialCapture=false;
	int32 ControlsChecked=0;
	double ControlCheckAt=0;
	double LastDiagnostic=0;
	double LastInputDiagnostic=0;
};

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FSafeMultiplayerPIETest,"ChaosCarnival.SafeCracking.MultiplayerPIE",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
/** Registers listen-server, dedicated-server and impaired-network variants for the automation runner. */
void FSafeMultiplayerPIETest::GetTests(TArray<FString>& Names,TArray<FString>& Commands) const
{
	Names.Add(TEXT("ListenServer")); Commands.Add(TEXT("Listen"));
	Names.Add(TEXT("DedicatedServer")); Commands.Add(TEXT("Dedicated"));
	Names.Add(TEXT("LatencyAndPacketLoss")); Commands.Add(TEXT("Loss"));
}
/** Loads the station map and queues a four-client PIE session, the selected scenario and teardown. */
bool FSafeMultiplayerPIETest::RunTest(const FString& Parameters)
{
	FEditorFileUtils::LoadMap(TEXT("/Game/Minigames/SafeCracking/L_SafeCracking"), false, true);
	auto* Settings=GetMutableDefault<ULevelEditorPlaySettings>();
	Settings->SetPlayNumberOfClients(4); Settings->SetRunUnderOneProcess(true);
	Settings->SetPlayNetMode(Parameters==TEXT("Listen")?PIE_ListenServer:PIE_Client);
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FSafePIEScenario>(this,Parameters==TEXT("Loss")));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
