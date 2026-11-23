#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Styling/SlateBrush.h"
#include "Styling/SlateColor.h"
#include "UI/CarnivalHudTypes.h"
#include "PlayerCardWidget.generated.h"

class UImage;
class UProgressBar;
class UTextBlock;

/**
 * @brief One player's card on the HUD.
 *
 * The Blueprint child (WBP_PlayerCard) owns all layout and styling. This class
 * only fills in the values and swaps brushes/colours by state. Designers can
 * animate changes with the On... events, which fire after the new values are applied.
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API UPlayerCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * @brief Shows the given player data on the card.
	 * Fires the change events by comparing with the previous data,
	 * except on the very first call.
	 */
	UFUNCTION(BlueprintCallable, Category="HUD")
	void SetPlayerData(const FCarnivalHudPlayerData& Data);

	/** @brief The data last passed to SetPlayerData. */
	UFUNCTION(BlueprintPure, Category="HUD")
	const FCarnivalHudPlayerData& GetPlayerData() const { return CurrentData; }

	/** @brief ID of the player this card shows, or INDEX_NONE before the first SetPlayerData. */
	UFUNCTION(BlueprintPure, Category="HUD")
	int32 GetPlayerId() const { return CurrentData.PlayerId; }

	/** @brief True once SetPlayerData has been called at least once. */
	bool HasPlayerData() const { return bHasData; }

protected:
	/** @brief Remembers AvatarImage's Designer brush, to go back to when there is no portrait to show. */
	virtual void NativeOnInitialized() override;

	// ---- Widgets (names must match exactly in the Designer) ----

	/** @brief Card background. Its brush is swapped between Normal/Active/Out. */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UImage> Frame;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> NameText;

	/** @brief Initials shown on the avatar, e.g. "P1". Hidden while AvatarImage shows the character's portrait. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> InitialsText;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UProgressBar> HealthBar;

	/** @brief Health as "80 / 100". */
	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> HealthText;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> TicketText;

	UPROPERTY(meta=(BindWidget))
	TObjectPtr<UTextBlock> JokerText;

	/** @brief "YOU" label, only visible on the local player's card. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> YouText;

	/** @brief Marker shown only while it is this player's turn. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> TurnArrow;

	/** @brief Stamp/overlay shown when the player is eliminated or dead. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> OutStamp;

	/**
	 * @brief The player's character portrait (Project Settings > Chaos Carnival > Player Characters > Portrait),
	 * tinted with OutAvatarTint when the player is out. Keeps its Designer brush, with the initials on top,
	 * while the player has no character yet or their character has no portrait.
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UImage> AvatarImage;

	// ---- Style ----
	// Brushes left at their default value are ignored, so the Designer's own brush stays.

	UPROPERTY(EditDefaultsOnly, Category="Style")
	FSlateBrush NormalFrameBrush;

	/** @brief Frame while it is this player's turn. Wins over the Out frame. */
	UPROPERTY(EditDefaultsOnly, Category="Style")
	FSlateBrush ActiveFrameBrush;

	/** @brief Frame when the player is eliminated or dead. */
	UPROPERTY(EditDefaultsOnly, Category="Style")
	FSlateBrush OutFrameBrush;

	/** @brief Health bar fill above 50%. */
	UPROPERTY(EditDefaultsOnly, Category="Style")
	FSlateBrush HealthHighBrush;

	/** @brief Health bar fill above 25% (up to 50%). */
	UPROPERTY(EditDefaultsOnly, Category="Style")
	FSlateBrush HealthMidBrush;

	/** @brief Health bar fill at 25% or below. */
	UPROPERTY(EditDefaultsOnly, Category="Style")
	FSlateBrush HealthLowBrush;

	/** @brief Text colour on normal and out cards. */
	UPROPERTY(EditDefaultsOnly, Category="Style")
	FSlateColor NormalTextColor = FSlateColor(FLinearColor::White);

	/** @brief Text colour on the active card (the gold frame needs dark text). */
	UPROPERTY(EditDefaultsOnly, Category="Style")
	FSlateColor ActiveTextColor = FSlateColor(FLinearColor(0.05f, 0.03f, 0.02f, 1.0f));

	/** @brief Tint for the whole card when the player is eliminated or dead. */
	UPROPERTY(EditDefaultsOnly, Category="Style")
	FLinearColor OutTint = FLinearColor(0.5f, 0.5f, 0.5f, 0.75f);

	/** @brief Tint for the portrait when the player is eliminated or dead, on top of OutTint. White otherwise. */
	UPROPERTY(EditDefaultsOnly, Category="Style")
	FLinearColor OutAvatarTint = FLinearColor(0.4f, 0.4f, 0.4f, 1.0f);

	// ---- Events for designers (never fired on the first SetPlayerData) ----

	/** @brief It just became this player's turn. */
	UFUNCTION(BlueprintImplementableEvent, Category="HUD|Events")
	void OnBecameActive();

	/** @brief This player's turn just ended. */
	UFUNCTION(BlueprintImplementableEvent, Category="HUD|Events")
	void OnStoppedBeingActive();

	/** @brief Ticket count changed. Delta is negative when tickets were lost. */
	UFUNCTION(BlueprintImplementableEvent, Category="HUD|Events")
	void OnTicketsChanged(int32 NewValue, int32 Delta);

	/** @brief Joker count changed. Delta is negative when jokers were used or lost. */
	UFUNCTION(BlueprintImplementableEvent, Category="HUD|Events")
	void OnJokersChanged(int32 NewValue, int32 Delta);

	/** @brief The player was just eliminated. */
	UFUNCTION(BlueprintImplementableEvent, Category="HUD|Events")
	void OnEliminated();

	/** @brief Fired after every SetPlayerData (including the first), after all other events. */
	UFUNCTION(BlueprintImplementableEvent, Category="HUD|Events")
	void OnDataApplied(const FCarnivalHudPlayerData& Data);

private:
	/** @brief Updates every bound widget from Data. */
	void ApplyVisuals(const FCarnivalHudPlayerData& Data);

	/** @brief Fires the change events by comparing Old with New. */
	void FireChangeEvents(const FCarnivalHudPlayerData& Old, const FCarnivalHudPlayerData& New);

	/**
	 * @brief Shows the character's portrait in AvatarImage and hides the initials, or shows the initials
	 * over the Designer brush when there is no portrait.
	 * @param Data The player's data; its CharacterIndex picks the portrait
	 * @param bOut True if the player is eliminated or dead, to grey the portrait
	 */
	void ApplyPortrait(const FCarnivalHudPlayerData& Data, bool bOut);

	/** @brief AvatarImage's brush from the Designer, see NativeOnInitialized. */
	FSlateBrush DesignerAvatarBrush;

	FCarnivalHudPlayerData CurrentData;
	bool bHasData = false;
};
