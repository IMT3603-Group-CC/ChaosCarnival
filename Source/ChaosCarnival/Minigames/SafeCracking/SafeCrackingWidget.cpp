#include "SafeCrackingWidget.h"
#include "SafeCrackingPawn.h"
#include "SafeRaceManager.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/ProgressBar.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace SafeUI
{
	const FLinearColor Cream(.96f,.89f,.70f);
	const FLinearColor Ink(.022f,.045f,.055f,.96f);
	const FLinearColor Gold(.96f,.62f,.17f);
	FText CountdownText(ESafeRacePhase Phase, double SecondsUntilStart)
	{
		if (Phase == ESafeRacePhase::Countdown)
			return FText::AsNumber(FMath::Clamp(FMath::CeilToInt(SecondsUntilStart), 1, 3));
		if (Phase == ESafeRacePhase::Active && SecondsUntilStart > -0.8)
			return FText::FromString(TEXT("GO!"));
		return FText::GetEmpty();
	}
	/** Attaches a widget to the HUD canvas at the supplied design-space position and size. */
	void Place(UCanvasPanel* Canvas, UWidget* Widget, FVector2D Position, FVector2D Size)
	{
		auto* Slot = Canvas->AddChildToCanvas(Widget); Slot->SetPosition(Position); Slot->SetSize(Size);
	}
	/** Creates and places a HUD label with the shared typeface, shadow and requested bounds. */
	UTextBlock* Text(UWidgetTree* Tree, UCanvasPanel* Canvas, FString Content, int32 Size, FVector2D Position, FVector2D Bounds, FLinearColor Color = Cream)
	{
		auto* Text = Tree->ConstructWidget<UTextBlock>();
		Text->SetText(FText::FromString(Content)); Text->SetColorAndOpacity(Color);
		auto Font = Text->GetFont(); Font.Size = Size; Font.TypefaceFontName = TEXT("Bold"); Text->SetFont(Font);
		Text->SetShadowOffset(FVector2D(0,2)); Text->SetShadowColorAndOpacity(FLinearColor(0,0,0,.5f));
		Place(Canvas,Text,Position,Bounds); return Text;
	}
	/** Maps a competitor's replicated status to the short label displayed on their row. */
	FString Status(ESafeStatus Status)
	{
		switch(Status)
		{
		case ESafeStatus::Waiting: return TEXT("Not ready"); case ESafeStatus::Ready: return TEXT("Ready");
		case ESafeStatus::Cracking: return TEXT("Cracking"); case ESafeStatus::Failed: return TEXT("Timed out");
		case ESafeStatus::Disconnected: return TEXT("Forfeited"); case ESafeStatus::Winner: return TEXT("WINNER");
		default: return TEXT("Finished");
		}
	}
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSafeHudCountdownTest, "ChaosCarnival.SafeCracking.HudCountdown", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FSafeHudCountdownTest::RunTest(const FString& Parameters)
{
	for (int32 Count = 3; Count >= 1; --Count)
		TestTrue(TEXT("Countdown shows each second"), SafeUI::CountdownText(ESafeRacePhase::Countdown, Count).EqualTo(FText::AsNumber(Count)));
	TestEqual(TEXT("Race starts with GO!"), SafeUI::CountdownText(ESafeRacePhase::Active, 0).ToString(), FString(TEXT("GO!")));
	TestTrue(TEXT("GO! clears for gameplay"), SafeUI::CountdownText(ESafeRacePhase::Active, -0.8).IsEmpty());
	return true;
}
#endif

void USafeLeaderboardEntry::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>(); WidgetTree->RootWidget = Root;
	Background = WidgetTree->ConstructWidget<UBorder>();
	Background->SetBrush(FSlateRoundedBoxBrush(SafeUI::Ink,12.f));
	SafeUI::Place(Root,Background,{0,0},{410,116});
	Label = SafeUI::Text(WidgetTree,Root,TEXT("Waiting for player"),19,{18,12},{374,30});
	Detail = SafeUI::Text(WidgetTree,Root,TEXT("0/3   0%"),14,{18,49},{374,24});
	Bar = WidgetTree->ConstructWidget<UProgressBar>();
	FProgressBarStyle Style;
	Style.SetBackgroundImage(FSlateRoundedBoxBrush(FLinearColor(.12f,.17f,.18f),6.f));
	Style.SetFillImage(FSlateRoundedBoxBrush(FLinearColor::White,6.f));
	Bar->SetWidgetStyle(Style); Bar->SetBarFillStyle(EProgressBarFillStyle::Scale);
	SafeUI::Place(Root,Bar,{18,85},{374,12});
}

void USafeLeaderboardEntry::UpdateRow(const FSafeStanding& Row, bool Local, float Delta)
{
	if (!Label) return;
	const TCHAR* Ranks[] = {TEXT("1st"),TEXT("2nd"),TEXT("3rd"),TEXT("4th")};
	const FLinearColor Colors[] = {SafeUI::Gold,FLinearColor(.72f,.82f,.87f),FLinearColor(.74f,.43f,.24f),FLinearColor(.55f,.63f,.65f)};
	Label->SetText(FText::FromString(FString::Printf(TEXT("%s   %s%s"),Ranks[FMath::Clamp(Row.Rank-1,0,3)],*Row.Name.Left(20),Local?TEXT("  (YOU)"):TEXT(""))));
	Label->SetColorAndOpacity(Colors[FMath::Clamp(Row.Rank-1,0,3)]);
	Detail->SetText(FText::FromString(FString::Printf(TEXT("%d/3   %.1f%%   %s"),Row.Stage,Row.Stage*100.f/3.f,*SafeUI::Status(Row.Status))));
	Progress = FMath::FInterpTo(Progress,Row.Stage/3.f,Delta,6.f); Bar->SetPercent(Progress);
	Bar->SetFillColorAndOpacity(Local ? FLinearColor(.12f,.72f,.62f) : Colors[FMath::Clamp(Row.Rank-1,0,3)]);
	Background->SetBrushColor(Local ? FLinearColor(.11f,.23f,.24f) : FLinearColor::White);
}

int32 UCombinationDial::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool Enabled) const
{
	const FVector2D Center = Geometry.GetLocalSize()*.5f;
	const float Radius = FMath::Min(Center.X,Center.Y)-12;
	for (int32 Ring = 0; Ring < 3; ++Ring)
	{
		TArray<FVector2D> Points;
		for (int32 I = 0; I <= 100; ++I) { const float A = I*2*PI/100; Points.Add(Center+FVector2D(FMath::Sin(A),-FMath::Cos(A))*(Radius-Ring*12)); }
		FSlateDrawElement::MakeLines(Elements,Layer+1,Geometry.ToPaintGeometry(),Points,ESlateDrawEffect::None, Ring==0?SafeUI::Gold:SafeUI::Cream,true,Ring==1?3.f:1.f);
	}
	for (int32 I = 0; I < 100; ++I)
	{
		const float A = (I-Number)*2*PI/100;
		const FVector2D V(FMath::Sin(A),-FMath::Cos(A));
		TArray<FVector2D> Points = {Center+V*(Radius-30),Center+V*(Radius-(I%5?37:48))};
		FSlateDrawElement::MakeLines(Elements,Layer+2,Geometry.ToPaintGeometry(),Points,ESlateDrawEffect::None,SafeUI::Cream,true,I%5?1.f:3.f);
	}
	TArray<FVector2D> Pointer = {Center+FVector2D(-9,-Radius+16),Center+FVector2D(0,-Radius+30),Center+FVector2D(9,-Radius+16)};
	const bool InRange = Proximity == ESafeProximity::InRange;
	const float Width = InRange ? 8.f : (Proximity == ESafeProximity::Near ? 6.f : 4.f);
	FSlateDrawElement::MakeLines(Elements,Layer+3,Geometry.ToPaintGeometry(),Pointer,ESlateDrawEffect::None,InRange ? FLinearColor(.2f,1,.65f) : SafeUI::Gold,true,Width);
	return Layer+3;
}

void USafeCrackingWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(false);
	auto* Scale = WidgetTree->ConstructWidget<UScaleBox>(); WidgetTree->RootWidget = Scale; Scale->SetStretch(EStretch::ScaleToFit);
	auto* Size = WidgetTree->ConstructWidget<USizeBox>(); Size->SetWidthOverride(1600); Size->SetHeightOverride(900); Scale->AddChild(Size);
	auto* Root = WidgetTree->ConstructWidget<UCanvasPanel>(); Size->AddChild(Root);
	Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
	SafeUI::Place(Root,Canvas,{0,0},{1600,900});
	Canvas->SetVisibility(ESlateVisibility::Collapsed);
	Countdown = SafeUI::Text(WidgetTree,Root,TEXT(""),84,{0,0},{0,0},SafeUI::Gold);
	auto* CountdownSlot = CastChecked<UCanvasPanelSlot>(Countdown->Slot);
	CountdownSlot->SetAnchors(FAnchors(.5f,.5f));
	CountdownSlot->SetAlignment({.5f,.5f});
	CountdownSlot->SetAutoSize(true);
	/** Adds a background panel at the specified HUD canvas bounds. */
	auto Panel = [&](FVector2D Position, FVector2D Bounds)
	{
		auto* Backing = WidgetTree->ConstructWidget<UBorder>();
		Backing->SetBrush(FSlateRoundedBoxBrush(SafeUI::Ink,10.f));
		SafeUI::Place(Canvas,Backing,Position,Bounds);
	};
	Panel({685,23},{230,115});
	Panel({48,23},{395,50});
	Timer = SafeUI::Text(WidgetTree,Canvas,FString::Printf(TEXT("%04.1f"), SafeRules::Duration),52,{704,33},{230,75});
	SafeUI::Text(WidgetTree,Canvas,TEXT("SECONDS"),11,{727,108},{180,25});
	SafeUI::Text(WidgetTree,Canvas,TEXT("Current lead"),25,{1135,176},{410,40},SafeUI::Gold);
	LeaderboardNote = SafeUI::Text(WidgetTree,Canvas,TEXT("Ranks provisional until first lock"),12,{1137,215},{410,28});
	for (int32 I=0; I<SafeRules::MaxPlayers; ++I)
	{
		auto* Row = CreateWidget<USafeLeaderboardEntry>(GetOwningPlayer(),USafeLeaderboardEntry::StaticClass());
		SafeUI::Place(Canvas,Row,{1135.f,255.f+I*130},{410,116}); Rows.Add(Row);
		Row->SetVisibility(ESlateVisibility::Collapsed);
	}
	Stage = SafeUI::Text(WidgetTree,Canvas,TEXT(""),18,{66,32},{365,40});
	Prompt = SafeUI::Text(WidgetTree,Canvas,TEXT(""),21,{120,708},{990,50});
	Result = SafeUI::Text(WidgetTree,Canvas,TEXT(""),30,{440,146},{660,70},SafeUI::Gold); Result->SetAutoWrapText(true);
	SetVisibility(ESlateVisibility::HitTestInvisible);
}

void USafeCrackingWidget::NativeTick(const FGeometry& Geometry, float Delta)
{
	Super::NativeTick(Geometry,Delta);
	const auto* Pawn = OwnerPawn.Get(); const auto* Race = Pawn ? Pawn->Race.Get() : nullptr;
	if (!Race || !Timer) return;
	const FText StartCue = SafeUI::CountdownText(Race->Phase, Race->StartTime - Race->Now());
	Countdown->SetText(StartCue);
	const bool ShowHUD = Race->Phase >= ESafeRacePhase::Active && StartCue.IsEmpty();
	Canvas->SetVisibility(ShowHUD ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!ShowHUD) return;
	const FSafeStanding* Local = Race->Standings.IsValidIndex(Pawn->Slot)? &Race->Standings[Pawn->Slot] : nullptr;
	UpdateClock(*Race, Local);
	UpdateStage(Local);
	UpdatePrompt(*Race, *Pawn, Local);
	UpdateStandings(*Race, Pawn->Slot, Delta);
}

void USafeCrackingWidget::UpdateClock(const ASafeRaceManager& Race, const FSafeStanding* Local)
{
	const double Clock = Race.Phase >= ESafeRacePhase::Finished ? Race.FinishedTime : Race.Now();
	const double Left = Local && Race.Phase >= ESafeRacePhase::Active
		? FMath::Clamp(Local->Deadline - Clock, 0.0, SafeRules::Duration) : SafeRules::Duration;
	Timer->SetText(FText::FromString(FString::Printf(TEXT("%04.1f"),Left)));
	Timer->SetColorAndOpacity(Left<=10?FLinearColor(1,.24f,.15f):SafeUI::Cream);
}

void USafeCrackingWidget::UpdateStage(const FSafeStanding* Local)
{
	const int32 Completed = Local?Local->Stage:0;
	Stage->SetText(FText::FromString(FString::Printf(TEXT("LOCK %d / 3     %s"),FMath::Min(Completed+1,3),SafeRules::Direction(FMath::Min(Completed, 2)) < 0 ?TEXT("TURN LEFT"):TEXT("TURN RIGHT"))));
}

void USafeCrackingWidget::UpdatePrompt(const ASafeRaceManager& Race, const ASafeCrackingPawn& Pawn, const FSafeStanding* Local)
{
	FString Message;
	switch(Race.Phase)
	{
	case ESafeRacePhase::Active:
		if (Local && Local->Status == ESafeStatus::Failed) Message = TEXT("TIME UP. Watch the remaining players.");
		if (Pawn.FeedbackUntil>GetWorld()->GetTimeSeconds()) Message=Pawn.Feedback;
		break;
	case ESafeRacePhase::Finished:
		Message=TEXT("Final standings. Returning to play shortly.");
		Result->SetText(FText::FromString(Race.WinnerSlot==INDEX_NONE?TEXT("NO WINNER"):FString::Printf(TEXT("%s WINS!"),*Race.Standings[Race.WinnerSlot].Name)));
		break;
	default: break;
	}
	Prompt->SetText(FText::FromString(Message));
}

void USafeCrackingWidget::UpdateStandings(const ASafeRaceManager& Race, int32 LocalSlot, float Delta)
{
	const bool Verified = Race.Standings.ContainsByPredicate([](const FSafeStanding& Row) { return Row.Stage > 0; });
	LeaderboardNote->SetText(FText::FromString(Race.Phase >= ESafeRacePhase::Finished ? TEXT("Final standings") : (Verified ? TEXT("Ranked by verified locks") : TEXT("Ranks provisional until first lock"))));
	for (int32 I=0; I<Race.Standings.Num() && I<Rows.Num(); ++I)
	{
		Rows[I]->SetVisibility(ESlateVisibility::HitTestInvisible);
		const auto& Row = Race.Standings[I]; Rows[I]->UpdateRow(Row,I==LocalSlot,Delta);
		auto* RowSlot = Cast<UCanvasPanelSlot>(Rows[I]->Slot);
		const FVector2D Position=RowSlot->GetPosition();
		RowSlot->SetPosition({Position.X,FMath::FInterpTo(Position.Y,255.f+(Row.Rank-1)*130,Delta,8.f)});
	}
}
