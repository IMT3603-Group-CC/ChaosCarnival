#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/CarnivalHudTypes.h"
#include "CarnivalHudWidget.generated.h"

class APlayerState;
class UPanelWidget;
class UPlayerCardWidget;

/**
 * @brief The in-game HUD: one UPlayerCardWidget per player, in turn order.
 *
 * Reads every player's PlayerState on a timer and updates the cards. Polling is
 * intentional: PlayerStatusComponent and IsSpectator() have no change notifications.
 * Make a Blueprint child (WBP_CarnivalHud) that contains a panel (e.g. a
 * HorizontalBox) named "CardContainer", and set PlayerCardClass to WBP_PlayerCard.
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API UCarnivalHudWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Collects every player's HUD values, sorted the same way on every machine:
	 * turn order first (players without a turn index last), then server-assigned player ID.
	 * @param World World to read the GameState from.
	 * @param LocalPlayerState PlayerState of the player who owns the HUD (sets bIsLocal).
	 * @param OutPlayers Filled with one entry per AChaosCarnivalPlayerState.
	 */
	static void GatherPlayerData(const UWorld* World, const APlayerState* LocalPlayerState,
		TArray<FCarnivalHudPlayerData>& OutPlayers);

	/** @brief Reads the latest player data and updates the cards now. */
	UFUNCTION(BlueprintCallable, Category="HUD")
	void RefreshHud();

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** @brief Panel the cards are added to. Must be named "CardContainer". Its children are managed by code. */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UPanelWidget> CardContainer;

	/** @brief Card widget created for each player (WBP_PlayerCard). */
	UPROPERTY(EditDefaultsOnly, Category="HUD")
	TSubclassOf<UPlayerCardWidget> PlayerCardClass;

	/** @brief How often the HUD is refreshed, in seconds. */
	UPROPERTY(EditDefaultsOnly, Category="HUD", meta=(ClampMin="0.05"))
	float RefreshInterval = 0.25f;

private:
	/** @brief Puts the cards into CardContainer in the given order, rebuilding as few as possible. */
	void SyncCardOrder(const TArray<UPlayerCardWidget*>& OrderedCards);

	/** @brief One card per player, kept across refreshes so cards and their animations survive re-sorting. */
	UPROPERTY(Transient)
	TMap<int32, TObjectPtr<UPlayerCardWidget>> CardsByPlayerId;

	FTimerHandle RefreshTimer;
	bool bWarnedMissingCardClass = false;
};
