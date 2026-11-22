#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SafeCrackingWidget.generated.h"

class ASafeCrackingPawn;
class UTextBlock;
class UProgressBar;
class UBorder;
class UCanvasPanel;

UCLASS(Blueprintable)
class CHAOSCARNIVAL_API USafeLeaderboardEntry : public UUserWidget
{
	GENERATED_BODY()
public:
	virtual void NativeOnInitialized() override;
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
	bool Near = false;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling, FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool Enabled) const override;
};

UCLASS(Blueprintable)
class CHAOSCARNIVAL_API USafeCrackingWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	TWeakObjectPtr<ASafeCrackingPawn> OwnerPawn;
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& Geometry, float Delta) override;
private:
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
