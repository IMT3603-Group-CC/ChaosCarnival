#include "SlotSymbolTypes.h"

const TArray<FSlotSymbolInfo>& USlotSymbolLibrary::GetSymbolTable()
{
    // Tune odds here. Chance per reel = Weight / total weight (currently 40).
    static const TArray<FSlotSymbolInfo> Table = {
        { ESlotSymbol::Apple,      1, 10.f },
        { ESlotSymbol::Lemon,      2,  9.f },
        { ESlotSymbol::Strawberry, 3,  8.f },
        { ESlotSymbol::Grape,      4,  6.f },
        { ESlotSymbol::Watermelon, 5,  4.f },
        { ESlotSymbol::Clover,     6,  2.f },
        { ESlotSymbol::Seven,      7,  1.f },
    };
    return Table;
}

int32 USlotSymbolLibrary::GetStepValue(ESlotSymbol Symbol)
{
    for (const FSlotSymbolInfo& Info : GetSymbolTable())
    {
        if (Info.Symbol == Symbol)
        {
            return Info.StepValue;
        }
    }
    return 0;
}

float USlotSymbolLibrary::GetWeight(ESlotSymbol Symbol)
{
    for (const FSlotSymbolInfo& Info : GetSymbolTable())
    {
        if (Info.Symbol == Symbol)
        {
            return Info.Weight;
        }
    }
    return 0.f;
}

ESlotJackpot USlotSymbolLibrary::GetJackpot(const TArray<ESlotSymbol>& Symbols)
{
    TMap<ESlotSymbol, int32> Counts;
    int32 MostEqual = 0;
    for (ESlotSymbol Symbol : Symbols)
    {
        if (Symbol != ESlotSymbol::None)
        {
            MostEqual = FMath::Max(MostEqual, ++Counts.FindOrAdd(Symbol));
        }
    }

    if (MostEqual >= 4)
    {
        return ESlotJackpot::FourOfAKind;
    }
    return MostEqual == 3 ? ESlotJackpot::ThreeOfAKind : ESlotJackpot::None;
}
