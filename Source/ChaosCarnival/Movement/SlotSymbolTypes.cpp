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

ESlotSymbol USlotSymbolLibrary::RollSymbol(const FRandomStream& Stream)
{
    const TArray<FSlotSymbolInfo>& Table = GetSymbolTable();

    float Total = 0.f;
    for (const FSlotSymbolInfo& Info : Table)
    {
        Total += Info.Weight;
    }
    if (Total <= 0.f)
    {
        return ESlotSymbol::None;
    }

    float Roll = Stream.FRandRange(0.f, Total);
    for (const FSlotSymbolInfo& Info : Table)
    {
        if (Roll < Info.Weight)
        {
            return Info.Symbol;
        }
        Roll -= Info.Weight;
    }
    return Table.Last().Symbol; // float rounding fallback
}

TArray<ESlotSymbol> USlotSymbolLibrary::Spin(const FRandomStream& Stream, int32 NumReels)
{
    TArray<ESlotSymbol> Result;
    Result.Reserve(NumReels);
    for (int32 i = 0; i < NumReels; ++i)
    {
        Result.Add(RollSymbol(Stream));
    }
    return Result;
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