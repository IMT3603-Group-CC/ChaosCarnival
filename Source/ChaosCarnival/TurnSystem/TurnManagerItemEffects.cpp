#include "TurnManager.h"
#include "Audio/GameSounds.h"
#include "Monsters/BoardMonsterManager.h"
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
#include "Player/ChaosCarnivalPlayerController.h"
#include "Items/TrapMarker.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"

#define LOCTEXT_NAMESPACE "TurnManager"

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
 * Gives the user extra steps on this turn's move, a shield against the next hits, extra spins this turn, or health back.
 */
void ATurnManager::ApplyUtilityEffect(int32 UserIndex, const UUtilityItemDefinition& Utility)
{
	const FText User = GetPlayerLabel(UserIndex);
	FText Message;
	switch (Utility.Effect)
	{
	case EUtilityEffect::ExtraSteps:
		TurnBonusSteps += Utility.Magnitude;
		Message = FText::Format(LOCTEXT("UsedExtraSteps", "{0} used the {1}: +{2} steps this turn."),
			User, Utility.Name, Utility.Magnitude);
		break;
	case EUtilityEffect::Shield:
		Shields.FindOrAdd(UserIndex) += Utility.Magnitude;
		Message = FText::Format(LOCTEXT("UsedShield", "{0} used the {1}: their next hit is blocked."), User, Utility.Name);
		break;
	case EUtilityEffect::Reroll:
		TurnExtraSpins += Utility.Magnitude;
		Message = FText::Format(
			LOCTEXT("UsedReroll", "{0} used the {1}: they can spin again {2} {2}|plural(one=time,other=times) this turn."),
			User, Utility.Name, Utility.Magnitude);
		break;
	case EUtilityEffect::Heal:
	{
		const AChaosCarnivalPlayerState* PS = GetBoardPlayerState(UserIndex);
		UHealthComponent* Health = PS ? PS->GetHealthComponent() : nullptr;
		// Up to their maximum health.
		const int32 Healed = Health ? Health->Heal(Utility.Magnitude) : 0;
		Message = FText::Format(LOCTEXT("UsedHeal", "{0} used the {1}: +{2} health."), User, Utility.Name, Healed);
		break;
	}
	}
	UE_LOG(LogTemp, Warning, TEXT("Player %d used %s."), UserIndex + 1, *Utility.Name.ToString());
	ReportSabotage(GetBoardPlayerState(UserIndex), nullptr, Message);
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
 * Leaves a trap on a tile until a rival lands there. Shows the trap's TrapActor where the user put it down, if it has one.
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
		Placed.Marker = GetWorld()->SpawnActor<AActor>(MarkerClass, GetTrapDropTransform(OwnerIndex, Trap, *Tile), Spawn);
		if (ATrapMarker* TrapMarker = Cast<ATrapMarker>(Placed.Marker))
		{
			TrapMarker->SetTrap(&Trap);
		}
	}

	UE_LOG(LogTemp, Warning, TEXT("Player %d left a %s on %s."), OwnerIndex + 1, *Trap.Name.ToString(), *Tile->GetName());
	ReportSabotage(GetBoardPlayerState(OwnerIndex), nullptr,
		FText::Format(LOCTEXT("TrapPlaced", "{0} left a {1} on their tile."), GetPlayerLabel(OwnerIndex), Trap.Name));
}

/**
 * The trap shows up where the use action leaves it, so it doesn't jump when the action ends: DropOffset in front of
 * the user's character model. On the tile itself if the user has no character model.
 */
FTransform ATurnManager::GetTrapDropTransform(int32 OwnerIndex, const UTrapItemDefinition& Trap, const AActor& Tile) const
{
	const APlayerController* Player = RegisteredPlayers.IsValidIndex(OwnerIndex) ? RegisteredPlayers[OwnerIndex].Get() : nullptr;
	const ACharacter* Character = IsValid(Player) ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
	const USkeletalMeshComponent* Body = Character ? Character->GetMesh() : nullptr;
	if (!Body || !Body->GetSkeletalMeshAsset())
	{
		return Tile.GetActorTransform();
	}
	const FTransform BodyTransform = Body->GetComponentTransform();
	return FTransform(BodyTransform.GetRotation(), BodyTransform.TransformPosition(Trap.DropOffset), BodyTransform.GetScale3D());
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
	ATrapMarker* TrapMarker = Cast<ATrapMarker>(Placed.Marker);
	if (TrapMarker && bPlayItemActions)
	{
		// Everyone sees it go off. It removes itself afterwards.
		TrapMarker->GoOff();
	}
	else if (IsValid(Placed.Marker))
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

	const FText VictimName = GetPlayerLabel(PlayerIndex);
	const FText OwnerName = GetPlayerLabel(Placed.OwnerIndex);
	const FText& TrapName = Placed.Trap->Name;

	// A shield blocks the trap, which is still used up.
	if (BlockHitWithShield(PlayerIndex))
	{
		ReportSabotage(TrapOwner, Victim, FText::Format(LOCTEXT("TrapBlocked", "{0}'s shield blocked {1}'s {2}."),
			VictimName, OwnerName, TrapName));
		ShowItemHit(Victim, Placed.Trap.Get(), GetShields(PlayerIndex), true);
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
			// Reported before the damage: a knockout ends the turn and is announced after this.
			const int32 Damage = FMath::Min(Placed.Trap->Magnitude, Health->GetHealth());
			ReportSabotage(TrapOwner, Victim, FText::Format(LOCTEXT("TrapDamage", "{0} stepped on {1}'s {2}: -{3} health."),
				VictimName, OwnerName, TrapName, Damage));
			ShowItemHit(Victim, Placed.Trap.Get(), Damage, false);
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
		ReportSabotage(TrapOwner, Victim, FText::Format(
			LOCTEXT("TrapSteal", "{0} stepped on {1}'s {2}: {1} took {3} {3}|plural(one=ticket,other=tickets)."),
			VictimName, OwnerName, TrapName, Stolen));
		ShowItemHit(Victim, Placed.Trap.Get(), Stolen, false);
		break;
	}

	case ETrapEffect::SkipTurn:
		AddSkippedTurns(PlayerIndex, Placed.Trap->Magnitude);
		ReportSabotage(TrapOwner, Victim, Placed.Trap->Magnitude == 1
			? FText::Format(LOCTEXT("TrapSkipOne", "{0} stepped on {1}'s {2} and skips their next turn."),
				VictimName, OwnerName, TrapName)
			: FText::Format(LOCTEXT("TrapSkipMany", "{0} stepped on {1}'s {2} and skips their next {3} turns."),
				VictimName, OwnerName, TrapName, Placed.Trap->Magnitude));
		ShowItemHit(Victim, Placed.Trap.Get(), Placed.Trap->Magnitude, false);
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
	const AChaosCarnivalPlayerState* Player = GetBoardPlayerState(PlayerIndex);
	if (Player && Player->SuspendedRound == RoundNumber) return true;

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
	ReportSabotage(nullptr, GetBoardPlayerState(PlayerIndex),
		FText::Format(LOCTEXT("SkipsTurn", "{0} is stuck and skips this turn."), GetPlayerLabel(PlayerIndex)));
	return true;
}

/**
 * Hits a rival with a weapon: damage, tickets stolen for the user, or pushed back along the board.
 */
void ATurnManager::ApplyWeaponEffect(int32 UserIndex, const UWeaponItemDefinition& Weapon, AChaosCarnivalPlayerState* Victim)
{
	AChaosCarnivalPlayerState* User = GetBoardPlayerState(UserIndex);
	if (!IsValid(Victim) || !IsValid(User))
	{
		return;
	}

	const FText UserName = GetPlayerLabel(UserIndex);
	const FText VictimName = GetPlayerLabel(Victim->BoardPlayerIndex);
	if (BlockHitWithShield(Victim->BoardPlayerIndex))
	{
		ReportSabotage(User, Victim, FText::Format(LOCTEXT("WeaponBlocked", "{0}'s shield blocked {1}'s {2}."),
			VictimName, UserName, Weapon.Name));
		ShowItemHit(Victim, &Weapon, GetShields(Victim->BoardPlayerIndex), true);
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
			// Reported before the damage: a knockout ends the turn and is announced after this.
			const int32 Damage = FMath::Min(Weapon.Magnitude, Health->GetHealth());
			ReportSabotage(User, Victim, FText::Format(LOCTEXT("WeaponDamage", "{0} hit {1} with the {2}: -{3} health."),
				UserName, VictimName, Weapon.Name, Damage));
			ShowItemHit(Victim, &Weapon, Damage, false);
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
		ReportSabotage(User, Victim, FText::Format(
			LOCTEXT("WeaponSteal", "{0} stole {2} {2}|plural(one=ticket,other=tickets) from {1} with the {3}."),
			UserName, VictimName, Stolen, Weapon.Name));
		ShowItemHit(Victim, &Weapon, Stolen, false);
		break;
	}

	case EWeaponEffect::PushBack:
	{
		const int32 Moved = PushPlayerBack(Victim->BoardPlayerIndex, Weapon.Magnitude);
		ReportSabotage(User, Victim, Moved > 0
			? FText::Format(LOCTEXT("WeaponPush", "{0} pushed {1} back {2} {2}|plural(one=tile,other=tiles) with the {3}."),
				UserName, VictimName, Moved, Weapon.Name)
			: FText::Format(LOCTEXT("WeaponPushAtStart", "{0} hit {1} with the {2}, but they're already at the start."),
				UserName, VictimName, Weapon.Name));
		ShowItemHit(Victim, &Weapon, Moved, false);
		break;
	}
	}
}

/**
 * Moves a player Steps tiles back along the board, stopping at the start. Where paths merge, one of the
 * paths leading in is picked at random.
 */
int32 ATurnManager::PushPlayerBack(int32 PlayerIndex, int32 Steps)
{
	AChaosCarnivalPlayerState* PS = GetBoardPlayerState(PlayerIndex);
	AActor* const StartingTile = PS ? PS->CurrentTile.Get() : nullptr;
	if (!IsValid(StartingTile))
	{
		return 0;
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
		return 0;
	}

	LaunchToTile(PlayerIndex, Tile, bPlayItemActions ? KnockBackSecondsPerTile * Moved + 0.3f : 0.0f);
	return Moved;
}

void ATurnManager::LaunchToTile(int32 PlayerIndex, AActor* Tile, float Duration)
{
	auto* PS = GetBoardPlayerState(PlayerIndex);
	if (GetNetMode() == NM_Client || !PS || !FBoardTileLinks::IsWalkable(Tile)) return;
	AActor* StartingTile = PS->CurrentTile;
	TArray<AActor*> AllTiles;
	UGameplayStatics::GetAllActorsOfClass(this, Tile->GetClass(), AllTiles);
	PS->CurrentTile = Tile;
	PS->ForceNetUpdate();

	// The way in for the labels at the next fork: a tile that leads to the new one. None if nothing leads there (the start).
	PS->PreviousTile = nullptr;
	for (AActor* Candidate : AllTiles)
	{
		if (FBoardTileLinks::GetNextTiles(Candidate).Contains(Tile))
		{
			PS->PreviousTile = Candidate;
			break;
		}
	}

	// Knocked back to their spot on the new tile through the board component, so every machine sees the hop.
	// A pawn without one is put there by RefreshTilePositions.
	APawn* Pawn = RegisteredPlayers.IsValidIndex(PlayerIndex) && IsValid(RegisteredPlayers[PlayerIndex])
		? RegisteredPlayers[PlayerIndex]->GetPawn()
		: nullptr;
	if (UBoardPawnMovementComponent* Movement = IsValid(Pawn) ? Pawn->FindComponentByClass<UBoardPawnMovementComponent>() : nullptr)
	{
		Movement->KnockBack(GetTileStandingLocation(Tile, PlayerIndex), Duration);
	}

	RefreshTilePositions(StartingTile);
	RefreshTilePositions(Tile);

	if (MonsterManager) MonsterManager->ReachedTile(Tile);
}

/**
 * Sends the message to every player's machine, where the HUD shows it, and fires OnSabotageReported.
 * By and To let each machine colour the message: red if it hit the local player, green if they caused it.
 */
void ATurnManager::ReportSabotage(AChaosCarnivalPlayerState* By, AChaosCarnivalPlayerState* To, const FText& Message, bool bMonsterMessage)
{
	if (Message.IsEmpty())
	{
		return;
	}

	for (APlayerController* Player : RegisteredPlayers)
	{
		// Players who left (or are leaving right now) can't be sent anything.
		if (!IsValid(Player) || Player->IsActorBeingDestroyed())
		{
			continue;
		}

		if (AChaosCarnivalPlayerController* CarnivalPlayer = Cast<AChaosCarnivalPlayerController>(Player))
		{
			CarnivalPlayer->ClientShowSabotageMessage(By, To, Message, bMonsterMessage);
		}
	}
	OnSabotageReported.Broadcast(By, To, Message);
}

void ATurnManager::PlaySoundForEveryone(const FGameSound& Sound) const
{
	USoundBase* Take = UGameSounds::PickTake(Sound);
	if (!Take)
	{
		return;
	}
	for (APlayerController* Player : RegisteredPlayers)
	{
		if (IsValid(Player) && !Player->IsActorBeingDestroyed())
		{
			Player->ClientPlaySound(Take, Sound.Volume);
		}
	}
}

FText ATurnManager::GetPlayerLabel(int32 PlayerIndex) const
{
	const AChaosCarnivalPlayerState* PS = GetBoardPlayerState(PlayerIndex);
	const FString Name = PS ? PS->GetPlayerName() : FString();
	return Name.IsEmpty()
		? FText::Format(LOCTEXT("PlayerNumber", "Player {0}"), PlayerIndex + 1)
		: FText::FromString(Name);
}

#undef LOCTEXT_NAMESPACE
