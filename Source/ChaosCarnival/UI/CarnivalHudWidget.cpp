#include "CarnivalHudWidget.h"
#include "WebBrowser.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/Health/HealthComponent.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Player/PlayerStatus/PlayerStatusComponent.h"


/**
 * @brief Loads the HUD page and starts the refresh timer.
 */
void UCarnivalHudWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// The HUD only displays information, so mouse clicks pass through to the game
	SetVisibility(ESlateVisibility::HitTestInvisible);

	if (Browser)
	{
		const FString FullPath = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / HtmlPath);
		Browser->LoadURL(TEXT("file:///") + FullPath.Replace(TEXT("\\"), TEXT("/")));
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(RefreshTimer, this, &UCarnivalHudWidget::RefreshHud, RefreshInterval, true);
	}
}

/**
 * @brief Stops the refresh timer when the widget is removed.
 */
void UCarnivalHudWidget::NativeDestruct()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RefreshTimer);
	}
	Super::NativeDestruct();
}

/**
 * @brief Sends the latest player data to the page.
 * Calls are ignored until the page has loaded and defined updateHud.
 */
void UCarnivalHudWidget::RefreshHud()
{
	if (!Browser) return;

	const FString Json = BuildHudJson();
	Browser->ExecuteJavascript(FString::Printf(TEXT("window.updateHud && window.updateHud(%s);"), *Json));
}

/**
 * @brief Collects every player's HUD values into the JSON format hud.html expects.
 * @return JSON like { "players": [ { "id": 0, "name": "...", "health": 100, ... } ] }
 */
FString UCarnivalHudWidget::BuildHudJson() const
{
	const APlayerController* PC = GetOwningPlayer();
	const APlayerState* LocalPlayerState = PC ? PC->PlayerState : nullptr;
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;

	TArray<TSharedPtr<FJsonValue>> Players;

	if (GameState)
	{
		// Same order on every machine: turn order first, then server-assigned player ID
		TArray<TObjectPtr<APlayerState>> SortedPlayers = GameState->PlayerArray;
		auto TurnIndexOf = [](const APlayerState& PlayerState) -> int32
		{
			const AChaosCarnivalPlayerState* CPS = Cast<const AChaosCarnivalPlayerState>(&PlayerState);
			const UPlayerStatusComponent* Status = CPS ? CPS->GetPlayerStatusComponent() : nullptr;
			return (Status && Status->GetTurnIndex() != INDEX_NONE) ? Status->GetTurnIndex() : MAX_int32;
		};
		SortedPlayers.Sort([&TurnIndexOf](const APlayerState& A, const APlayerState& B)
		{
			const int32 TurnA = TurnIndexOf(A);
			const int32 TurnB = TurnIndexOf(B);
			if (TurnA != TurnB) return TurnA < TurnB;
			return A.GetPlayerId() < B.GetPlayerId();
		});

		for (APlayerState* PlayerStateBase : SortedPlayers)
		{
			const AChaosCarnivalPlayerState* PS = Cast<AChaosCarnivalPlayerState>(PlayerStateBase);
			if (!PS) continue;

			TSharedRef<FJsonObject> Player = MakeShared<FJsonObject>();
			Player->SetNumberField(TEXT("id"), PS->GetPlayerId());
			Player->SetStringField(TEXT("name"), PS->GetPlayerName());
			Player->SetStringField(TEXT("avatar"), TEXT(""));   // TODO: avatar ID once it exists

			if (const UHealthComponent* Health = PS->GetHealthComponent())
			{
				Player->SetNumberField(TEXT("health"), Health->GetHealth());
				Player->SetNumberField(TEXT("maxHealth"), Health->GetMaxHealth());
				Player->SetBoolField(TEXT("dead"), Health->IsDead());
			}
			if (const UTicketComponent* Tickets = PS->GetTicketComponent())
			{
				Player->SetNumberField(TEXT("tickets"), Tickets->GetTickets());
			}
			if (const UJokerCardComponent* JokerCards = PS->GetJokerCardComponent())
			{
				Player->SetNumberField(TEXT("jokers"), JokerCards->GetJokerCards());
			}

			Player->SetBoolField(TEXT("eliminated"), PS->IsSpectator());   // set by TurnManager::EliminatePlayer

			const UPlayerStatusComponent* Status = PS->GetPlayerStatusComponent();
			Player->SetBoolField(TEXT("active"), Status && Status->IsActiveTurn());
			Player->SetBoolField(TEXT("skipped"), false);   // TODO: skipped turns once they exist
			Player->SetBoolField(TEXT("isLocal"), PS == LocalPlayerState);

			Players.Add(MakeShared<FJsonValueObject>(Player));
		}
	}

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetArrayField(TEXT("players"), Players);

	FString Output;
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
		TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Output);
	FJsonSerializer::Serialize(Root, Writer);
	return Output;
}