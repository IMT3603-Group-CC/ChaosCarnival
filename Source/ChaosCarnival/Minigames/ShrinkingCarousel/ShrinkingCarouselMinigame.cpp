#include "ShrinkingCarouselMinigame.h"

#include "Minigames/MinigameManager.h"
#include "Minigames/ShrinkingCarousel/CarouselCharacter.h"
#include "Minigames/ShrinkingCarousel/CarouselMeshBuilder.h"
#include "Minigames/ShrinkingCarousel/CarouselPlatform.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "ShrinkingCarouselMinigame"

// Named, not anonymous, so these never clash with another file's helpers when files are compiled together.
namespace ShrinkingCarouselPrivate
{
	/** How far from the middle the players start: on the middle ring, so they have room to run both ways. */
	constexpr float SpawnRadius = 550.f;

	/** Where the players' middles are when they stand on the carousel. */
	constexpr float SpawnHeight = 115.f;

	/** The survivor score when there is no time limit. Higher than any time a player could last. */
	constexpr float NoTimeLimitSurvivorScore = 100000.f;
}

AShrinkingCarouselMinigame::AShrinkingCarouselMinigame()
{
	MinigameName = LOCTEXT("Name", "Shrinking Carousel");
	Instructions = LOCTEXT(
		"Instructions",
		"Shove the others off the spinning carousel!\n"
		"Run with WASD or the left stick, shove with Space, the left mouse button or the bottom button.\n"
		"The rings fall away from the outside in. Last one standing wins."
	);
	TimeLimit = 60.f;
	bHigherScoreWins = true;

	// Four players on the middle ring, facing the middle.
	SpawnPoints.Reset();
	for (int32 SpawnIndex = 0; SpawnIndex < 4; ++SpawnIndex)
	{
		const float Angle = 45.f + SpawnIndex * 90.f;
		SpawnPoints.Add(FTransform(
			FRotator(0.0, Angle + 180.0, 0.0),
			CarouselMesh::PointAt(ShrinkingCarouselPrivate::SpawnRadius, Angle, ShrinkingCarouselPrivate::SpawnHeight)
		));
	}
}

int32 AShrinkingCarouselMinigame::GetPlayersStanding() const
{
	int32 Standing = 0;
	for (const AChaosCarnivalPlayerState* Player : GetPlayers())
	{
		if (!HasPlayerFinished(Player))
		{
			++Standing;
		}
	}

	return Standing;
}

/**
 * Starts the minigame by itself when the level is played on its own, to test it without the board.
 * In the game, the Minigame Manager starts it.
 */
void AShrinkingCarouselMinigame::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority() && !TActorIterator<AMinigameManager>(GetWorld()))
	{
		GetWorldTimerManager().SetTimer(
			TestStartTimer,
			this,
			&AShrinkingCarouselMinigame::StartWithEveryone,
			FMath::Max(TestStartDelay, 0.01f),
			false
		);
	}
}

/**
 * Gives everyone the survivor score, listens for players falling off, and starts the carousel.
 * A player's score only drops to how long they lasted when they fall, so everyone still standing at the end shares 1st.
 */
void AShrinkingCarouselMinigame::OnMinigameStarted_Implementation()
{
	Super::OnMinigameStarted_Implementation();

	StartTime = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().ClearTimer(WinnerTimer);

	const float SurvivorScore = TimeLimit > 0.f ? TimeLimit : ShrinkingCarouselPrivate::NoTimeLimitSurvivorScore;

	for (AChaosCarnivalPlayerState* Player : GetPlayers())
	{
		SetScore(Player, SurvivorScore);

		ACarouselCharacter* Character = Cast<ACarouselCharacter>(Player->GetPawn());
		if (!Character)
		{
			UE_LOG(
				LogTemp,
				Error,
				TEXT("Shrinking Carousel: %s is not a carousel character, so falling off is not noticed. Set Pawn Class to BP_CarouselPlayer."),
				*Player->GetPlayerName()
			);

			continue;
		}

		Character->OnFellOff.AddUniqueDynamic(this, &AShrinkingCarouselMinigame::HandlePlayerFellOff);
	}

	if (ACarouselPlatform* Carousel = FindCarousel())
	{
		Carousel->StartCarousel();
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("Shrinking Carousel: there is no carousel in the level."));
	}
}

/**
 * Scores a player who fell off by how long they lasted: falling later places better, and players who fall
 * at the same moment share a placement. Once one player is left standing, the minigame ends a moment later.
 */
void AShrinkingCarouselMinigame::HandlePlayerFellOff(ACarouselCharacter* FallenCharacter)
{
	const double Now = GetWorld()->GetTimeSeconds();

	// Once the winner is decided, falling later does not change it. Falling at that same moment still counts as a tie.
	const bool bWinnerDecided = GetWorldTimerManager().IsTimerActive(WinnerTimer) && Now > WinnerDecidedTime;
	if (!HasAuthority() || !IsRunning() || bWinnerDecided)
	{
		return;
	}

	AChaosCarnivalPlayerState* Player = FallenCharacter ? FallenCharacter->GetPlayerState<AChaosCarnivalPlayerState>() : nullptr;
	if (!Player || HasPlayerFinished(Player))
	{
		return;
	}

	SetScore(Player, static_cast<float>(Now - StartTime));

	UE_LOG(LogTemp, Warning, TEXT("Shrinking Carousel: %s fell off."), *Player->GetPlayerName());

	// Ends the minigame by itself once every player is done.
	MarkPlayerFinished(Player);

	// Last one standing wins. Playing alone, it goes on until that player falls too.
	if (IsRunning() && GetPlayers().Num() > 1 && GetPlayersStanding() <= 1 && !GetWorldTimerManager().IsTimerActive(WinnerTimer))
	{
		WinnerDecidedTime = Now;
		GetWorldTimerManager().SetTimer(
			WinnerTimer,
			this,
			&AShrinkingCarouselMinigame::FinishMinigame,
			FMath::Max(WinnerShowTime, 0.01f),
			false
		);
	}
}

/**
 * Starts the minigame with every player in the game. Used when the level is played on its own.
 */
void AShrinkingCarouselMinigame::StartWithEveryone()
{
	TArray<AChaosCarnivalPlayerState*> Everyone;

	if (const AGameStateBase* GameState = GetWorld()->GetGameState())
	{
		for (APlayerState* PlayerState : GameState->PlayerArray)
		{
			if (AChaosCarnivalPlayerState* Player = Cast<AChaosCarnivalPlayerState>(PlayerState))
			{
				Everyone.Add(Player);
			}
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("Shrinking Carousel: played on its own, starting with %d players."), Everyone.Num());
	StartMinigame(Everyone);
}

ACarouselPlatform* AShrinkingCarouselMinigame::FindCarousel() const
{
	TActorIterator<ACarouselPlatform> Carousel(GetWorld());
	return Carousel ? *Carousel : nullptr;
}

#undef LOCTEXT_NAMESPACE
