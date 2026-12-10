#include "ShrinkingCarouselMinigame.h"
#include "Audio/GameSounds.h"

#include "Minigames/MinigameManager.h"
#include "Minigames/ShrinkingCarousel/CarouselCharacter.h"
#include "Minigames/ShrinkingCarousel/CarouselPlatform.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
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
	Intro = LOCTEXT(
		"Intro",
		"Everyone hops onto the spinning carousel, but there is only room for one."
	);
	Controls = LOCTEXT(
		"Controls",
		"WASD or left stick: run\n"
		"Space, left mouse button or bottom gamepad button: shove"
	);
	Instructions = LOCTEXT(
		"Instructions",
		"Shove the others off the spinning carousel!\n"
		"The rings fall away from the outside in. Last one standing wins."
	);
	// The round has its own timer (RoundLength), so it can show "Time's up!" before ending.
	TimeLimit = 0.f;
	bHigherScoreWins = true;

	// Sends the countdown, the time left and the winner to every player's HUD.
	bReplicates = true;
	bAlwaysRelevant = true;

	// Four players on the middle ring, facing the middle.
	SpawnPoints.Reset();
	for (int32 SpawnIndex = 0; SpawnIndex < 4; ++SpawnIndex)
	{
		const float Angle = 45.f + SpawnIndex * 90.f;
		SpawnPoints.Add(FTransform(
			FRotator(0.0, Angle + 180.0, 0.0),
			FRotator(0.0, Angle, 0.0).RotateVector(
				FVector(ShrinkingCarouselPrivate::SpawnRadius, 0.0, ShrinkingCarouselPrivate::SpawnHeight))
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
 * Then nobody comes with a character, so each player gets one as they join, before their pawn is spawned,
 * so they never show the Blueprint's placeholder model.
 * In the game, the Minigame Manager starts it and the players already have their characters.
 */
void AShrinkingCarouselMinigame::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority() && !TActorIterator<AMinigameManager>(GetWorld()))
	{
		// The host has usually joined already. Players who join later are given one in HandlePlayerJoined.
		if (const AGameStateBase* GameState = GetWorld()->GetGameState())
		{
			for (APlayerState* PlayerState : GameState->PlayerArray)
			{
				GiveCharacter(Cast<AChaosCarnivalPlayerState>(PlayerState));
			}
		}
		PlayerJoinedHandle = FGameModeEvents::GameModePostLoginEvent.AddUObject(
			this, &AShrinkingCarouselMinigame::HandlePlayerJoined);

		GetWorldTimerManager().SetTimer(
			TestStartTimer,
			this,
			&AShrinkingCarouselMinigame::StartWithEveryone,
			FMath::Max(TestStartDelay, 0.01f),
			false
		);
	}
}

void AShrinkingCarouselMinigame::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FGameModeEvents::GameModePostLoginEvent.Remove(PlayerJoinedHandle);
	PlayerJoinedHandle.Reset();

	Super::EndPlay(EndPlayReason);
}

void AShrinkingCarouselMinigame::HandlePlayerJoined(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	// The event is shared by every world, like the other windows when playing in the editor.
	if (!GameMode || GameMode->GetWorld() != GetWorld() || !NewPlayer)
	{
		return;
	}

	GiveCharacter(NewPlayer->GetPlayerState<AChaosCarnivalPlayerState>());
}

/**
 * Gives a player the first character no other player has, or shares one when there are more players than characters.
 * Never a secret character: those are only picked in the lobby.
 */
void AShrinkingCarouselMinigame::GiveCharacter(AChaosCarnivalPlayerState* Player) const
{
	const TArray<int32> Open = UChaosCarnivalSettings::GetOpenCharacters();
	const AGameStateBase* GameState = GetWorld()->GetGameState();
	if (!Player || Player->GetCharacterIndex() != INDEX_NONE || Open.IsEmpty() || !GameState)
	{
		return;
	}

	TSet<int32> TakenCharacters;
	for (const APlayerState* PlayerState : GameState->PlayerArray)
	{
		if (const AChaosCarnivalPlayerState* Other = Cast<AChaosCarnivalPlayerState>(PlayerState))
		{
			TakenCharacters.Add(Other->GetCharacterIndex());
		}
	}

	const int32* Free = Open.FindByPredicate([&TakenCharacters](int32 Character) { return !TakenCharacters.Contains(Character); });
	Player->SetCharacterIndex(Free ? *Free : Open[GameState->PlayerArray.Num() % Open.Num()]);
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

	const float SurvivorScore = RoundLength > 0.f ? RoundLength : ShrinkingCarouselPrivate::NoTimeLimitSurvivorScore;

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

	// The countdown and the time limit, for every player's HUD.
	const double Now = GetServerTime();
	GoTime = Now + CountdownTime;
	OnRep_GoTime();
	EndTime = RoundLength > 0.f ? Now + RoundLength : -1.0;
	Winner = nullptr;
	bTimeUp = false;
	bRoundOver = false;
	ForceNetUpdate();

	GetWorldTimerManager().SetTimer(GoTimer, this, &AShrinkingCarouselMinigame::Go, FMath::Max(CountdownTime, 0.01f), false);

	if (RoundLength > 0.f)
	{
		GetWorldTimerManager().SetTimer(TimeUpTimer, this, &AShrinkingCarouselMinigame::TimeUp, RoundLength, false);
	}
}

/**
 * Tells every player's HUD that the round is over, and stops the timers.
 */
void AShrinkingCarouselMinigame::OnMinigameFinished_Implementation()
{
	Super::OnMinigameFinished_Implementation();

	GetWorldTimerManager().ClearTimer(GoTimer);
	GetWorldTimerManager().ClearTimer(TimeUpTimer);
	GetWorldTimerManager().ClearTimer(WinnerTimer);

	bRoundOver = true;
	ForceNetUpdate();
}

/**
 * The round's time has run out: shows "Time's up!", then ends the minigame a moment later.
 * Everyone still standing keeps the survivor score and shares 1st.
 */
void AShrinkingCarouselMinigame::TimeUp()
{
	// Already decided by the last player standing.
	if (!IsRunning() || GetWorldTimerManager().IsTimerActive(WinnerTimer))
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("Shrinking Carousel: time's up."));

	bTimeUp = true;
	WinnerDecidedTime = GetWorld()->GetTimeSeconds();
	ForceNetUpdate();

	GetWorldTimerManager().SetTimer(
		WinnerTimer,
		this,
		&AShrinkingCarouselMinigame::FinishMinigame,
		FMath::Max(WinnerShowTime, 0.01f),
		false
	);
}

bool AShrinkingCarouselMinigame::IsPlaying() const
{
	const bool bAfterGo = GoTime >= 0.0 && GetServerTime() >= GoTime;
	return bAfterGo && !Winner && !bTimeUp && !bRoundOver;
}

/**
 * Ends the countdown: starts the carousel. Players can move from now on.
 */
void AShrinkingCarouselMinigame::Go()
{
	if (!IsRunning())
	{
		return;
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

bool AShrinkingCarouselMinigame::IsCountingDownToGo() const
{
	return GoTime >= 0.0 && GetServerTime() < GoTime;
}

void AShrinkingCarouselMinigame::OnRep_GoTime()
{
	if (GoTime >= 0.0)
	{
		UGameSounds::PlayCountdown(this, GoTime);
	}
}

float AShrinkingCarouselMinigame::GetCountdownRemaining() const
{
	return IsCountingDownToGo() ? static_cast<float>(GoTime - GetServerTime()) : 0.f;
}

float AShrinkingCarouselMinigame::GetTimeSinceGo() const
{
	return GoTime >= 0.0 ? static_cast<float>(GetServerTime() - GoTime) : -1.f;
}

float AShrinkingCarouselMinigame::GetTimeLeft() const
{
	return EndTime >= 0.0 ? FMath::Max(0.f, static_cast<float>(EndTime - GetServerTime())) : -1.f;
}

void AShrinkingCarouselMinigame::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AShrinkingCarouselMinigame, GoTime);
	DOREPLIFETIME(AShrinkingCarouselMinigame, EndTime);
	DOREPLIFETIME(AShrinkingCarouselMinigame, Winner);
	DOREPLIFETIME(AShrinkingCarouselMinigame, bTimeUp);
	DOREPLIFETIME(AShrinkingCarouselMinigame, bRoundOver);
}

double AShrinkingCarouselMinigame::GetServerTime() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.0;
	}

	if (const AGameStateBase* GameState = World->GetGameState())
	{
		return GameState->GetServerWorldTimeSeconds();
	}

	return World->GetTimeSeconds();
}

/**
 * Scores a player who fell off by how long they lasted: falling later places better, and players who fall
 * at the same moment share a placement. Once one player is left standing, the minigame ends a moment later.
 */
void AShrinkingCarouselMinigame::HandlePlayerFellOff(ACarouselCharacter* FallenCharacter)
{
	const double Now = GetWorld()->GetTimeSeconds();

	// Once the round is decided (a winner, or time up), falling later does not change it.
	// Falling at that same moment still counts.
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

		// Shown on every player's HUD until the minigame ends.
		for (AChaosCarnivalPlayerState* StandingPlayer : GetPlayers())
		{
			if (!HasPlayerFinished(StandingPlayer))
			{
				Winner = StandingPlayer;
				ForceNetUpdate();
			}
		}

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
 * Anyone who still has no character gets one here, so the level shows the same models and animations as in the game.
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
				GiveCharacter(Player);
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
