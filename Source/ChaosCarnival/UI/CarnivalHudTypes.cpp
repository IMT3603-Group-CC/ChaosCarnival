#include "CarnivalHudTypes.h"


bool FCarnivalHudPlayerData::operator==(const FCarnivalHudPlayerData& Other) const
{
	return PlayerId == Other.PlayerId
		&& CharacterIndex == Other.CharacterIndex
		&& Health == Other.Health
		&& MaxHealth == Other.MaxHealth
		&& Tickets == Other.Tickets
		&& Jokers == Other.Jokers
		&& bDead == Other.bDead
		&& bEliminated == Other.bEliminated
		&& bActiveTurn == Other.bActiveTurn
		&& bSkipped == Other.bSkipped
		&& bIsLocal == Other.bIsLocal
		&& PlayerName.Equals(Other.PlayerName, ESearchCase::CaseSensitive)
		&& Initials.Equals(Other.Initials, ESearchCase::CaseSensitive);
}

FString FCarnivalHudPlayerData::MakeInitials(const FString& Name)
{
	TArray<FString> Words;
	Name.ParseIntoArrayWS(Words);

	FString Result;
	for (const FString& Word : Words)
	{
		if (Result.Len() >= 2) break;
		Result.AppendChar(Word[0]);
	}

	return Result.IsEmpty() ? FString(TEXT("?")) : Result.ToUpper();
}
