#pragma once

#include "CoreMinimal.h"
#include "UI/Panels/HudPanelWidget.h"
#include "CarouselHudWidget.generated.h"

class ACarouselCharacter;
class ACarouselPlatform;
class AShrinkingCarouselMinigame;
class UProgressBar;
class UTextBlock;

/**
 * The Shrinking Carousel HUD on a player's own screen: the countdown, how many players are left, the time left,
 * when the next ring falls, the shove cooldown, and "You're out!" or the winner.
 *
 * The carousel character creates it while its player controls it, and removes it when they leave the minigame.
 * Make a Widget Blueprint child (WBP_CarouselHud) and add widgets with the names below.
 * Everything is read every frame, so the HUD never needs to be told about changes.
 */
UCLASS(Abstract)
class CHAOSCARNIVAL_API UCarouselHudWidget : public UHudPanelWidget
{
	GENERATED_BODY()

public:
	/**
	 * Connects the HUD to the character it shows. Call right after creating it.
	 *
	 * @param InCharacter The carousel character of the player whose screen this is
	 */
	void SetCharacter(ACarouselCharacter* InCharacter);

protected:
	/** Always shown, and never takes the mouse: left-click is a shove. */
	virtual void NativeOnInitialized() override;

	/** Updates every text from the character, the minigame and the carousel. */
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

	/** The big "3, 2, 1, GO!" in the middle. Hidden the rest of the time. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> CountdownText;

	/** "Players left: 3" */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> PlayersLeftText;

	/** "Shove ready!" or "Shove in 0.8". Hidden once the player is out. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> ShoveText;

	/** "You're out!" once the player has fallen off. */
	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UTextBlock> OutText;

	/** Optional: "Time left: 0:42" */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> TimeText;

	/** Optional: "Next ring falls in 5" */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RingText;

	/** Optional: how the round ended: "Player 1 wins!", "You win!", "Time's up!" or "Round over!" */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> WinnerText;

	/** Optional: fills up while the shove cools down, full when it is ready. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> ShoveBar;

	/** How long "GO!" stays on screen after the countdown. */
	UPROPERTY(EditDefaultsOnly, Category = "Carousel HUD", meta = (ClampMin = "0", Units = "s"))
	float GoShowTime = 1.f;

private:
	/** "3, 2, 1, GO!" */
	void UpdateCountdown();

	/** Players left, time left and the next ring. */
	void UpdateStatus();

	/** The shove text and bar. */
	void UpdateShove();

	/** "You're out!" and the winner. */
	void UpdateEnd();

	/** Gets how many players are still on the carousel. */
	int32 CountPlayersStanding() const;

	/**
	 * Shows a text, or hides it when the new text is empty.
	 *
	 * @param TextBlock The text to change. Does nothing if it is not in the Widget Blueprint.
	 * @param NewText What to show
	 */
	static void SetTextShown(UTextBlock* TextBlock, const FText& NewText);

	TWeakObjectPtr<ACarouselCharacter> Character;
	TWeakObjectPtr<AShrinkingCarouselMinigame> Minigame;
	TWeakObjectPtr<ACarouselPlatform> Carousel;
};
