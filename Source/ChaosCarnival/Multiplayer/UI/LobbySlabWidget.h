#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "LobbySlabWidget.generated.h"

class UButton;
class UTextBlock;

/**
 * The label under a lobby slab: the player's name, and their character between two arrows that change it.
 * The arrows only show on the player's own machine. Built in code, so it needs no widget asset. ALobbySlab shows it.
 */
UCLASS()
class CHAOSCARNIVAL_API ULobbySlabWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * Shows who stands on the slab.
	 * @param PlayerName The player's name. Empty hides the label, for a slab nobody stands on.
	 * @param CharacterName The name of the player's character.
	 * @param bCanChange True on the player's own machine, to show the arrows that change the character.
	 */
	void ShowPlayer(const FText& PlayerName, const FText& CharacterName, bool bCanChange);

protected:
	virtual void NativeOnInitialized() override;

private:
	UButton* MakeArrow(const FText& Arrow);

	UFUNCTION()
	void HandlePreviousClicked();

	UFUNCTION()
	void HandleNextClicked();

	/** Asks the server to change this player's character. */
	void RequestChange(int32 Direction) const;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CharacterText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> PreviousButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> NextButton;
};
