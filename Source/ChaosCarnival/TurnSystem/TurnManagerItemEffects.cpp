#include "TurnManager.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "Player/Health/HealthComponent.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "TurnSystem/BoardPathTypes.h"
#include "Items/ItemDefinition.h"
#include "Items/WeaponItemDefinition.h"
#include "Items/TrapItemDefinition.h"
#include "Items/UtilityItemDefinition.h"
#include "Player/Health/DamageInfo.h"
#include "Kismet/GameplayStatics.h"

/**
 * Applies the effect of an item that was just used. Weapons hit their target, traps are left on their tile and
 * utility items help the user.
 */
void ATurnManager::ApplyItemEffect(int32 UserIndex, UItemDefinition* Item, AActor* Target)
{
	if (const UWeaponItemDefinition* Weapon = Cast<UWeaponItemDefinition>(Item))
	{
		ApplyWeaponEffect(UserIndex, *Weapon, Cast<AChaosCarnivalPlayerState>(Target));
	}
	else if (UTrapItemDefinition* Trap = Cast<UTrapItemDefinition>(Item))
	{
		PlaceTrap(UserIndex, *Trap, Target);
	}
	else if (const UUtilityItemDefinition* Utility = Cast<UUtilityItemDefinition>(Item))
	{
		ApplyUtilityEffect(UserIndex, *Utility);
	}
}

/**
 * Gives the user extra steps on this turn's move, a shield against the next hits, or extra spins this turn.
 */
void ATurnManager::ApplyUtilityEffect(int32 UserIndex, const UUtilityItemDefinition& Utility)
{
	switch (Utility.Effect)
	{
	case EUtilityEffect::ExtraSteps:
		TurnBonusSteps += Utility.Magnitude;
		break;
	case EUtilityEffect::Shield:
		Shields.FindOrAdd(UserIndex) += Utility.Magnitude;
		break;
	case EUtilityEffect::Reroll:
		TurnExtraSpins += Utility.Magnitude;
		break;
	}
	UE_LOG(LogTemp, Warning, TEXT("Player %d used %s."), UserIndex + 1, *Utility.Name.ToString());
}

bool ATurnManager::BlockHitWithShield(int32 PlayerIndex)
{
	int32* Remaining = Shields.Find(PlayerIndex);
	if (!Remaining || *Remaining <= 0)
	{
		return false;
	}

	if (--*Remaining == 0)
	{
		Shields.Remove(PlayerIndex);
	}
	UE_LOG(LogTemp, Warning, TEXT("Player %d's shield blocked the hit."), PlayerIndex + 1);
	return true;
}

/**
 * Leaves a trap on a tile until a rival lands there. Shows the trap's TrapActor on the tile if it has one.
 */
void ATurnManager::PlaceTrap(int32 OwnerIndex, UTrapItemDefinition& Trap, AActor* Tile)
{
	if (!IsValid(Tile))
	{
		return;
	}

	FPlacedTrap& Placed = PlacedTraps.Add(Tile);
	Placed.Trap = &Trap;
	Placed.OwnerIndex = OwnerIndex;
	if (UClass* MarkerClass = Trap.TrapActor.LoadSynchronous())
	{
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Placed.Marker = GetWorld()->SpawnActor<AActor>(MarkerClass, Tile->GetActorTransform(), Spawn);
	}

	UE_LOG(LogTemp, Warning, TEXT("Player %d left a %s on %s."), OwnerIndex + 1, *Trap.Name.ToString(), *Tile->GetName());
}

/**
 * Sets off the trap on a tile when a rival lands there: damage, tickets stolen for the trap's owner, or skipped turns.
 * The trap is used up. A player's own trap doesn't hit them and stays where it is.
 */
void ATurnManager::TriggerTrap(int32 PlayerIndex, AActor* Tile)
{
	const FPlacedTrap* Found = IsValid(Tile) ? PlacedTraps.Find(Tile) : nullptr;
	if (!Found || Found->OwnerIndex == PlayerIndex)
	{
		return;
	}

	// Remove it first: the hit can knock the player out and end the turn.
	const FPlacedTrap Placed = *Found;
	PlacedTraps.Remove(Tile);
	if (IsValid(Placed.Marker))
	{
		Placed.Marker->Destroy();
	}

	AChaosCarnivalPlayerState* Victim = GetBoardPlayerState(PlayerIndex);
	// Not called Owner: that would hide AActor::Owner, which MSVC (Windows) rejects as error C4458.
	AChaosCarnivalPlayerState* TrapOwner = GetBoardPlayerState(Placed.OwnerIndex);
	if (!IsValid(Placed.Trap) || !IsValid(Victim))
	{
		return;
	}

	UE_LOG(LogTemp, Warning, TEXT("Player %d set off player %d's %s on %s."),
		PlayerIndex + 1, Placed.OwnerIndex + 1, *Placed.Trap->Name.ToString(), *Tile->GetName());

	// A shield blocks the trap, which is still used up.
	if (BlockHitWithShield(PlayerIndex))
	{
		return;
	}

	switch (Placed.Trap->Effect)
	{
	case ETrapEffect::Damage:
		if (UHealthComponent* Health = Victim->GetHealthComponent())
		{
			FDamageInfo Hit;
			Hit.Amount = Placed.Trap->Magnitude;
			Hit.SourceType = EDamageSourceType::Trap;
			Hit.DamageCauser = Placed.Marker;
			Hit.InstigatorPlayer = TrapOwner;
			// A knockout is handled by HandlePlayerDied.
			Health->ApplyDamage(Hit);
		}
		break;

	case ETrapEffect::StealTickets:
	{
		UTicketComponent* From = Victim->GetTicketComponent();
		UTicketComponent* To = TrapOwner ? TrapOwner->GetTicketComponent() : nullptr;
		const int32 Stolen = From && To ? FMath::Min(Placed.Trap->Magnitude, From->GetTickets()) : 0;
		if (Stolen > 0 && From->SpendTickets(Stolen))
		{
			To->AddTickets(Stolen);
		}
		break;
	}

	case ETrapEffect::SkipTurn:
		AddSkippedTurns(PlayerIndex, Placed.Trap->Magnitude);
		break;
	}
}

/**
 * Makes a player skip their next turns. The turn order passes over them until they are used up.
 */
void ATurnManager::AddSkippedTurns(int32 PlayerIndex, int32 Turns)
{
	if (!HasAuthority() || Turns <= 0 || PlayerIndex < 0 || PlayerIndex >= PlayerCount)
	{
		return;
	}

	SkippedTurns.FindOrAdd(PlayerIndex) += Turns;
	UE_LOG(LogTemp, Warning, TEXT("Player %d will skip their next %d turn(s)."), PlayerIndex + 1, SkippedTurns[PlayerIndex]);
}

bool ATurnManager::ConsumeSkippedTurn(int32 PlayerIndex)
{
	int32* Turns = SkippedTurns.Find(PlayerIndex);
	if (!Turns || *Turns <= 0)
	{
		return false;
	}

	if (--*Turns == 0)
	{
		SkippedTurns.Remove(PlayerIndex);
	}
	UE_LOG(LogTemp, Warning, TEXT("Player %d skips this turn."), PlayerIndex + 1);
	return true;
}

/**
 * Hits a rival with a weapon: damage, tickets stolen for the user, or pushed back along the board.
 */
void ATurnManager::ApplyWeaponEffect(int32 UserIndex, const UWeaponItemDefinition& Weapon, AChaosCarnivalPlayerState* Victim)
{
	AChaosCarnivalPlayerState* User = GetBoardPlayerState(UserIndex);
	if (!IsValid(Victim) || !IsValid(User) || BlockHitWithShield(Victim->BoardPlayerIndex))
	{
		return;
	}

	switch (Weapon.Effect)
	{
	case EWeaponEffect::Damage:
		if (UHealthComponent* Health = Victim->GetHealthComponent())
		{
			FDamageInfo Hit;
			Hit.Amount = Weapon.Magnitude;
			Hit.SourceType = EDamageSourceType::Weapon;
			Hit.InstigatorPlayer = User;
			// A knockout is handled by HandlePlayerDied.
			const int32 Dealt = Health->ApplyDamage(Hit);
			UE_LOG(LogTemp, Warning, TEXT("Player %d took %d damage."), Victim->BoardPlayerIndex + 1, Dealt);
		}
		break;

	case EWeaponEffect::StealTickets:
	{
		UTicketComponent* From = Victim->GetTicketComponent();
		UTicketComponent* To = User->GetTicketComponent();
		// Take what the rival has, up to the weapon's amount.
		const int32 Stolen = From && To ? FMath::Min(Weapon.Magnitude, From->GetTickets()) : 0;
		if (Stolen > 0 && From->SpendTickets(Stolen))
		{
			To->AddTickets(Stolen);
		}
		UE_LOG(LogTemp, Warning, TEXT("Player %d stole %d tickets from player %d."),
			UserIndex + 1, Stolen, Victim->BoardPlayerIndex + 1);
		break;
	}

	case EWeaponEffect::PushBack:
		PushPlayerBack(Victim->BoardPlayerIndex, Weapon.Magnitude);
		break;
	}
}

/**
 * Moves a player Steps tiles back along the board, stopping at the start. Where paths merge, one of the
 * paths leading in is picked at random.
 */
void ATurnManager::PushPlayerBack(int32 PlayerIndex, int32 Steps)
{
	AChaosCarnivalPlayerState* PS = GetBoardPlayerState(PlayerIndex);
	AActor* const StartingTile = PS ? PS->CurrentTile.Get() : nullptr;
	if (!IsValid(StartingTile))
	{
		return;
	}

	// Tiles only link forward, so look for the tiles that lead to the current one.
	TArray<AActor*> AllTiles;
	UGameplayStatics::GetAllActorsOfClass(this, StartingTile->GetClass(), AllTiles);
	AActor* Tile = StartingTile;
	int32 Moved = 0;
	for (; Moved < Steps && Tile != StartTile; ++Moved)
	{
		TArray<AActor*> Previous;
		for (AActor* Candidate : AllTiles)
		{
			if (FBoardTileLinks::GetNextTiles(Candidate).Contains(Tile))
			{
				Previous.Add(Candidate);
			}
		}
		if (Previous.IsEmpty())
		{
			break;
		}
		Tile = Previous[FMath::RandHelper(Previous.Num())];
	}

	if (Tile == StartingTile)
	{
		return;
	}

	PS->CurrentTile = Tile;
	PS->ForceNetUpdate();

	// Same spot on the tile as in normal movement. Moved through the board component so every machine sees it.
	APawn* Pawn = RegisteredPlayers.IsValidIndex(PlayerIndex) && IsValid(RegisteredPlayers[PlayerIndex])
		? RegisteredPlayers[PlayerIndex]->GetPawn()
		: nullptr;
	if (IsValid(Pawn))
	{
		const FVector Location = Tile->GetActorLocation() + FVector(
			(PlayerIndex % 2 == 0 ? -50.0f : 50.0f),
			(PlayerIndex < 2 ? -50.0f : 50.0f),
			PawnHeightOffset
		);
		if (UBoardPawnMovementComponent* Movement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>())
		{
			Movement->StartTravel(Location, 0.05f);
			Movement->StopTravel(true);
		}
		else
		{
			Pawn->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("Player %d was pushed back %d tiles to %s."), PlayerIndex + 1, Moved, *Tile->GetName());
}
