#include "UI/TentCurtain/TentCurtainWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Styling/SlateBrush.h"

namespace
{
	// The carnival palette, the same colours as the player characters' materials.
	const FLinearColor CurtainCrimson(0.42f, 0.012f, 0.035f);
	const FLinearColor CurtainAgedIvory(0.81f, 0.71f, 0.52f);
	const FLinearColor CurtainTarnishedGold(0.69f, 0.35f, 0.065f);
	const FLinearColor MidnightPurple(0.13f, 0.023f, 0.25f);
	const FLinearColor SeamShadow(0.035f, 0.008f, 0.06f);

	constexpr int32 StripesPerFlap = 7;
	constexpr float SeamShadowWidth = 18.0f;
	constexpr float TrimWidth = 8.0f;
	constexpr float BandHeight = 46.0f;
	constexpr float RopeHeight = 8.0f;
	constexpr float ScallopHeight = 54.0f;
	constexpr int32 ScallopCount = 16;
	constexpr float ValanceHeight = BandHeight + RopeHeight + ScallopHeight;

	/** How narrow an open flap is bunched up, as a share of its closed width. */
	constexpr float GatheredWidth = 0.25f;

	/** How far an open flap is pushed past the screen edge, as a share of its closed width. */
	constexpr float OpenSlide = 0.3f;

	/** Rounded box with an outline, for the scallops and the sign. Corners: top left, top right, bottom right, bottom left. */
	FSlateBrush MakeRoundedBrush(const FLinearColor& Fill, const FVector4& Corners, const FLinearColor& Outline, float OutlineWidth)
	{
		FSlateBrush Brush;
		Brush.DrawAs = ESlateBrushDrawType::RoundedBox;
		Brush.TintColor = FSlateColor(Fill);
		Brush.OutlineSettings = FSlateBrushOutlineSettings(Corners, FSlateColor(Outline), OutlineWidth);
		Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
		return Brush;
	}

	/** Overshoots a little and settles, so the sign pops in. */
	float EaseOutBack(float Alpha)
	{
		constexpr float Overshoot = 1.70158f;
		const float T = Alpha - 1.0f;
		return 1.0f + (Overshoot + 1.0f) * T * T * T + Overshoot * T * T;
	}
}

void UTentCurtainWidget::SetClosed(bool bInClosed, float Duration)
{
	TargetCover = bInClosed ? 1.0f : 0.0f;
	if (Duration <= 0.0f)
	{
		Cover = TargetCover;
	}
	else
	{
		CoverSpeed = 1.0f / Duration;
	}
	ApplyCover();
}

void UTentCurtainWidget::SetTitle(const FText& InTitle)
{
	if (TitleText)
	{
		TitleText->SetText(InTitle);
	}
	ApplyCover();
}

/**
 * Builds the curtain: two flaps filling the screen halves, the valance across the top and the sign in the middle.
 */
void UTentCurtainWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass());
	WidgetTree->RootWidget = Canvas;

	LeftFlap = BuildFlap(true);
	UCanvasPanelSlot* LeftSlot = Canvas->AddChildToCanvas(LeftFlap);
	LeftSlot->SetAnchors(FAnchors(0.0f, 0.0f, 0.5f, 1.0f));
	LeftSlot->SetOffsets(FMargin(0.0f));
	// Bunches up toward the left edge of the screen.
	LeftFlap->SetRenderTransformPivot(FVector2D(0.0f, 0.5f));

	RightFlap = BuildFlap(false);
	UCanvasPanelSlot* RightSlot = Canvas->AddChildToCanvas(RightFlap);
	RightSlot->SetAnchors(FAnchors(0.5f, 0.0f, 1.0f, 1.0f));
	RightSlot->SetOffsets(FMargin(0.0f));
	RightFlap->SetRenderTransformPivot(FVector2D(1.0f, 0.5f));

	Valance = BuildValance();
	UCanvasPanelSlot* ValanceSlot = Canvas->AddChildToCanvas(Valance);
	// Stretched across the top; with a stretched width, the bottom offset is the height.
	ValanceSlot->SetAnchors(FAnchors(0.0f, 0.0f, 1.0f, 0.0f));
	ValanceSlot->SetOffsets(FMargin(0.0f, 0.0f, 0.0f, ValanceHeight));

	Sign = BuildSign();
	UCanvasPanelSlot* SignSlot = Canvas->AddChildToCanvas(Sign);
	SignSlot->SetAnchors(FAnchors(0.5f, 0.5f));
	SignSlot->SetAlignment(FVector2D(0.5f, 0.5f));
	SignSlot->SetAutoSize(true);
	Sign->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));

	ApplyCover();
}

UWidget* UTentCurtainWidget::BuildFlap(bool bLeft)
{
	UHorizontalBox* Flap = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());

	auto AddFixed = [this, Flap](const FLinearColor& Color, float Width)
	{
		USizeBox* Box = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Box->SetWidthOverride(Width);
		UBorder* Fill = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Fill->SetBrushColor(Color);
		Box->SetContent(Fill);
		Flap->AddChildToHorizontalBox(Box)->SetVerticalAlignment(VAlign_Fill);
	};
	auto AddStripes = [this, Flap]()
	{
		for (int32 Stripe = 0; Stripe < StripesPerFlap; ++Stripe)
		{
			UBorder* StripeFill = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
			StripeFill->SetBrushColor(Stripe % 2 == 0 ? CurtainCrimson : CurtainAgedIvory);
			UHorizontalBoxSlot* StripeSlot = Flap->AddChildToHorizontalBox(StripeFill);
			StripeSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			StripeSlot->SetVerticalAlignment(VAlign_Fill);
		}
	};

	// Stripes from the outer screen edge, then the shadow and gold trim where the two flaps meet.
	if (bLeft)
	{
		AddStripes();
		AddFixed(SeamShadow, SeamShadowWidth);
		AddFixed(CurtainTarnishedGold, TrimWidth);
	}
	else
	{
		AddFixed(CurtainTarnishedGold, TrimWidth);
		AddFixed(SeamShadow, SeamShadowWidth);
		AddStripes();
	}
	return Flap;
}

UWidget* UTentCurtainWidget::BuildValance()
{
	UVerticalBox* Box = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());

	auto AddBand = [this, Box](const FLinearColor& Color, float Height)
	{
		USizeBox* Size = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
		Size->SetHeightOverride(Height);
		UBorder* Fill = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Fill->SetBrushColor(Color);
		Size->SetContent(Fill);
		Box->AddChildToVerticalBox(Size)->SetHorizontalAlignment(HAlign_Fill);
	};
	AddBand(CurtainCrimson, BandHeight);
	AddBand(CurtainTarnishedGold, RopeHeight);

	// Scallops: rounded at the bottom, alternating colours, each trimmed in gold.
	USizeBox* ScallopSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	ScallopSize->SetHeightOverride(ScallopHeight);
	UHorizontalBox* Scallops = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	ScallopSize->SetContent(Scallops);
	const float Radius = ScallopHeight * 0.5f;
	for (int32 Index = 0; Index < ScallopCount; ++Index)
	{
		UBorder* Scallop = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
		Scallop->SetBrush(MakeRoundedBrush(Index % 2 == 0 ? CurtainCrimson : CurtainAgedIvory,
			FVector4(0.0f, 0.0f, Radius, Radius), CurtainTarnishedGold, 3.0f));
		UHorizontalBoxSlot* ScallopSlot = Scallops->AddChildToHorizontalBox(Scallop);
		ScallopSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		ScallopSlot->SetVerticalAlignment(VAlign_Fill);
	}
	Box->AddChildToVerticalBox(ScallopSize)->SetHorizontalAlignment(HAlign_Fill);
	return Box;
}

UWidget* UTentCurtainWidget::BuildSign()
{
	UBorder* Frame = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass());
	Frame->SetBrush(MakeRoundedBrush(MidnightPurple, FVector4(28.0f, 28.0f, 28.0f, 28.0f), CurtainTarnishedGold, 6.0f));
	Frame->SetPadding(FMargin(56.0f, 28.0f, 56.0f, 32.0f));
	Frame->SetHorizontalAlignment(HAlign_Center);
	Frame->SetVerticalAlignment(VAlign_Center);

	TitleText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	FSlateFontInfo Font = TitleText->GetFont();
	Font.Size = 60;
	Font.TypefaceFontName = TEXT("Bold");
	TitleText->SetFont(Font);
	TitleText->SetColorAndOpacity(FSlateColor(CurtainAgedIvory));
	TitleText->SetShadowOffset(FVector2D(3.0f, 3.0f));
	TitleText->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.6f));
	TitleText->SetJustification(ETextJustify::Center);
	Frame->SetContent(TitleText);
	return Frame;
}

void UTentCurtainWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	FlapWidth = FMath::Max(1.0f, static_cast<float>(MyGeometry.GetLocalSize().X) * 0.5f);
	if (Cover != TargetCover)
	{
		Cover = FMath::FInterpConstantTo(Cover, TargetCover, InDeltaTime, CoverSpeed);
	}
	ApplyCover();
}

/**
 * Closed: the flaps fill the screen under the valance, with the sign on top.
 * Opening: the sign goes first, the flaps bunch up toward the screen edges and slide off, and the valance lifts last.
 * Closing runs the same in reverse.
 */
void UTentCurtainWidget::ApplyCover()
{
	// Collapsed while open, so it neither draws nor blocks clicks. While it covers the screen, it blocks clicks.
	SetVisibility(Cover <= 0.0f && TargetCover <= 0.0f ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	if (!LeftFlap || !RightFlap || !Valance || !Sign || !TitleText)
	{
		return;
	}

	const float Eased = FMath::InterpEaseInOut(0.0f, 1.0f, Cover, 2.0f);

	const float Gather = FMath::Lerp(GatheredWidth, 1.0f, Eased);
	const float Slide = (1.0f - Eased) * FlapWidth * OpenSlide;
	LeftFlap->SetRenderScale(FVector2D(Gather, 1.0f));
	LeftFlap->SetRenderTranslation(FVector2D(-Slide, 0.0f));
	RightFlap->SetRenderScale(FVector2D(Gather, 1.0f));
	RightFlap->SetRenderTranslation(FVector2D(Slide, 0.0f));

	// Fully down for the closed half of the movement, so it drops in first and lifts away last.
	const float Drop = FMath::Clamp(Eased * 2.0f, 0.0f, 1.0f);
	Valance->SetRenderTranslation(FVector2D(0.0f, -(1.0f - Drop) * (ValanceHeight + 10.0f)));

	// Pops in once the flaps have met, and leaves before they part.
	const float SignIn = FMath::Clamp((Eased - 0.8f) / 0.2f, 0.0f, 1.0f);
	const bool bShowSign = SignIn > 0.0f && !TitleText->GetText().IsEmpty();
	Sign->SetVisibility(bShowSign ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	Sign->SetRenderScale(FVector2D(EaseOutBack(SignIn)));
	Sign->SetRenderOpacity(SignIn);
}
