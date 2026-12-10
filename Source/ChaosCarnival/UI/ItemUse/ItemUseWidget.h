#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "ItemUseWidget.generated.h"

class AChaosCarnivalPlayerState;
class UItemDefinition;
class UItemUseWidget;
class UTextBlock;
class UVerticalBox;

/** @brief Fired when the item use screen closes. True if an item was sent to the server, false if the player backed out. */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnItemUseScreenClosed, bool);

/** @brief One choice on the item use screen: an item, or a rival to use the picked weapon on. */
UCLASS()
class CHAOSCARNIVAL_API UItemUseChoiceButton : public UButton
{
	GENERATED_BODY()

public:
	void Configure(UItemUseWidget* InScreen, UItemDefinition* InItem, AActor* InTarget);

private:
	UFUNCTION()
	void Choose();

	UPROPERTY(Transient)
	TObjectPtr<UItemUseWidget> Screen;

	UPROPERTY(Transient)
	TObjectPtr<UItemDefinition> Item;

	UPROPERTY(Transient)
	TObjectPtr<AActor> Target;
};

/**
 * @brief Lets the local player pick an item from their inventory, and a rival for weapons, then asks the server to use it.
 * Traps go on the player's own tile and utility items on the player, so they need no target.
 * Opened by the action panel's Use item button. Built in code, so it needs no Widget Blueprint.
 */
UCLASS()
class CHAOSCARNIVAL_API UItemUseWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** @brief Picks an item, or a rival for the picked weapon. Called by the choice buttons. */
	void HandleChoice(UItemDefinition* Item, AActor* Target);

	/** @brief Goes back from the rival list to the items, or closes the screen without using anything. */
	UFUNCTION()
	void Back();

	/** @brief Closes the screen without using anything. */
	void Cancel();

	/** @brief The rivals Owner can hit with a weapon: every other player who is still alive. */
	static TArray<AChaosCarnivalPlayerState*> GetRivals(const APlayerController* Owner);

	FOnItemUseScreenClosed OnClosed;

protected:
	virtual void NativeOnInitialized() override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	void ShowItems();
	void ShowRivals(UItemDefinition* Weapon);
	UItemUseChoiceButton* AddChoice(const FText& Label, UItemDefinition* Item, AActor* Target);
	void Close(bool bItemRequested);

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Prompt;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> Choices;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> BackLabel;

	/** The weapon whose target is being picked, or null while picking an item. */
	UPROPERTY(Transient)
	TObjectPtr<UItemDefinition> PickedWeapon;

	bool bClosed = false;
};
