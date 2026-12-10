#include "CarouselHudWidget.h"

#include "Minigames/ShrinkingCarousel/CarouselCharacter.h"
#include "Minigames/ShrinkingCarousel/CarouselPlatform.h"
#include "Minigames/ShrinkingCarousel/ShrinkingCarouselMinigame.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerState.h"

#define LOCTEXT_NAMESPACE "CarouselHudWidget"

/**
 * Connects the HUD to the character it shows.
 *
 * @param InCharacter The carousel character of the player whose screen this is
 */
void UCarouselHudWidget::SetCharacter(ACarouselCharacter* InCharacter)
{
	Character = InCharacter;
}

/**
 * Always shown, and never takes the mouse: left-click is a shove.
 * Set here rather than in the Widget Blueprint, because this HUD does not work any other way.
 */
void UCarouselHudWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	bStartVisible = true;
	bTakesMouseInput = false;

	if (ShoveBar)
	{
		ShoveBar->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
}

/**
 * Updates every text from the character, the minigame and the carousel.
 */
void UCarouselHudWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	if (!Character.IsValid())
	{
		Character = Cast<ACarouselCharacter>(GetOwningPlayerPawn());
	}

	// The minigame and the carousel are in the minigame level, which can finish loading after the HUD appears.
	if (UWorld* World = GetWorld())
	{
		if (!Minigame.IsValid())
		{
			TActorIterator<AShrinkingCarouselMinigame> FoundMinigame(World);
			Minigame = FoundMinigame ? *FoundMinigame : nullptr;
		}

		if (!Carousel.IsValid())
		{
			TActorIterator<ACarouselPlatform> FoundCarousel(World);
			Carousel = FoundCarousel ? *FoundCarousel : nullptr;
		}
	}

	UpdateCountdown();
	UpdateStatus();
	UpdateShove();
	UpdateEnd();
}

/**
 * Shows "3", "2", "1" during the countdown, then "GO!" for a moment.
 */
void UCarouselHudWidget::UpdateCountdown()
{
	FText Countdown;

	if (const AShrinkingCarouselMinigame* CurrentMinigame = Minigame.Get())
	{
		if (CurrentMinigame->IsCountingDownToGo())
		{
			Countdown = FText::AsNumber(FMath::CeilToInt(CurrentMinigame->GetCountdownRemaining()));
		}
		else
		{
			const float SinceGo = CurrentMinigame->GetTimeSinceGo();
			if (SinceGo >= 0.f && SinceGo < GoShowTime)
			{
				Countdown = LOCTEXT("Go", "GO!");
			}
		}
	}

	SetTextShown(CountdownText, Countdown);
}

/**
 * Shows how many players are left, the time left, and when the next ring falls.
 */
void UCarouselHudWidget::UpdateStatus()
{
	SetTextShown(PlayersLeftText, FText::Format(LOCTEXT("PlayersLeft", "Players left: {0}"), CountPlayersStanding()));

	// Once the round is over, the clock and the rings no longer matter.
	const bool bRoundOver = Minigame.IsValid() && Minigame->IsRoundOver();

	FText TimeLeft;
	const float SecondsLeft = Minigame.IsValid() && !bRoundOver ? Minigame->GetTimeLeft() : -1.f;
	if (SecondsLeft >= 0.f)
	{
		const int32 WholeSeconds = FMath::CeilToInt(SecondsLeft);
		const FText Clock = FText::FromString(FString::Printf(TEXT("%d:%02d"), WholeSeconds / 60, WholeSeconds % 60));
		TimeLeft = FText::Format(LOCTEXT("TimeLeft", "Time left: {0}"), Clock);
	}
	SetTextShown(TimeText, TimeLeft);

	FText NextRing;
	if (const ACarouselPlatform* CurrentCarousel = Carousel.Get(); CurrentCarousel && CurrentCarousel->IsRunning() && !bRoundOver)
	{
		const float UntilDrop = CurrentCarousel->GetTimeUntilNextDrop();
		NextRing = UntilDrop >= 0.f
			? FText::Format(LOCTEXT("NextRing", "Next ring falls in {0}"), FMath::CeilToInt(UntilDrop))
			: LOCTEXT("LastRing", "Only the middle is left!");
	}
	SetTextShown(RingText, NextRing);
}

/**
 * Shows whether the player can shove, or how long until they can. Hidden once they are out.
 */
void UCarouselHudWidget::UpdateShove()
{
	const ACarouselCharacter* CurrentCharacter = Character.Get();

	// Shown during the countdown too, so players know which button to use. Hidden once the round is decided.
	const AShrinkingCarouselMinigame* CurrentMinigame = Minigame.Get();
	const bool bRoundDecided = CurrentMinigame
		&& (CurrentMinigame->GetWinner() || CurrentMinigame->IsTimeUp() || CurrentMinigame->IsRoundOver());
	const bool bShowShove = CurrentCharacter && !CurrentCharacter->HasFallenOff() && !bRoundDecided;

	if (ShoveBar)
	{
		ShoveBar->SetVisibility(bShowShove ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (!bShowShove)
	{
		SetTextShown(ShoveText, FText::GetEmpty());
		return;
	}

	const float Remaining = CurrentCharacter->GetShoveCooldownRemaining();

	if (Remaining > 0.f)
	{
		FNumberFormattingOptions OneDecimal;
		OneDecimal.MinimumFractionalDigits = 1;
		OneDecimal.MaximumFractionalDigits = 1;
		SetTextShown(ShoveText, FText::Format(LOCTEXT("ShoveCooldown", "Shove in {0}"), FText::AsNumber(Remaining, &OneDecimal)));
	}
	else
	{
		SetTextShown(ShoveText, LOCTEXT("ShoveReady", "Shove ready! (Space)"));
	}

	if (ShoveBar)
	{
		const float Cooldown = CurrentCharacter->GetShoveCooldown();
		ShoveBar->SetPercent(Cooldown > 0.f ? 1.f - Remaining / Cooldown : 1.f);
	}
}

/**
 * Shows "You're out!" once the player has fallen off, and how the round ended: the winner, "Time's up!",
 * or "Round over!" once the minigame has finished (seen when the level is played on its own, with no board to go back to).
 */
void UCarouselHudWidget::UpdateEnd()
{
	FText WinnerMessage;
	const AShrinkingCarouselMinigame* CurrentMinigame = Minigame.Get();

	if (const APlayerState* WinnerState = CurrentMinigame ? CurrentMinigame->GetWinner() : nullptr)
	{
		const bool bLocalPlayerWon = Character.IsValid() && Character->GetPlayerState() == WinnerState;
		WinnerMessage = bLocalPlayerWon
			? LOCTEXT("YouWin", "You win!")
			: FText::Format(LOCTEXT("PlayerWins", "{0} wins!"), FText::FromString(WinnerState->GetPlayerName()));
	}
	else if (CurrentMinigame && CurrentMinigame->IsTimeUp())
	{
		WinnerMessage = LOCTEXT("TimeUp", "Time's up!");
	}
	else if (CurrentMinigame && CurrentMinigame->IsRoundOver())
	{
		WinnerMessage = LOCTEXT("RoundOver", "Round over!");
	}
	SetTextShown(WinnerText, WinnerMessage);

	// Once the winner is shown, "You're out!" is old news.
	const bool bOut = Character.IsValid() && Character->HasFallenOff() && WinnerMessage.IsEmpty();
	SetTextShown(OutText, bOut ? LOCTEXT("Out", "You're out!\nWatching the others...") : FText::GetEmpty());
}

int32 UCarouselHudWidget::CountPlayersStanding() const
{
	int32 Standing = 0;

	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<ACarouselCharacter> It(World); It; ++It)
		{
			if (!It->HasFallenOff())
			{
				++Standing;
			}
		}
	}

	return Standing;
}

void UCarouselHudWidget::SetTextShown(UTextBlock* TextBlock, const FText& NewText)
{
	if (!TextBlock)
	{
		return;
	}

	if (NewText.IsEmpty())
	{
		TextBlock->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	TextBlock->SetText(NewText);
	TextBlock->SetVisibility(ESlateVisibility::HitTestInvisible);
}

#undef LOCTEXT_NAMESPACE
