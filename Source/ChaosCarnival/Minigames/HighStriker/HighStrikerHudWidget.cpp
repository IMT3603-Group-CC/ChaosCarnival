#include "HighStrikerHudWidget.h"

#include "Minigames/HighStriker/HighStrikerPawn.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

#define LOCTEXT_NAMESPACE "HighStrikerHudWidget"

/**
 * Sets the pawn whose progress is shown.
 * @param InPawn The local player's pawn
 */
void UHighStrikerHudWidget::SetPawn(AHighStrikerPawn* InPawn)
{
	Pawn = InPawn;
}

/**
 * Lets clicks pass through the HUD, so left mouse presses reach the game.
 */
void UHighStrikerHudWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// The HUD is only for looking at. Without this it could catch left mouse presses meant for the game.
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

/**
 * Updates the bar and the text from the pawn every frame.
 */
void UHighStrikerHudWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	const AHighStrikerPawn* CurrentPawn = Pawn.Get();
	if (!CurrentPawn)
	{
		return;
	}

	if (ProgressBar)
	{
		ProgressBar->SetPercent(CurrentPawn->GetProgress());
	}

	if (CountText)
	{
		const int32 Target = CurrentPawn->GetTargetPresses();

		// The target arrives when the minigame starts, so until then there is nothing to count.
		CountText->SetText(
			Target > 0
				? FText::Format(LOCTEXT("Count", "{0} / {1}"), CurrentPawn->GetPressCount(), Target)
				: LOCTEXT("Waiting", "Get ready...")
		);
	}
}

#undef LOCTEXT_NAMESPACE