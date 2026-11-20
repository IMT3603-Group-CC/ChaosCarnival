#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "HighStrikerHudWidget.generated.h"

class AHighStrikerPawn;
class UProgressBar;
class UTextBlock;

/**
 * Shows the local player how far they are while mashing in High Striker.
 *
 * The layout lives in WBP_HighStrikerHud. It must contain a progress bar named ProgressBar,
 * and can contain a text named CountText.
 */
UCLASS()
class CHAOSCARNIVAL_API UHighStrikerHudWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * Sets the pawn whose progress is shown.
	 *
	 * @param InPawn The local player's pawn
	 */
	void SetPawn(AHighStrikerPawn* InPawn);

protected:
	/** Lets clicks pass through the HUD, so left mouse presses reach the game. */
	virtual void NativeConstruct() override;

	/** Updates the bar and the text from the pawn every frame. */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** Fills up as the player presses. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UProgressBar> ProgressBar;

	/** Shows the presses, like "37 / 100". */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CountText;

private:
	/** The pawn whose progress is shown. */
	TWeakObjectPtr<AHighStrikerPawn> Pawn;
};