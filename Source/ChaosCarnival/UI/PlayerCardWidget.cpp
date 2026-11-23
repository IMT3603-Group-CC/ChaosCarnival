#include "PlayerCardWidget.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "Settings/ChaosCarnivalSettings.h"


namespace
{
	/** @brief Brushes left at their default value in the Blueprint are treated as "not set". */
	bool IsBrushSet(const FSlateBrush& Brush)
	{
		static const FSlateBrush DefaultBrush;
		return Brush != DefaultBrush;
	}

	/** @brief Shows or hides an optional widget. Hidden keeps its space so cards don't change size. */
	void SetShown(UWidget* Widget, bool bShown)
	{
		if (Widget)
		{
			Widget->SetVisibility(bShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
		}
	}

	void SetTextColor(UTextBlock* Text, const FSlateColor& Color)
	{
		if (Text)
		{
			Text->SetColorAndOpacity(Color);
		}
	}
}


void UPlayerCardWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// Runs once, before the HUD's first SetPlayerData.
	if (AvatarImage)
	{
		DesignerAvatarBrush = AvatarImage->GetBrush();
	}
}

/**
 * @brief Shows the given player data on the card and fires change events.
 */
void UPlayerCardWidget::SetPlayerData(const FCarnivalHudPlayerData& Data)
{
	const bool bFirstData = !bHasData;
	const FCarnivalHudPlayerData OldData = CurrentData;

	CurrentData = Data;
	bHasData = true;

	ApplyVisuals(Data);

	if (!bFirstData)
	{
		FireChangeEvents(OldData, Data);
	}
	OnDataApplied(Data);
}

/**
 * @brief Updates every bound widget from Data.
 */
void UPlayerCardWidget::ApplyVisuals(const FCarnivalHudPlayerData& Data)
{
	const bool bOut = Data.bEliminated || Data.bDead;

	// Texts
	if (NameText)
	{
		NameText->SetText(FText::FromString(Data.PlayerName.IsEmpty() ? TEXT("Player") : Data.PlayerName));
	}
	if (InitialsText)
	{
		InitialsText->SetText(FText::FromString(Data.Initials));
	}
	if (TicketText)
	{
		TicketText->SetText(FText::AsNumber(Data.Tickets));
	}
	if (JokerText)
	{
		JokerText->SetText(FText::AsNumber(Data.Jokers));
	}

	ApplyPortrait(Data, bOut);

	// Health: clamp like the old page did, so bad values never break the bar
	const int32 MaxHealth = FMath::Max(1, Data.MaxHealth);
	const int32 Health = FMath::Clamp(Data.Health, 0, MaxHealth);
	const float Fraction = static_cast<float>(Health) / static_cast<float>(MaxHealth);

	if (HealthText)
	{
		HealthText->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), Health, MaxHealth)));
	}
	if (HealthBar)
	{
		HealthBar->SetPercent(Fraction);

		const FSlateBrush& FillBrush =
			Fraction > 0.5f ? HealthHighBrush :
			Fraction > 0.25f ? HealthMidBrush :
			HealthLowBrush;

		if (IsBrushSet(FillBrush) && HealthBar->GetWidgetStyle().FillImage != FillBrush)
		{
			FProgressBarStyle Style = HealthBar->GetWidgetStyle();
			Style.FillImage = FillBrush;
			HealthBar->SetWidgetStyle(Style);
		}
	}

	// Frame: active > out > normal. Falls back to the normal frame if the chosen one is not set.
	if (Frame)
	{
		const FSlateBrush* FrameBrush =
			Data.bActiveTurn ? &ActiveFrameBrush :
			bOut ? &OutFrameBrush :
			&NormalFrameBrush;

		if (!IsBrushSet(*FrameBrush))
		{
			FrameBrush = &NormalFrameBrush;
		}
		if (IsBrushSet(*FrameBrush))
		{
			Frame->SetBrush(*FrameBrush);   // UImage::SetBrush skips identical brushes
		}
	}

	// Text colours (the active frame is gold, so it needs dark text)
	const FSlateColor& TextColor = Data.bActiveTurn ? ActiveTextColor : NormalTextColor;
	SetTextColor(NameText, TextColor);
	SetTextColor(InitialsText, TextColor);
	SetTextColor(HealthText, TextColor);
	SetTextColor(TicketText, TextColor);
	SetTextColor(JokerText, TextColor);
	SetTextColor(YouText, TextColor);

	// Optional markers
	SetShown(YouText, Data.bIsLocal);
	SetShown(TurnArrow, Data.bActiveTurn);
	SetShown(OutStamp, bOut);   // eliminated wins over dead; both show the same stamp

	// Grey out the whole card when the player is out
	SetColorAndOpacity(bOut ? OutTint : FLinearColor::White);
}

/**
 * @brief Swaps the avatar between the character's portrait and the initials.
 */
void UPlayerCardWidget::ApplyPortrait(const FCarnivalHudPlayerData& Data, bool bOut)
{
	const FPlayerCharacterOption* Character = UChaosCarnivalSettings::GetPlayerCharacter(Data.CharacterIndex);
	// Loaded on the spot like the character models: portraits are small, and cards only update when their data changes.
	UTexture2D* Portrait = Character ? Character->Portrait.LoadSynchronous() : nullptr;

	if (AvatarImage)
	{
		if (Portrait)
		{
			// Only the picture changes; the Designer's image size and draw settings stay.
			AvatarImage->SetBrushFromTexture(Portrait);
		}
		else
		{
			AvatarImage->SetBrush(DesignerAvatarBrush);
		}
		AvatarImage->SetColorAndOpacity(bOut ? OutAvatarTint : FLinearColor::White);
	}

	// Without an AvatarImage the portrait has nowhere to go, so the initials stay.
	SetShown(InitialsText, !(AvatarImage && Portrait));
}

/**
 * @brief Fires the Blueprint events for every value that changed.
 */
void UPlayerCardWidget::FireChangeEvents(const FCarnivalHudPlayerData& Old, const FCarnivalHudPlayerData& New)
{
	if (!Old.bActiveTurn && New.bActiveTurn)
	{
		OnBecameActive();
	}
	else if (Old.bActiveTurn && !New.bActiveTurn)
	{
		OnStoppedBeingActive();
	}

	if (Old.Tickets != New.Tickets)
	{
		OnTicketsChanged(New.Tickets, New.Tickets - Old.Tickets);
	}
	if (Old.Jokers != New.Jokers)
	{
		OnJokersChanged(New.Jokers, New.Jokers - Old.Jokers);
	}

	if (!Old.bEliminated && New.bEliminated)
	{
		OnEliminated();
	}
}
