#include "RockPaperScissorsMinigame.h"

#include "Minigames/RockPaperScissors/SRockPaperScissorsScreen.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "RockPaperScissorsMinigame"

namespace
{
	FString ChoiceName(ERockPaperScissorsChoice Choice)
	{
		return UEnum::GetDisplayValueAsText(Choice).ToString();
	}

	FString PlayerName(const AChaosCarnivalPlayerState* Player)
	{
		return Player ? Player->GetPlayerName() : TEXT("Unknown");
	}

	// Above the slot machine prompt (100), below the match results screen (200).
	constexpr int32 ScreenZOrder = 150;
}

ARockPaperScissorsMinigame::ARockPaperScissorsMinigame()
{
	MinigameName = LOCTEXT("Name", "Rock Paper Scissors");
	Instructions = LOCTEXT(
		"Instructions",
		"Pick rock, paper or scissors. Rock beats scissors, scissors beats paper, paper beats rock.\n"
		"Matches are best of 3. Winners play for the top places, losers for the bottom places."
	);

	// The minigame ends when every player has a placement, not on a timer.
	TimeLimit = 0.f;

	// The score is the player's placement, so the lowest score wins.
	bHigherScoreWins = false;
}

/**
 * Puts every player in one group, in random order, and starts the first round.
 */
void ARockPaperScissorsMinigame::OnMinigameStarted_Implementation()
{
	Super::OnMinigameStarted_Implementation();

	FRockPaperScissorsGroup Everyone;
	Everyone.Players.Append(GetPlayers());

	// Shuffle so the first-round pairs and the bye are random.
	for (int32 Index = Everyone.Players.Num() - 1; Index > 0; Index--)
	{
		Everyone.Players.Swap(Index, FMath::RandRange(0, Index));
	}

	Groups.Reset();
	Groups.Add(Everyone);
	Placements.Reset();
	BracketRound = 0;

	ShowScreen();
	StartBracketRound();
}

/**
 * Picks rock, paper or scissors for the current throw.
 * @param Player The player picking
 * @param Choice Their pick
 * @return True if accepted
 */
bool ARockPaperScissorsMinigame::SubmitChoice(AChaosCarnivalPlayerState* Player, ERockPaperScissorsChoice Choice)
{
	if (!IsRunning() || !bWaitingForPicks || Choice == ERockPaperScissorsChoice::None)
	{
		return false;
	}

	FRockPaperScissorsMatch* Match = FindUndecidedMatch(Player);
	if (!Match)
	{
		return false;
	}

	ERockPaperScissorsChoice& Pick = Match->PlayerA == Player ? Match->ChoiceA : Match->ChoiceB;
	if (Pick != ERockPaperScissorsChoice::None)
	{
		return false;
	}

	Pick = Choice;

	// No need to wait for the timer once everyone has picked.
	if (HaveAllPlayersPicked())
	{
		ResolveThrow();
	}

	return true;
}

/**
 * Places players whose group is down to one player, and pairs up everyone else.
 * Finishes the minigame when every player has a placement.
 */
void ARockPaperScissorsMinigame::StartBracketRound()
{
	BracketRound++;
	Matches.Reset();

	// A group of one has its placement.
	TArray<FRockPaperScissorsGroup> StillPlaying;
	for (const FRockPaperScissorsGroup& Group : Groups)
	{
		if (Group.Players.Num() == 1)
		{
			// The score is the placement (lowest wins).
			SetScore(Group.Players[0], static_cast<float>(Group.FirstPlacement));
			Placements.Add(Group.Players[0], Group.FirstPlacement);

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Rock Paper Scissors: %s finishes in place %d."),
				*PlayerName(Group.Players[0]),
				Group.FirstPlacement
			);
		}
		else if (Group.Players.Num() > 1)
		{
			StillPlaying.Add(Group);
		}
	}

	Groups = StillPlaying;

	// Everyone has a placement: show them for a moment, then end the minigame.
	if (Groups.IsEmpty())
	{
		GetWorldTimerManager().SetTimer(FinishTimer, this, &ARockPaperScissorsMinigame::FinishBracket, ResultsTime, false);
		return;
	}

	// Pair up the players in each group. With an odd number, the last player gets a bye.
	for (int32 GroupIndex = 0; GroupIndex < Groups.Num(); GroupIndex++)
	{
		const FRockPaperScissorsGroup& Group = Groups[GroupIndex];

		for (int32 Index = 0; Index + 1 < Group.Players.Num(); Index += 2)
		{
			FRockPaperScissorsMatch& Match = Matches.AddDefaulted_GetRef();
			Match.PlayerA = Group.Players[Index];
			Match.PlayerB = Group.Players[Index + 1];
			Match.GroupIndex = GroupIndex;

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Rock Paper Scissors round %d: %s vs %s, playing for places %d-%d."),
				BracketRound,
				*PlayerName(Match.PlayerA),
				*PlayerName(Match.PlayerB),
				Group.FirstPlacement,
				Group.FirstPlacement + Group.Players.Num() - 1
			);
		}

		if (Group.Players.Num() % 2 == 1)
		{
			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Rock Paper Scissors round %d: %s gets a bye."),
				BracketRound,
				*PlayerName(Group.Players.Last())
			);
		}
	}

	StartThrow();
}

/**
 * Starts a throw in every match that isn't decided yet.
 * Players who can't pick on this machine get a random pick straight away.
 */
void ARockPaperScissorsMinigame::StartThrow()
{
	bWaitingForPicks = true;

	for (FRockPaperScissorsMatch& Match : Matches)
	{
		if (IsMatchDecided(Match))
		{
			continue;
		}

		Match.ChoiceA = CanPickThemselves(Match.PlayerA) ? ERockPaperScissorsChoice::None : GetRandomChoice();
		Match.ChoiceB = CanPickThemselves(Match.PlayerB) ? ERockPaperScissorsChoice::None : GetRandomChoice();
	}

	if (HaveAllPlayersPicked())
	{
		ResolveThrow();
		return;
	}

	GetWorldTimerManager().SetTimer(PickTimer, this, &ARockPaperScissorsMinigame::ResolveThrow, PickTime, false);
}

/**
 * Compares the picks of every match that isn't decided yet, then starts the next throw,
 * or ends the bracket round once every match is decided.
 */
void ARockPaperScissorsMinigame::ResolveThrow()
{
	if (!bWaitingForPicks)
	{
		return;
	}

	bWaitingForPicks = false;
	GetWorldTimerManager().ClearTimer(PickTimer);

	bool bAllMatchesDecided = true;

	for (FRockPaperScissorsMatch& Match : Matches)
	{
		if (IsMatchDecided(Match))
		{
			continue;
		}

		// Out of time: pick for them.
		if (Match.ChoiceA == ERockPaperScissorsChoice::None)
		{
			Match.ChoiceA = GetRandomChoice();
		}

		if (Match.ChoiceB == ERockPaperScissorsChoice::None)
		{
			Match.ChoiceB = GetRandomChoice();
		}

		const int32 Outcome = CompareChoices(Match.ChoiceA, Match.ChoiceB);
		if (Outcome > 0)
		{
			Match.WinsA++;
		}
		else if (Outcome < 0)
		{
			Match.WinsB++;
		}

		UE_LOG(
			LogTemp,
			Warning,
			TEXT("Rock Paper Scissors: %s (%s) vs %s (%s): %s. %d-%d"),
			*PlayerName(Match.PlayerA),
			*ChoiceName(Match.ChoiceA),
			*PlayerName(Match.PlayerB),
			*ChoiceName(Match.ChoiceB),
			Outcome == 0 ? TEXT("draw") : *FString::Printf(TEXT("%s wins the throw"), *PlayerName(Outcome > 0 ? Match.PlayerA : Match.PlayerB)),
			Match.WinsA,
			Match.WinsB
		);

		if (!IsMatchDecided(Match))
		{
			bAllMatchesDecided = false;
		}
	}

	// Show the picks for a moment before moving on.
	if (bAllMatchesDecided)
	{
		GetWorldTimerManager().SetTimer(RevealTimer, this, &ARockPaperScissorsMinigame::FinishBracketRound, RevealTime, false);
	}
	else
	{
		GetWorldTimerManager().SetTimer(RevealTimer, this, &ARockPaperScissorsMinigame::StartThrow, RevealTime, false);
	}
}

/**
 * Splits each group into winners, who play for the better placements, and losers, who play for the rest.
 */
void ARockPaperScissorsMinigame::FinishBracketRound()
{
	TArray<FRockPaperScissorsGroup> NextGroups;

	for (int32 GroupIndex = 0; GroupIndex < Groups.Num(); GroupIndex++)
	{
		const FRockPaperScissorsGroup& Group = Groups[GroupIndex];
		FRockPaperScissorsGroup Winners;
		FRockPaperScissorsGroup Losers;

		for (const FRockPaperScissorsMatch& Match : Matches)
		{
			if (Match.GroupIndex != GroupIndex)
			{
				continue;
			}

			const bool bAWon = Match.WinsA > Match.WinsB;
			Winners.Players.Add(bAWon ? Match.PlayerA : Match.PlayerB);
			Losers.Players.Add(bAWon ? Match.PlayerB : Match.PlayerA);

			UE_LOG(
				LogTemp,
				Warning,
				TEXT("Rock Paper Scissors: %s wins the match against %s."),
				*PlayerName(Winners.Players.Last()),
				*PlayerName(Losers.Players.Last())
			);
		}

		// A player with a bye counts as a winner.
		if (Group.Players.Num() % 2 == 1)
		{
			Winners.Players.Add(Group.Players.Last());
		}

		Winners.FirstPlacement = Group.FirstPlacement;
		Losers.FirstPlacement = Group.FirstPlacement + Winners.Players.Num();

		NextGroups.Add(Winners);
		if (!Losers.Players.IsEmpty())
		{
			NextGroups.Add(Losers);
		}
	}

	Groups = NextGroups;
	StartBracketRound();
}

/**
 * Ends the minigame once every player has a placement.
 */
void ARockPaperScissorsMinigame::FinishBracket()
{
	FinishMinigame();
}

/**
 * Stops any throw in progress, for example if the minigame is ended early, and removes the screen.
 */
void ARockPaperScissorsMinigame::OnMinigameFinished_Implementation()
{
	Super::OnMinigameFinished_Implementation();

	bWaitingForPicks = false;
	GetWorldTimerManager().ClearTimer(PickTimer);
	GetWorldTimerManager().ClearTimer(RevealTimer);
	GetWorldTimerManager().ClearTimer(FinishTimer);

	HideScreen();
}

void ARockPaperScissorsMinigame::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(PickTimer);
	GetWorldTimerManager().ClearTimer(RevealTimer);
	GetWorldTimerManager().ClearTimer(FinishTimer);
	HideScreen();
	Super::EndPlay(EndPlayReason);
}

/**
 * Shows the picking screen to the player on this machine, if they are playing, and gives them a cursor to click with.
 */
void ARockPaperScissorsMinigame::ShowScreen()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
	if (!Viewport || !Controller || !Controller->IsLocalController())
	{
		return;
	}

	AChaosCarnivalPlayerState* LocalPlayer = Controller->GetPlayerState<AChaosCarnivalPlayerState>();
	if (!LocalPlayer || !GetPlayers().Contains(LocalPlayer))
	{
		return;
	}

	HideScreen();

	Screen = SNew(SRockPaperScissorsScreen)
		.Minigame(this)
		.Player(LocalPlayer);

	Viewport->AddViewportWidgetContent(Screen.ToSharedRef(), ScreenZOrder);

	bPrevShowMouseCursor = Controller->ShouldShowMouseCursor();
	Controller->SetShowMouseCursor(true);

	// Focus the screen so keys 1-3 reach it.
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(Screen);
	InputMode.SetHideCursorDuringCapture(false);
	Controller->SetInputMode(InputMode);
}

/**
 * Removes the picking screen and gives back normal game input.
 */
void ARockPaperScissorsMinigame::HideScreen()
{
	if (!Screen.IsValid())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(Screen.ToSharedRef());
	}

	if (APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr)
	{
		Controller->SetShowMouseCursor(bPrevShowMouseCursor);
		Controller->SetInputMode(FInputModeGameOnly());
	}

	Screen.Reset();
}

/**
 * @param Player Player to check
 * @return True if the player still has to pick for the current throw
 */
bool ARockPaperScissorsMinigame::IsWaitingForChoice(const AChaosCarnivalPlayerState* Player) const
{
	const FRockPaperScissorsMatch* Match = FindMatch(Player);
	if (!bWaitingForPicks || !Match || IsMatchDecided(*Match))
	{
		return false;
	}

	const ERockPaperScissorsChoice Pick = Match->PlayerA == Player ? Match->ChoiceA : Match->ChoiceB;
	return Pick == ERockPaperScissorsChoice::None;
}

/**
 * @return True while the picks of the last throw are being shown
 */
bool ARockPaperScissorsMinigame::IsShowingThrow() const
{
	return !bWaitingForPicks && GetWorldTimerManager().IsTimerActive(RevealTimer);
}

/**
 * @return The seconds left to pick, or 0 when it isn't time to pick
 */
float ARockPaperScissorsMinigame::GetPickTimeRemaining() const
{
	if (!bWaitingForPicks || !GetWorldTimerManager().IsTimerActive(PickTimer))
	{
		return 0.f;
	}

	return GetWorldTimerManager().GetTimerRemaining(PickTimer);
}

/**
 * @param Player Player to check
 * @return The player's opponent this bracket round, or nullptr if they have none
 */
AChaosCarnivalPlayerState* ARockPaperScissorsMinigame::GetOpponent(const AChaosCarnivalPlayerState* Player) const
{
	const FRockPaperScissorsMatch* Match = FindMatch(Player);
	if (!Match)
	{
		return nullptr;
	}

	return Match->PlayerA == Player ? Match->PlayerB : Match->PlayerA;
}

/**
 * Gets the throws won in the player's match this bracket round.
 * @param Player Player to check
 * @param OutWins Throws the player has won
 * @param OutOpponentWins Throws their opponent has won
 */
void ARockPaperScissorsMinigame::GetMatchScore(const AChaosCarnivalPlayerState* Player, int32& OutWins, int32& OutOpponentWins) const
{
	OutWins = 0;
	OutOpponentWins = 0;

	if (const FRockPaperScissorsMatch* Match = FindMatch(Player))
	{
		const bool bIsA = Match->PlayerA == Player;
		OutWins = bIsA ? Match->WinsA : Match->WinsB;
		OutOpponentWins = bIsA ? Match->WinsB : Match->WinsA;
	}
}

/**
 * Gets the picks of the player's latest throw. None while picks are still being made.
 * @param Player Player to check
 * @param OutChoice The player's pick
 * @param OutOpponentChoice Their opponent's pick
 */
void ARockPaperScissorsMinigame::GetLastThrow(const AChaosCarnivalPlayerState* Player, ERockPaperScissorsChoice& OutChoice, ERockPaperScissorsChoice& OutOpponentChoice) const
{
	OutChoice = ERockPaperScissorsChoice::None;
	OutOpponentChoice = ERockPaperScissorsChoice::None;

	const FRockPaperScissorsMatch* Match = FindMatch(Player);

	// Keep the picks hidden until everyone in the match has picked.
	if (!Match || (bWaitingForPicks && !IsMatchDecided(*Match)))
	{
		return;
	}

	const bool bIsA = Match->PlayerA == Player;
	OutChoice = bIsA ? Match->ChoiceA : Match->ChoiceB;
	OutOpponentChoice = bIsA ? Match->ChoiceB : Match->ChoiceA;
}

/**
 * @param Player Player to check
 * @return The player's final placement, or 0 while they are still playing
 */
int32 ARockPaperScissorsMinigame::GetPlacement(const AChaosCarnivalPlayerState* Player) const
{
	for (const TPair<TObjectPtr<AChaosCarnivalPlayerState>, int32>& Entry : Placements)
	{
		if (Entry.Key == Player)
		{
			return Entry.Value;
		}
	}

	return 0;
}

/**
 * @return The player's match this bracket round, or nullptr if they have none or it is decided
 */
FRockPaperScissorsMatch* ARockPaperScissorsMinigame::FindUndecidedMatch(const AChaosCarnivalPlayerState* Player)
{
	for (FRockPaperScissorsMatch& Match : Matches)
	{
		if ((Match.PlayerA == Player || Match.PlayerB == Player) && !IsMatchDecided(Match))
		{
			return &Match;
		}
	}

	return nullptr;
}

/**
 * @return The player's match this bracket round, decided or not, or nullptr if they have none
 */
const FRockPaperScissorsMatch* ARockPaperScissorsMinigame::FindMatch(const AChaosCarnivalPlayerState* Player) const
{
	for (const FRockPaperScissorsMatch& Match : Matches)
	{
		if (Match.PlayerA == Player || Match.PlayerB == Player)
		{
			return &Match;
		}
	}

	return nullptr;
}

/**
 * @return True once one player has won enough throws
 */
bool ARockPaperScissorsMinigame::IsMatchDecided(const FRockPaperScissorsMatch& Match) const
{
	return Match.WinsA >= ThrowsToWin || Match.WinsB >= ThrowsToWin;
}

/**
 * @return True if every player in an undecided match has picked
 */
bool ARockPaperScissorsMinigame::HaveAllPlayersPicked() const
{
	for (const FRockPaperScissorsMatch& Match : Matches)
	{
		if (!IsMatchDecided(Match)
			&& (Match.ChoiceA == ERockPaperScissorsChoice::None || Match.ChoiceB == ERockPaperScissorsChoice::None))
		{
			return false;
		}
	}

	return true;
}

/**
 * @return True if the player is controlled on this machine, so they can pick themselves
 */
bool ARockPaperScissorsMinigame::CanPickThemselves(const AChaosCarnivalPlayerState* Player)
{
	const APlayerController* Controller = Player ? Player->GetPlayerController() : nullptr;
	return Controller && Controller->IsLocalController();
}

/**
 * @return Rock, paper or scissors, at random
 */
ERockPaperScissorsChoice ARockPaperScissorsMinigame::GetRandomChoice()
{
	return static_cast<ERockPaperScissorsChoice>(FMath::RandRange(
		static_cast<int32>(ERockPaperScissorsChoice::Rock),
		static_cast<int32>(ERockPaperScissorsChoice::Scissors)
	));
}

/**
 * @return 1 if A beats B, -1 if B beats A, 0 for a draw
 */
int32 ARockPaperScissorsMinigame::CompareChoices(ERockPaperScissorsChoice A, ERockPaperScissorsChoice B)
{
	if (A == B)
	{
		return 0;
	}

	const bool bAWins = (A == ERockPaperScissorsChoice::Rock && B == ERockPaperScissorsChoice::Scissors)
		|| (A == ERockPaperScissorsChoice::Paper && B == ERockPaperScissorsChoice::Rock)
		|| (A == ERockPaperScissorsChoice::Scissors && B == ERockPaperScissorsChoice::Paper);

	return bAWins ? 1 : -1;
}

#undef LOCTEXT_NAMESPACE
