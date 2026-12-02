#include "UI/ResultWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Engine/Texture2D.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"

void UResultWidget::SetStandings(const TArray<FMinigameStanding>& Standings)
{
	UBorder* Panel = WidgetTree->ConstructWidget<UBorder>();
	WidgetTree->RootWidget = Panel;
	Panel->SetBrushColor(FLinearColor(0.045f, 0.016f, 0.038f, 0.97f));
	Panel->SetPadding(FMargin(36.f, 20.f));
	Panel->SetHorizontalAlignment(HAlign_Center);
	Panel->SetVerticalAlignment(VAlign_Center);
	UVerticalBox* List = WidgetTree->ConstructWidget<UVerticalBox>();
	Panel->SetContent(List);

	auto MakeLabel = [&](const FText& Text, int32 Size, const FLinearColor& Color)
	{
		UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
		Label->SetText(Text);
		auto Font = Label->GetFont();
		Font.Size = Size;
		Label->SetFont(Font);
		Label->SetColorAndOpacity(FSlateColor(Color));
		return Label;
	};
	List->AddChildToVerticalBox(MakeLabel(NSLOCTEXT("Minigame", "Standings", "Minigame results"), 28, FLinearColor(1.f, 0.72f, 0.24f)));

	auto* Ticket = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/HUD/Texture/T_HUD_Ticket.T_HUD_Ticket"));
	auto* Joker = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/HUD/Texture/T_HUD_Joker.T_HUD_Joker"));
	auto* AvatarSlot = LoadObject<UTexture2D>(nullptr, TEXT("/Game/UI/HUD/Texture/T_HUD_AvatarSlot.T_HUD_AvatarSlot"));
	for (const FMinigameStanding& Standing : Standings)
	{
		auto* Row = WidgetTree->ConstructWidget<UHorizontalBox>();
		List->AddChildToVerticalBox(Row);
		auto AddCell = [Row](UWidget* Cell)
		{
			auto* CellSlot = Row->AddChildToHorizontalBox(Cell);
			CellSlot->SetVerticalAlignment(VAlign_Center);
			CellSlot->SetPadding(FMargin(0.f, 4.f, 8.f, 4.f));
		};
		auto AddIcon = [&](UTexture2D* Texture, float Size)
		{
			if (!Texture) return;
			auto* Icon = WidgetTree->ConstructWidget<UImage>();
			Icon->SetBrushFromTexture(Texture);
			Icon->SetDesiredSizeOverride(FVector2D(Size));
			AddCell(Icon);
		};
		auto AddText = [&](const FString& Text)
		{
			AddCell(MakeLabel(FText::FromString(Text), 21, FLinearColor::White));
		};

		const auto* Character = UChaosCarnivalSettings::GetPlayerCharacter(Standing.CharacterIndex);
		auto* Portrait = Character ? Character->Portrait.LoadSynchronous() : nullptr;
		AddText(FString::Printf(TEXT("%d."), Standing.Placement));
		AddIcon(Portrait ? Portrait : AvatarSlot, 48.f);
		AddText(Standing.PlayerName);
		AddIcon(Ticket, 28.f);
		AddText(FString::Printf(TEXT("%d %s"), Standing.Reward.Tickets,
			Standing.Reward.Tickets == 1 ? TEXT("ticket") : TEXT("tickets")));
		if (Standing.Reward.JokerCards > 0)
		{
			AddIcon(Joker, 28.f);
			AddText(FString::Printf(TEXT("%d %s"), Standing.Reward.JokerCards,
				Standing.Reward.JokerCards == 1 ? TEXT("Joker Card") : TEXT("Joker Cards")));
		}
	}
	SetVisibility(ESlateVisibility::HitTestInvisible);
}
