#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Engine/Engine.h"
#include "Engine/UserInterfaceSettings.h"
#include "Engine/World.h"
#include "Layout/ArrangedChildren.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Widgets/SWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMainMenuLayoutTest,
	"ChaosCarnival.MainMenu.ButtonsOnScreen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace MainMenuLayoutTest
{
	/** Lays out a widget and all its visible children, recording where each one ends up. */
	void Arrange(const TSharedRef<SWidget>& Widget, const FGeometry& Geometry, TMap<const SWidget*, FSlateRect>& OutRects)
	{
		OutRects.Add(&Widget.Get(), Geometry.GetLayoutBoundingRect());
		FArrangedChildren Children(EVisibility::Visible);
		Widget->ArrangeChildren(Geometry, Children);
		for (int32 Index = 0; Index < Children.Num(); ++Index)
		{
			Arrange(Children[Index].Widget, Children[Index].Geometry, OutRects);
		}
	}

	UWorld* FindAnyWorld()
	{
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.World())
			{
				return Context.World();
			}
		}
		return nullptr;
	}
}

/**
 * Lays out the main menu at common window sizes, scaled the way the game viewport scales UI,
 * and checks every button stays fully on screen. Issue #318: at 16:10 and MacBook aspect ratios
 * the buttons were pushed off the left edge.
 */
bool FMainMenuLayoutTest::RunTest(const FString& Parameters)
{
	const TSubclassOf<UUserWidget> MenuClass = GetDefault<UChaosCarnivalSettings>()->MainMenuWidgetClass.LoadSynchronous();
	UWorld* World = MainMenuLayoutTest::FindAnyWorld();
	if (!TestNotNull(TEXT("Main menu widget class loads"), MenuClass.Get()) || !TestNotNull(TEXT("A world to create the menu in"), World))
	{
		return false;
	}

	// The menu's Construct sets UI-only input on the owning player, and there is none in this test.
	AddExpectedError(TEXT("SetInputMode_UIOnly expects a valid player controller"), EAutomationExpectedErrorFlags::Contains, 0);
	UUserWidget* Menu = CreateWidget<UUserWidget>(World, MenuClass);
	if (!TestNotNull(TEXT("Main menu widget is created"), Menu))
	{
		return false;
	}
	const TSharedRef<SWidget> MenuWidget = Menu->TakeWidget();
	MenuWidget->SlatePrepass(1.f);

	TArray<UButton*> Buttons;
	Menu->WidgetTree->ForEachWidget([&Buttons](UWidget* Widget)
	{
		if (UButton* Button = Cast<UButton>(Widget); Button && Button->IsVisible())
		{
			Buttons.Add(Button);
		}
	});
	TestTrue(TEXT("Main menu has buttons"), Buttons.Num() > 0);

	// Window sizes in pixels: 16:9, 16:10, MacBook Air/Pro screens, 4:3 and ultrawide.
	const FIntPoint WindowSizes[] = {
		{1920, 1080}, {1280, 720}, {1600, 900}, {1920, 1200}, {1440, 900},
		{1512, 982}, {1470, 956}, {2560, 1664}, {1024, 768}, {2560, 1080},
	};
	constexpr float Tolerance = 0.5f;

	for (const FIntPoint& WindowSize : WindowSizes)
	{
		// The game viewport divides its pixel size by this scale to get the size widgets are laid out in.
		const float Scale = GetDefault<UUserInterfaceSettings>()->GetDPIScaleBasedOnSize(WindowSize);
		const FVector2D ScreenSize = FVector2D(WindowSize) / Scale;

		TMap<const SWidget*, FSlateRect> Rects;
		MainMenuLayoutTest::Arrange(MenuWidget, FGeometry::MakeRoot(ScreenSize, FSlateLayoutTransform()), Rects);

		for (const UButton* Button : Buttons)
		{
			const TSharedPtr<SWidget> ButtonWidget = Button->GetCachedWidget();
			const FSlateRect* Rect = ButtonWidget ? Rects.Find(ButtonWidget.Get()) : nullptr;
			if (!Rect)
			{
				AddError(FString::Printf(TEXT("%s was not laid out at %dx%d"), *Button->GetName(), WindowSize.X, WindowSize.Y));
				continue;
			}
			const bool bOnScreen = Rect->Left >= -Tolerance && Rect->Top >= -Tolerance
				&& Rect->Right <= ScreenSize.X + Tolerance && Rect->Bottom <= ScreenSize.Y + Tolerance;
			TestTrue(FString::Printf(TEXT("%s is on screen at %dx%d (button %.0f,%.0f to %.0f,%.0f; screen %.0fx%.0f)"),
				*Button->GetName(), WindowSize.X, WindowSize.Y, Rect->Left, Rect->Top, Rect->Right, Rect->Bottom,
				ScreenSize.X, ScreenSize.Y), bOnScreen);
		}
	}

	Menu->MarkAsGarbage();
	return true;
}

#endif
