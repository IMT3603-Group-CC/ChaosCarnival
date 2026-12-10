#include "UI/Panels/HudPanelWidget.h"
#include "Core/ChaosCarnivalGameState.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Engine/World.h"
#include "TimerManager.h"

namespace
{
	/** How often a panel checks again for a game state or PlayerState that has not replicated yet. */
	constexpr float BindRetryInterval = 0.2f;

	/** After this long without a game state, a panel logs one warning (and keeps trying). */
	constexpr float BindWarnAfterSeconds = 10.f;
}

void UHudPanelWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// Keep the panel visible in the UMG designer.
	if (IsDesignTime())
	{
		return;
	}

	bPanelShown = false;
	SetVisibility(ESlateVisibility::Collapsed);
	if (bStartVisible)
	{
		ShowPanel();
	}

	// On clients the game state and PlayerState can arrive after the HUD is created.
	if (!TryBindTurnState())
	{
		BindWaitSeconds = 0.f;
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().SetTimer(
				BindRetryTimer, this, &UHudPanelWidget::RetryBindTurnState, BindRetryInterval, true);
		}
	}
}

void UHudPanelWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BindRetryTimer);
	}

	if (AChaosCarnivalGameState* GameState = BoundGameState.Get())
	{
		GameState->OnTurnStateChanged.RemoveDynamic(this, &UHudPanelWidget::HandleTurnStateChanged);
	}
	BoundGameState.Reset();

	SetUIInputRequested(false);
	bPanelShown = false;

	Super::NativeDestruct();
}

void UHudPanelWidget::ShowPanel()
{
	if (bPanelShown)
	{
		return;
	}
	bPanelShown = true;

	// Not "Visible": the panel covers the whole screen, and only its content should catch clicks.
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	if (bTakesMouseInput)
	{
		SetUIInputRequested(true);
	}

	OnPanelShown();
}

void UHudPanelWidget::HidePanel()
{
	if (!bPanelShown)
	{
		return;
	}
	bPanelShown = false;

	SetVisibility(ESlateVisibility::Collapsed);
	SetUIInputRequested(false);

	OnPanelHidden();
}

AChaosCarnivalGameState* UHudPanelWidget::GetChaosGameState() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetGameState<AChaosCarnivalGameState>() : nullptr;
}

ETurnPhase UHudPanelWidget::GetTurnPhase() const
{
	const AChaosCarnivalGameState* GameState = GetChaosGameState();
	return GameState ? GameState->GetTurnPhase() : ETurnPhase::NotStarted;
}

int32 UHudPanelWidget::GetActivePlayerIndex() const
{
	const AChaosCarnivalGameState* GameState = GetChaosGameState();
	return GameState ? GameState->GetActivePlayerIndex() : INDEX_NONE;
}

int32 UHudPanelWidget::GetRoundNumber() const
{
	const AChaosCarnivalGameState* GameState = GetChaosGameState();
	return GameState ? GameState->GetRoundNumber() : 0;
}

int32 UHudPanelWidget::GetMaxRounds() const
{
	const AChaosCarnivalGameState* GameState = GetChaosGameState();
	return GameState ? GameState->GetMaxRounds() : 0;
}

bool UHudPanelWidget::IsLocalPlayersTurn() const
{
	const int32 LocalIndex = GetLocalBoardPlayerIndex();
	const int32 ActiveIndex = GetActivePlayerIndex();
	return LocalIndex != INDEX_NONE && ActiveIndex != INDEX_NONE && LocalIndex == ActiveIndex;
}

AChaosCarnivalPlayerState* UHudPanelWidget::GetLocalChaosPlayerState() const
{
	const APlayerController* PlayerController = GetOwningPlayer();
	return PlayerController ? PlayerController->GetPlayerState<AChaosCarnivalPlayerState>() : nullptr;
}

int32 UHudPanelWidget::GetLocalBoardPlayerIndex() const
{
	const AChaosCarnivalPlayerState* PlayerState = GetLocalChaosPlayerState();
	return PlayerState ? PlayerState->BoardPlayerIndex : INDEX_NONE;
}

AChaosCarnivalPlayerController* UHudPanelWidget::GetChaosPlayerController() const
{
	return Cast<AChaosCarnivalPlayerController>(GetOwningPlayer());
}

void UHudPanelWidget::NativeOnTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber)
{
	OnTurnStateChanged(Phase, ActivePlayerIndex, RoundNumber);
}

void UHudPanelWidget::HandleTurnStateChanged(ETurnPhase Phase, int32 InActivePlayerIndex, int32 InRoundNumber)
{
	NativeOnTurnStateChanged(Phase, InActivePlayerIndex, InRoundNumber);
}

bool UHudPanelWidget::TryBindTurnState()
{
	if (BoundGameState.IsValid())
	{
		return true;
	}

	// Wait for the PlayerState too, so IsLocalPlayersTurn works in the first report.
	AChaosCarnivalGameState* GameState = GetChaosGameState();
	if (!GameState || !GetLocalChaosPlayerState())
	{
		return false;
	}

	GameState->OnTurnStateChanged.AddUniqueDynamic(this, &UHudPanelWidget::HandleTurnStateChanged);
	BoundGameState = GameState;

	// Report the state the panel missed while it was waiting.
	HandleTurnStateChanged(GameState->GetTurnPhase(), GameState->GetActivePlayerIndex(), GameState->GetRoundNumber());
	return true;
}

void UHudPanelWidget::RetryBindTurnState()
{
	if (TryBindTurnState())
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(BindRetryTimer);
		}
		return;
	}

	BindWaitSeconds += BindRetryInterval;
	if (!bWarnedNoGameState && BindWaitSeconds >= BindWarnAfterSeconds)
	{
		bWarnedNoGameState = true;
		UE_LOG(LogTemp, Warning,
			TEXT("HudPanelWidget %s: still no ChaosCarnivalGameState or ChaosCarnivalPlayerState after %.0f s. ")
			TEXT("Is the GameMode's GameStateClass AChaosCarnivalGameState?"),
			*GetName(), BindWarnAfterSeconds);
	}
}

void UHudPanelWidget::SetUIInputRequested(bool bRequested)
{
	if (bHasUIInputRequest == bRequested)
	{
		return;
	}

	AChaosCarnivalPlayerController* PlayerController = GetChaosPlayerController();
	if (PlayerController)
	{
		if (bRequested)
		{
			PlayerController->AddUIInputRequest(this);
		}
		else
		{
			PlayerController->RemoveUIInputRequest(this);
		}
	}
	else if (bRequested)
	{
		// No ChaosCarnivalPlayerController to ask, so there is no request to remember.
		return;
	}

	// Releasing always clears the flag, even if the controller is already gone.
	bHasUIInputRequest = bRequested;
}
