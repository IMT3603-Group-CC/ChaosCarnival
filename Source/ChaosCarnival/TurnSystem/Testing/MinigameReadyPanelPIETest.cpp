#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Core/ChaosCarnivalGameState.h"
#include "Minigames/MinigameManager.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "UI/ChaosCarnivalHUD.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Misc/AutomationTest.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"

namespace
{
class FCheckMinigameReadyPanels : public IAutomationLatentCommand
{
public:
	explicit FCheckMinigameReadyPanels(FAutomationTestBase* InTest) : Test(InTest) {}

	bool Update() override
	{
		if (FPlatformTime::Seconds() > Deadline)
		{
			Test->AddError(FString::Printf(TEXT("Ready-up timed out after %d windows confirmed"), Confirmed.Num()));
			return true;
		}

		for (const auto& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (!World || World->WorldType != EWorldType::PIE) continue;
			TActorIterator<AMinigameManager> Managers(World);
			auto* Manager = Managers ? *Managers : nullptr;
			auto* State = World->GetGameState<AChaosCarnivalGameState>();
			auto* PC = Cast<AChaosCarnivalPlayerController>(World->GetFirstPlayerController());
			if (!Manager || !PC || !State) continue;
			if (Manager->HasAuthority() && !bStarted && State->GetActivePlayerIndex() != INDEX_NONE)
			{
				bStarted = Manager->StartRandomMinigame();
			}
			auto* HUD = Cast<AChaosCarnivalHUD>(PC->GetHUD());
			if (!HUD) continue;
			auto* Panel = HUD->FindPanelByClass(GetDefault<UChaosCarnivalSettings>()->MinigameReadyPanelClass.LoadSynchronous());
			if (!Panel) continue;
			if (Confirmed.Num() == 4 && !Manager->IsWaitingForReady() && !Panel->IsPanelShown())
			{
				Closed.Add(World);
			}
			if (Confirmed.Contains(World) || !Panel->IsPanelShown() || !Manager->GetReadyUpMinigame()) continue;
			Test->TestEqual(TEXT("Panel uses the four-player roster"), Manager->GetReadyUpPlayerCount(), 4);
			Confirmed.Add(World);
			PC->RequestReadyForMinigame();
		}
		return Closed.Num() == 4;
	}

private:
	FAutomationTestBase* Test;
	double Deadline = FPlatformTime::Seconds() + 75;
	bool bStarted = false;
	TSet<UWorld*> Confirmed;
	TSet<UWorld*> Closed;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBoardReadyPanelPIETest, "ChaosCarnival.Board.MultiplayerReadyPanel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBoardReadyPanelPIETest::RunTest(const FString& Parameters)
{
	FEditorFileUtils::LoadMap(TEXT("/Game/FAB/Maps/RPGTinyFantasyForest/MP_Island"), false, true);
	auto* Settings = GetMutableDefault<ULevelEditorPlaySettings>();
	Settings->SetPlayNumberOfClients(4);
	Settings->SetRunUnderOneProcess(true);
	Settings->SetPlayNetMode(PIE_ListenServer);
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FCheckMinigameReadyPanels>(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
