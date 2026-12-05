#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "RollercoasterWidget.generated.h"

class UProgressBar;
class UTextBlock;
class UVerticalBox;
class URollercoasterPlayerComponent;
struct FRollercoasterView;

/**
 * The widgets that make up one player's row on the loudness board.
 */
USTRUCT()
struct FRollercoasterWidgetRow
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UTextBlock> Name;

	UPROPERTY()
	TObjectPtr<UProgressBar> Bar;

	UPROPERTY()
	TObjectPtr<UTextBlock> Score;
};

/**
 * The Scream Coaster loudness board, shown on each player's own machine.
 *
 * Builds its own layout in code, so no Widget Blueprint is needed: a panel in the top-left corner with a
 * status line (countdown, when to scream or keep quiet, final placement) and one row per player with their name, a loudness bar
 * and their score. It fills itself in every frame from the player's view.
 */
UCLASS()
class CHAOSCARNIVAL_API URollercoasterWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * Connects the board to the player's component, which holds what the player sees. Call right after creating it.
	 *
	 * @param InComponent The player's Scream Coaster component
	 */
	void SetComponent(URollercoasterPlayerComponent* InComponent);

protected:
	/** Builds the layout. */
	virtual void NativeOnInitialized() override;

	/** Updates the status line and the rows. */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	/** Adds a row for one more player. */
	void AddRow();

	/** "Get ready... 3", "SCREAM!" or "Ride over! You placed 1st". */
	FText GetStatusText(const FRollercoasterView& View) const;

	/** The status line's colour: red on climbs, green on drops. */
	FLinearColor GetStatusColor(const FRollercoasterView& View) const;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> RowBox;

	UPROPERTY(Transient)
	TArray<FRollercoasterWidgetRow> Rows;

	TWeakObjectPtr<URollercoasterPlayerComponent> Component;
};
