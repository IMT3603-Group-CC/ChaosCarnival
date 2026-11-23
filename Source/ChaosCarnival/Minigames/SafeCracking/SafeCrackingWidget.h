#pragma once
#include "CoreMinimal.h"
#include "SafeRaceTypes.h"
#include "Blueprint/UserWidget.h"
#include "SafeCrackingWidget.generated.h"

class ASafeCrackingPawn;
class ASafeRaceManager;
class UTextBlock;
class UProgressBar;
class UBorder;
class UCanvasPanel;

UCLASS(Blueprintable)
class CHAOSCARNIVAL_API USafeLeaderboardEntry : public UUserWidget
{
	GENERATED_BODY()
public:
	/** Builds the name, status and progress display for one leaderboard entry. */
	virtual void NativeOnInitialized() override;
	/** Highlights the local competitor and interpolates progress toward their verified lock count. */
	void UpdateRow(const struct FSafeStanding& Row, bool Local, float Delta);
private:
	UPROPERTY() TObjectPtr<UTextBlock> Label;
	UPROPERTY() TObjectPtr<UTextBlock> Detail;
	UPROPERTY() TObjectPtr<UProgressBar> Bar;
	UPROPERTY() TObjectPtr<UBorder> Background;
	float Progress = 0;
};

UCLASS(Blueprintable)
class CHAOSCARNIVAL_API UCombinationDial : public UUserWidget
{
	GENERATED_BODY()
public:
	float Number = 0;
	ESafeProximity Proximity = ESafeProximity::Far;
	/** Draws the rotating dial and varies the pointer width with proximity to the current target. */
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool Enabled) const override;
};

UCLASS(Blueprintable)
class CHAOSCARNIVAL_API USafeCrackingWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	TWeakObjectPtr<ASafeCrackingPawn> OwnerPawn;
	/** Constructs the station HUD and its four reusable leaderboard rows. */
	virtual void NativeOnInitialized() override;
	/** Displays the local deadline and feedback, freezes the clock at race end and animates rows into rank order. */
	virtual void NativeTick(const FGeometry& Geometry, float Delta) override;
private:
	/** Displays the local deadline and freezes the clock at the recorded finish time. */
	void UpdateClock(const ASafeRaceManager& Race, const FSafeStanding* Local);
	/** Displays the predicted reading, proximity cue and required turn for the current lock. */
	void UpdateDialDisplay(const ASafeCrackingPawn& Pawn, const FSafeStanding* Local);
	/** Selects the phase prompt, transient lock feedback and final result. */
	void UpdatePrompt(const ASafeRaceManager& Race, const ASafeCrackingPawn& Pawn, const FSafeStanding* Local);
	/** Updates the ranking explanation and moves leaderboard rows toward their ranked positions. */
	void UpdateStandings(const ASafeRaceManager& Race, int32 LocalSlot, float Delta);
	UPROPERTY() TObjectPtr<UTextBlock> Timer;
	UPROPERTY() TObjectPtr<UTextBlock> Stage;
	UPROPERTY() TObjectPtr<UTextBlock> Number;
	UPROPERTY() TObjectPtr<UTextBlock> Prompt;
	UPROPERTY() TObjectPtr<UTextBlock> Result;
	UPROPERTY() TObjectPtr<UTextBlock> LeaderboardNote;
	UPROPERTY() TObjectPtr<UCombinationDial> Dial;
	UPROPERTY() TArray<TObjectPtr<USafeLeaderboardEntry>> Rows;
	UPROPERTY() TObjectPtr<UCanvasPanel> Canvas;
};
