#include "TurnSystem/SlotChoiceTypes.h"

TArray<FSlotChoiceOption> FSlotChoiceOptions::MakeOptions(const TArray<ESlotSymbol>& Symbols, const TArray<int32>& Values)
{
	TArray<FSlotChoiceOption> Options;
	Options.Reserve(Symbols.Num());
	for (int32 ReelIndex = 0; ReelIndex < Symbols.Num(); ++ReelIndex)
	{
		FSlotChoiceOption& Option = Options.AddDefaulted_GetRef();
		Option.ReelIndex = ReelIndex;
		Option.Symbol = Symbols[ReelIndex];
		Option.SymbolName = GetSymbolName(Option.Symbol);
		Option.Value = Values.IsValidIndex(ReelIndex) ? Values[ReelIndex] : USlotSymbolLibrary::GetStepValue(Option.Symbol);
	}
	return Options;
}

TArray<FSlotChoiceOption> FSlotChoiceOptions::MakeJackpotOptions(const TArray<int32>& Moves)
{
	TArray<FSlotChoiceOption> Options;
	Options.Reserve(Moves.Num());
	for (int32 Index = 0; Index < Moves.Num(); ++Index)
	{
		FSlotChoiceOption& Option = Options.AddDefaulted_GetRef();
		Option.ReelIndex = Index;
		Option.Value = Moves[Index];
		Option.bJackpot = true;
	}
	return Options;
}

FSlotChoiceOption FSlotChoiceOptions::MakeSpinAgainOption()
{
	FSlotChoiceOption Option;
	Option.ReelIndex = SpinAgainIndex;
	Option.SymbolName = NSLOCTEXT("SlotChoice", "SpinAgain", "again");
	Option.bSpinAgain = true;
	return Option;
}

FText FSlotChoiceOptions::GetSymbolName(ESlotSymbol Symbol)
{
	return UEnum::GetDisplayValueAsText(Symbol);
}
