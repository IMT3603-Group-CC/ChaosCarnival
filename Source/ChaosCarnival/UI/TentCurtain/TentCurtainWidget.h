#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TentCurtainWidget.generated.h"

class UTextBlock;
class UWidget;

/**
 * Full-screen circus tent curtain, used to hide the jump between the board and a minigame.
 *
 * Two striped tent flaps close from the sides under a scalloped valance, with an optional sign in the middle for the
 * minigame's name. When it opens, the flaps bunch up toward the sides like pulled-back canvas and the valance lifts last.
 * Built in code, so it needs no widget asset. UTentCurtainComponent shows it on every player's screen.
 */
UCLASS()
class CHAOSCARNIVAL_API UTentCurtainWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * Closes or opens the curtain.
	 * @param bInClosed True to close it, false to open it.
	 * @param Duration Seconds the movement takes. 0 puts the curtain there straight away.
	 */
	void SetClosed(bool bInClosed, float Duration);

	/**
	 * Sets the text on the sign. The sign only shows while the curtain is closed and the text is not empty.
	 * @param InTitle The text, e.g. the minigame's name.
	 */
	void SetTitle(const FText& InTitle);

	/** @return How far the curtain is closed: 0 open, 1 closed. */
	float GetCoverAmount() const { return Cover; }

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	/** Builds one tent flap: canvas stripes with a gold trim and a shadow along the edge where the flaps meet. */
	UWidget* BuildFlap(bool bLeft);

	/** Builds the valance: a band across the top with a row of scallops hanging from it. */
	UWidget* BuildValance();

	/** Builds the sign that holds the title. */
	UWidget* BuildSign();

	/** Moves the flaps, valance and sign to match Cover, and hides the widget when the curtain is open. */
	void ApplyCover();

	/** How far the curtain is closed now: 0 open, 1 closed. */
	float Cover = 0.0f;

	/** Where the curtain is moving to: 0 open, 1 closed. */
	float TargetCover = 0.0f;

	/** How much Cover changes per second while moving. */
	float CoverSpeed = 1.0f;

	/** Half the screen width, the width of one flap. Updated every tick. */
	float FlapWidth = 960.0f;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> LeftFlap;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> RightFlap;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> Valance;

	UPROPERTY(Transient)
	TObjectPtr<UWidget> Sign;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TitleText;
};
