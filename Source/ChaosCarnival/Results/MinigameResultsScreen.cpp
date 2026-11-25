#include "MinigameResultsScreen.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<SWidget> UMinigameResultsScreen::RebuildWidget()
{
	const FLinearColor Gold(1.f, .72f, .28f);
	auto Label = [](const FText& Text, int32 Size, FLinearColor Color)
	{
		return SNew(STextBlock).Text(Text).ColorAndOpacity(Color)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", Size));
	};
	auto Rows = SNew(SVerticalBox);
	Rows->AddSlot().AutoHeight()[Label(Title, 20, Gold)];
	Rows->AddSlot().AutoHeight().Padding(0, 2, 0, 18)
		[Label(NSLOCTEXT("Minigames", "Results", "Minigame results"), 34, FLinearColor::White)];
	const TCHAR* Places[] = { TEXT("1st"), TEXT("2nd"), TEXT("3rd"), TEXT("4th") };
	for (const FMinigameStanding& Row : Standings)
	{
		const FString Place = Row.Place >= 1 && Row.Place <= 4 ? FString(Places[Row.Place - 1]) : FString::FromInt(Row.Place);
		FString Prize = FString::Printf(TEXT("%d tokens"), Row.Reward.Tickets);
		if (Row.Reward.JokerCards > 0)
			Prize += FString::Printf(TEXT(" + %d Joker card"), Row.Reward.JokerCards);
		const FLinearColor Ink = Row.Place == 1 ? Gold : FLinearColor::White;
		Rows->AddSlot().AutoHeight().Padding(0, 7)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth()[SNew(SBox).WidthOverride(65)[Label(FText::FromString(Place), 22, Ink)]]
			+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 16, 0)[Label(FText::FromString(Row.Name), 22, Ink)]
			+ SHorizontalBox::Slot().AutoWidth()[Label(FText::FromString(Prize), 20, Ink)]
		];
	}
	return SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor(.022f, .012f, .035f, .94f))
		.HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(24)
		[SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
			[SNew(SBox).WidthOverride(680)[Rows]]];
}

