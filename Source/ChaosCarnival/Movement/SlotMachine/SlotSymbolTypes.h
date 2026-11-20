#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SlotSymbolTypes.generated.h"

UENUM(BlueprintType)
enum class ESlotSymbol : uint8
{
	None UMETA(Hidden),
	Apple,
	Lemon,
	Strawberry,
	Grape,
	Watermelon,
	Clover,
	Seven
};

/** A bonus for landing the same symbol on several reels in one spin. */
UENUM(BlueprintType)
enum class ESlotJackpot : uint8
{
	None,
	/** Exactly three reels show the same symbol: the player picks any move in the jackpot range (1-10). */
	ThreeOfAKind UMETA(DisplayName="Three of a Kind"),
	/** Four reels show the same symbol: the player gets Joker Cards. */
	FourOfAKind UMETA(DisplayName="Four of a Kind")
};

USTRUCT(BlueprintType)
struct FSlotSymbolInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Slot")
	ESlotSymbol Symbol = ESlotSymbol::None;

	UPROPERTY(BlueprintReadOnly, Category = "Slot")
	int32 StepValue = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Slot")
	float Weight = 0.f;

	FSlotSymbolInfo() = default;
	FSlotSymbolInfo(ESlotSymbol InSymbol, int32 InStepValue, float InWeight)
		: Symbol(InSymbol), StepValue(InStepValue), Weight(InWeight) {}
};

UCLASS()
class CHAOSCARNIVAL_API USlotSymbolLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** The symbol table with step values and weights (defined in the .cpp). */
	static const TArray<FSlotSymbolInfo>& GetSymbolTable();

	/** How many tiles a symbol is worth (0 for None). */
	UFUNCTION(BlueprintPure, Category = "Slot")
	static int32 GetStepValue(ESlotSymbol Symbol);

	/** How likely a symbol is to land, relative to the others (0 for None). */
	UFUNCTION(BlueprintPure, Category = "Slot")
	static float GetWeight(ESlotSymbol Symbol);

	/** The jackpot a spin earns: four or more equal symbols beat three. None symbols never count as a match. */
	UFUNCTION(BlueprintPure, Category = "Slot")
	static ESlotJackpot GetJackpot(const TArray<ESlotSymbol>& Symbols);
};