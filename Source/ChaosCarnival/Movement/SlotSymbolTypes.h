#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SlotSymbolTypes.generated.h"

UENUM(BlueprintType)
enum class ESlotSymbol : uint8
{
	None UMETA(Hidden),
	Apple, Lemon, Strawberry, Grape, Watermelon, Clover, Seven
};

USTRUCT(BlueprintType)
struct FSlotSymbolInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) ESlotSymbol Symbol = ESlotSymbol::None;
	UPROPERTY(BlueprintReadOnly) int32 StepValue = 0;
	UPROPERTY(BlueprintReadOnly) float Weight = 0.f;

	FSlotSymbolInfo() = default;
	FSlotSymbolInfo(ESlotSymbol InSymbol, int32 InStepValue, float InWeight)
		: Symbol(InSymbol), StepValue(InStepValue), Weight(InWeight) {}
};

UCLASS()
class CHAOSCARNIVAL_API USlotSymbolLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// The symbol table with values and weights (defined in the .cpp)
	static const TArray<FSlotSymbolInfo>& GetSymbolTable();

	// Picks one symbol using the weights
	UFUNCTION(BlueprintCallable, Category = "Slot")
	static ESlotSymbol RollSymbol(const FRandomStream& Stream);

	// Spins all reels at once (default 4)
	UFUNCTION(BlueprintCallable, Category = "Slot")
	static TArray<ESlotSymbol> Spin(const FRandomStream& Stream, int32 NumReels = 4);

	// How many steps a symbol is worth (0 for None)
	UFUNCTION(BlueprintPure, Category = "Slot")
	static int32 GetStepValue(ESlotSymbol Symbol);
};