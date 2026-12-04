#include "RollercoasterMinigame.h"

#include "Minigames/MinigameManager.h"
#include "Minigames/Rollercoaster/RollercoasterCart.h"
#include "Minigames/Rollercoaster/RollercoasterPlayerComponent.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Results/MatchWinnerLibrary.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "RollercoasterMinigame"

namespace
{
	// How often the players' loudness bars are updated.
	constexpr float ViewInterval = 0.1f;

	// Extra time after the ride should have ended before the minigame ends anyway.
	constexpr float SafetyMargin = 5.f;

	// How often a test start checks whether everyone has joined.
	constexpr float TestCheckInterval = 0.25f;

	// How long a test start waits for players without a character before warning about it.
	constexpr float TestNoPawnWarningTime = 5.f;

	FString RiderName(const AChaosCarnivalPlayerState* Player)
	{
		return Player ? Player->GetPlayerName() : TEXT("Unknown");
	}
}

ARollercoasterMinigame::ARollercoasterMinigame()
{
	// Adds the players' loudness to their scores every frame while the cart moves.
	PrimaryActorTick.bCanEverTick = true;

	MinigameName = LOCTEXT("Name", "Scream Coaster");
	Intro = LOCTEXT(
		"Intro",
		"All aboard the Scream Coaster! Everyone rides together."
	);
	Controls = LOCTEXT(
		"Controls",
		"Microphone: scream!\n"
		"No buttons needed, just hold on."
	);
	Instructions = LOCTEXT(
		"Instructions",
		"Scream into your microphone on the way DOWN for points.\n"
		"Keep quiet on the way UP: screaming on a climb loses points.\n"
		"The louder and longer you scream, the more it counts.\n"
		"Whoever has the most points when the ride ends wins."
	);

	// The ride ends the minigame, not a timer.
	TimeLimit = 0.f;
	bHigherScoreWins = true;
}

void ARollercoasterMinigame::BeginPlay()
{
	Super::BeginPlay();

	// Only when the level is played on its own. On the board, the MinigameManager starts it after the ready-up.
	if (bStartOnBeginPlay && HasAuthority() && !TActorIterator<AMinigameManager>(GetWorld()))
	{
		TestPlayerCount = 0;
		TestStableTime = 0.f;
		TestNoPawnTime = 0.f;
		bWarnedNoPawn = false;
		GetWorldTimerManager().SetTimer(TestStartTimer, this, &ARollercoasterMinigame::TryStartForTesting, TestCheckInterval, true);
	}
}

void ARollercoasterMinigame::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(TestStartTimer);
	Cleanup();

	Super::EndPlay(EndPlayReason);
}

/**
 * Starts the minigame with every player in the match once no new player has joined for TestStartDelay
 * and every player has a pawn. Used when trying the minigame in its own level.
 */
void ARollercoasterMinigame::TryStartForTesting()
{
	const TArray<AChaosCarnivalPlayerState*> MatchPlayers = UMatchWinnerLibrary::GetPlayersInMatch(this);

	const bool bEveryoneHasPawn = !MatchPlayers.IsEmpty() && !MatchPlayers.ContainsByPredicate(
		[](const AChaosCarnivalPlayerState* Player) { return !Player || !Player->GetPawn(); });

	if (!bEveryoneHasPawn && !MatchPlayers.IsEmpty())
	{
		TestNoPawnTime += TestCheckInterval;
		if (TestNoPawnTime >= TestNoPawnWarningTime && !bWarnedNoPawn)
		{
			bWarnedNoPawn = true;
			UE_LOG(LogTemp, Error,
				TEXT("Scream Coaster: still waiting to start, because a player has no character. ")
				TEXT("Is there a Player Start above the ground, not inside anything? Check the log for 'Couldn't spawn Pawn'."));
		}
	}

	if (MatchPlayers.Num() != TestPlayerCount || !bEveryoneHasPawn)
	{
		// Someone joined (or is still spawning): start waiting again.
		TestPlayerCount = MatchPlayers.Num();
		TestStableTime = 0.f;
		return;
	}

	TestStableTime += TestCheckInterval;
	if (TestStableTime < TestStartDelay)
	{
		return;
	}

	GetWorldTimerManager().ClearTimer(TestStartTimer);
	StartMinigame(MatchPlayers);
}

/**
 * Seats the players, gives them their components and starts the ride after the countdown.
 */
void ARollercoasterMinigame::OnMinigameStarted_Implementation()
{
	Super::OnMinigameStarted_Implementation();

	if (!Cart)
	{
		UE_LOG(LogTemp, Error, TEXT("Scream Coaster: no Cart is set on %s, so there is nothing to ride."), *GetName());
		FinishMinigame();
		return;
	}

	Loudness.Reset();
	for (AChaosCarnivalPlayerState* Player : GetPlayers())
	{
		// Everyone starts on 0, so a player who never screams still gets a placement.
		SetScore(Player, 0.f);
		Loudness.Add(Player, 0.f);
	}

	SeatPlayers();
	AddPlayerComponents();

	Cart->OnRideFinished.AddDynamic(this, &ARollercoasterMinigame::HandleRideFinished);
	Cart->StartRide(CountdownTime);

	FTimerManager& Timers = GetWorldTimerManager();
	Timers.SetTimer(ViewTimer, this, &ARollercoasterMinigame::RefreshViews, ViewInterval, true, 0.f);

	// In case the ride never reports that it finished, for example if the track is changed mid-ride.
	const float SafetyTime = CountdownTime + Cart->GetRideDuration() + SafetyMargin;
	Timers.SetTimer(SafetyTimer, this, &ARollercoasterMinigame::FinishMinigame, SafetyTime, false);

	UE_LOG(LogTemp, Warning, TEXT("Scream Coaster: ride starts in %.0f s and lasts %.1f s."), CountdownTime, Cart->GetRideDuration());
}

/**
 * Stops scoring and lets go of the players. The components stay, showing the final scores and turning off
 * the mics, until the minigame level is unloaded (EndPlay).
 */
void ARollercoasterMinigame::OnMinigameFinished_Implementation()
{
	FTimerManager& Timers = GetWorldTimerManager();
	Timers.ClearTimer(ViewTimer);
	Timers.ClearTimer(SafetyTimer);

	if (Cart)
	{
		Cart->OnRideFinished.RemoveAll(this);
	}

	// One last update with the final scores. IsRunning is false now, so the components see it is over.
	RefreshViews();

	UnseatPlayers();

	Super::OnMinigameFinished_Implementation();
}

/**
 * Records how loud a player is right now (server only).
 * @param Player The player
 * @param InLoudness How loud they are, from 0 to 1
 */
void ARollercoasterMinigame::ReportLoudness(AChaosCarnivalPlayerState* Player, float InLoudness)
{
	if (!IsRunning() || !Player || !Loudness.Contains(Player))
	{
		return;
	}

	// Never trust a client with more than full loudness.
	Loudness.Add(Player, FMath::Clamp(InLoudness, 0.f, 1.f));
}

/**
 * @param Player The player
 * @return The player's last reported loudness, from 0 to 1
 */
float ARollercoasterMinigame::GetReportedLoudness(const AChaosCarnivalPlayerState* Player) const
{
	for (const TPair<TObjectPtr<AChaosCarnivalPlayerState>, float>& Entry : Loudness)
	{
		if (Entry.Key == Player)
		{
			return Entry.Value;
		}
	}

	return 0.f;
}

void ARollercoasterMinigame::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Only screams during the ride count. The server adds them up on its own clock,
	// so sending reports more often doesn't give a player more points.
	if (!HasAuthority() || !IsRunning() || !Cart || !Cart->IsRiding())
	{
		return;
	}

	// Drops are worth the most, climbs cost points.
	const float Weight = GetSectionWeight(GetCurrentSection());
	if (Weight == 0.f)
	{
		return;
	}

	for (const TPair<TObjectPtr<AChaosCarnivalPlayerState>, float>& Entry : Loudness)
	{
		if (Entry.Value > 0.f)
		{
			AddScore(Entry.Key, Entry.Value * PointsPerSecond * Weight * DeltaSeconds);
		}
	}
}

/**
 * @return Climb or Drop if the track where the cart is is steeper than SlopeThreshold, otherwise Level
 */
ERollercoasterSection ARollercoasterMinigame::GetCurrentSection() const
{
	if (!Cart || !Cart->IsRiding())
	{
		return ERollercoasterSection::Level;
	}

	const float Slope = Cart->GetTrackSlope();
	if (Slope > SlopeThreshold)
	{
		return ERollercoasterSection::Climb;
	}
	if (Slope < -SlopeThreshold)
	{
		return ERollercoasterSection::Drop;
	}
	return ERollercoasterSection::Level;
}

/**
 * @param Section The kind of track
 * @return How many times PointsPerSecond a full-loudness scream earns there; negative on climbs
 */
float ARollercoasterMinigame::GetSectionWeight(ERollercoasterSection Section) const
{
	switch (Section)
	{
	case ERollercoasterSection::Drop:
		return DropWeight;
	case ERollercoasterSection::Climb:
		return -ClimbPenaltyWeight;
	default:
		return LevelWeight;
	}
}

/**
 * Called when the cart reaches the end of the track.
 */
void ARollercoasterMinigame::HandleRideFinished(ARollercoasterCart* FinishedCart)
{
	FinishMinigame();
}

/**
 * Attaches every player's pawn to a seat in the cart and stops them walking.
 */
void ARollercoasterMinigame::SeatPlayers()
{
	SeatedPawns.Reset();

	const TArray<AChaosCarnivalPlayerState*> MatchPlayers = GetPlayers();
	for (int32 Index = 0; Index < MatchPlayers.Num(); Index++)
	{
		APawn* Pawn = MatchPlayers[Index] ? MatchPlayers[Index]->GetPawn() : nullptr;
		if (!Pawn)
		{
			UE_LOG(LogTemp, Warning, TEXT("Scream Coaster: %s has no pawn to seat."), *RiderName(MatchPlayers[Index]));
			continue;
		}

		if (Index >= Cart->GetNumSeats())
		{
			UE_LOG(LogTemp, Warning, TEXT("Scream Coaster: the cart has %d seats, so %s shares the last one."), Cart->GetNumSeats(), *RiderName(MatchPlayers[Index]));
		}

		SetPawnRiding(Pawn, true);

		// Pawns are placed by their origin, the middle of their capsule. A character model's own origin is at
		// its feet, so lift the pawn by how far the model sits below the pawn's origin to put the feet on the seat.
		// Measured while they still stand upright, before they are attached.
		float FeetBelowOrigin = Pawn->GetSimpleCollisionHalfHeight();
		if (const ACharacter* Character = Cast<ACharacter>(Pawn))
		{
			if (const USkeletalMeshComponent* Mesh = Character->GetMesh())
			{
				FeetBelowOrigin = Pawn->GetActorLocation().Z - Mesh->GetComponentLocation().Z;
			}
		}

		FTransform Seat = Cart->GetSeatTransform(FMath::Min(Index, Cart->GetNumSeats() - 1));
		Seat.AddToTranslation(Seat.GetRotation().GetUpVector() * FeetBelowOrigin);

		Pawn->AttachToActor(Cart, FAttachmentTransformRules::KeepRelativeTransform);
		Pawn->SetActorRelativeTransform(Seat);

		SeatedPawns.Add(Pawn);
	}
}

/**
 * Detaches the pawns from the cart and lets them walk again.
 */
void ARollercoasterMinigame::UnseatPlayers()
{
	for (APawn* Pawn : SeatedPawns)
	{
		if (!IsValid(Pawn))
		{
			continue;
		}

		Pawn->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);

		// Stand back up: the cart may have left the pawn tilted.
		Pawn->SetActorRotation(FRotator(0.f, Pawn->GetActorRotation().Yaw, 0.f));

		SetPawnRiding(Pawn, false);
	}

	SeatedPawns.Reset();
}

/**
 * Freezes a pawn for riding in the cart, or lets it move again.
 * @param Pawn The pawn
 * @param bRiding true to freeze it for riding, false to let it move again
 */
void ARollercoasterMinigame::SetPawnRiding(APawn* Pawn, bool bRiding)
{
	if (!Pawn)
	{
		return;
	}

	// Riders don't bump into each other or the cart.
	Pawn->SetActorEnableCollision(!bRiding);

	// A pawn normally turns to face where its controller looks every frame, which would keep it upright
	// in the cart. Unfreezing restores the class defaults rather than saved values, so it doesn't matter
	// whether the server or the player's machine (the same machine for a listen server host) goes first.
	const APawn* Defaults = Pawn->GetClass()->GetDefaultObject<APawn>();
	Pawn->bUseControllerRotationYaw = !bRiding && Defaults->bUseControllerRotationYaw;
	Pawn->bUseControllerRotationPitch = !bRiding && Defaults->bUseControllerRotationPitch;
	Pawn->bUseControllerRotationRoll = !bRiding && Defaults->bUseControllerRotationRoll;

	ACharacter* Character = Cast<ACharacter>(Pawn);
	UCharacterMovementComponent* Movement = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Movement)
	{
		return;
	}

	if (bRiding)
	{
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
	}
	else
	{
		Movement->SetMovementMode(MOVE_Walking);
	}
}

/**
 * Gives every player a component on their PlayerController. It listens to their mic on their own machine
 * and shows them the loudness bars.
 */
void ARollercoasterMinigame::AddPlayerComponents()
{
	RemovePlayerComponents();

	for (AChaosCarnivalPlayerState* Player : GetPlayers())
	{
		APlayerController* Controller = Player ? Player->GetPlayerController() : nullptr;
		if (!Controller)
		{
			UE_LOG(LogTemp, Warning, TEXT("Scream Coaster: %s has no controller, so their mic can't be heard."), *RiderName(Player));
			continue;
		}

		URollercoasterPlayerComponent* Component = NewObject<URollercoasterPlayerComponent>(Controller);
		Component->Init(this, Player);
		Component->RegisterComponent();
		PlayerComponents.Add(Component);
	}
}

/**
 * Removes the players' components, which also turns off their mics and removes their bars.
 */
void ARollercoasterMinigame::RemovePlayerComponents()
{
	for (URollercoasterPlayerComponent* Component : PlayerComponents)
	{
		if (IsValid(Component))
		{
			Component->DestroyComponent();
		}
	}

	PlayerComponents.Reset();
}

/**
 * Sends every player the current loudness and scores.
 */
void ARollercoasterMinigame::RefreshViews()
{
	for (URollercoasterPlayerComponent* Component : PlayerComponents)
	{
		if (IsValid(Component))
		{
			Component->UpdateView();
		}
	}
}

/**
 * Stops the timers and lets go of the cart and the players.
 */
void ARollercoasterMinigame::Cleanup()
{
	FTimerManager& Timers = GetWorldTimerManager();
	Timers.ClearTimer(ViewTimer);
	Timers.ClearTimer(SafetyTimer);

	if (Cart)
	{
		Cart->OnRideFinished.RemoveAll(this);
	}

	UnseatPlayers();
	RemovePlayerComponents();
}

#undef LOCTEXT_NAMESPACE
