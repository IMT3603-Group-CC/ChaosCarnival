#include "Monsters/BoardMonsterManager.h"
#include "Monsters/BoardMonster.h"
#include "TurnSystem/BoardPathTypes.h"
#include "TurnSystem/TurnManager.h"
#include "Tiles/TileManager.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

DEFINE_LOG_CATEGORY_STATIC(LogBoardMonsters, Log, All);

AActor* FMonsterRoutes::NextStep(AActor* Destination) const
{
	AActor* const* Prev = Parent.Find(Destination);
	while (Prev && *Prev != Destination)
	{
		if (Parent.FindRef(*Prev) == *Prev)
			return Destination;
		Destination = *Prev;
		Prev = Parent.Find(Destination);
	}
	return nullptr;
}

ABoardMonsterManager::ABoardMonsterManager()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	HunterClass = AGallowgrin::StaticClass();
	ChargerClass = AKnellmare::StaticClass();
	BlockerClass = AThornmantle::StaticClass();
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Rescue(
		TEXT("/Game/ChaosCarnavial/Materials/BoardTiles/M_Tile_Rescue.M_Tile_Rescue"));
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> InactiveRescue(
		TEXT("/Game/ChaosCarnavial/Materials/BoardTiles/M_Tile_Rescue_Inactive.M_Tile_Rescue_Inactive"));
	RescueMaterial = Rescue.Object;
	InactiveRescueMaterial = InactiveRescue.Object;
}

void ABoardMonsterManager::BeginPlay()
{
	Super::BeginPlay();
	RefreshMonsters();
}

bool ABoardMonsterManager::HasGallowgrin() const
{
	return Monsters.ContainsByPredicate([](const ABoardMonster* Monster)
	{
		return IsValid(Monster) && Monster->IsA<AGallowgrin>();
	});
}

void ABoardMonsterManager::RefreshMonsters()
{
	UMaterialInterface* Material = HasGallowgrin() ? RescueMaterial : InactiveRescueMaterial;
	for (AActor* Tile : RescueTiles)
	{
		if (!IsValid(Tile) || !Material) continue;
		if (auto* Mesh = Tile->FindComponentByClass<UStaticMeshComponent>())
			Mesh->SetMaterial(0, Material);
	}
	RefreshStatus();
}

void ABoardMonsterManager::Connect(ATurnManager* Board, ATileManager* Tiles)
{
	if (!HasAuthority() || !Board)
		return;
	ResetMonsters(false);
	Turns = Board;
	Board->MonsterManager = this;
	TileManager = Tiles;
	Turns->OnPlayerEliminated.AddUniqueDynamic(this, &ThisClass::PlayerOut);
}

void ABoardMonsterManager::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABoardMonsterManager, ActiveMonster);
	DOREPLIFETIME(ABoardMonsterManager, Monsters);
	DOREPLIFETIME(ABoardMonsterManager, BlockedTiles);
}

bool ABoardMonsterManager::IsStandingPlayer(int32 Index) const
{
	auto* PS = Turns ? Turns->GetBoardPlayerState(Index) : nullptr;
	return IsValid(PS) && IsValid(PS->CurrentTile) && !Turns->IsPlayerEliminated(Index) && !PS->IsSpectator() &&
	       IsValid(Turns->RegisteredPlayers[Index]->GetPawn());
}

bool ABoardMonsterManager::Occupied(AActor* Tile) const
{
	for (int32 I = 0; Turns && I < Turns->GetPlayerCount(); ++I)
	{
		// Even an eliminated pawn can still be standing on the board.
		auto* PS = Turns->GetBoardPlayerState(I);
		if (PS && PS->CurrentTile == Tile && IsValid(Turns->RegisteredPlayers[I]->GetPawn()))
			return true;
	}
	return false;
}

TArray<AActor*> ABoardMonsterManager::Neighbors(AActor* Tile) const
{
	if (TileManager && TileManager->IsPortalEntrance(Tile))
		return FBoardTileLinks::IsWalkable(TileManager->Portal.ExitTile) ? TArray<AActor*>{TileManager->Portal.ExitTile}
		                                                                 : TArray<AActor*>{};
	return FBoardTileLinks::GetNextTiles(Tile);
}

FMonsterRoutes ABoardMonsterManager::Routes(AActor* From, AActor* Exclude, bool AvoidPlayers, AActor* Goal) const
{
	FMonsterRoutes Result;
	if (!FBoardTileLinks::IsWalkable(From) || From == Exclude)
		return Result;
	Result.Tiles.Add(From);
	Result.Parent.Add(From, From);
	Result.Distance.Add(From, 0);
	for (int32 I = 0; I < Result.Tiles.Num(); ++I)
	{
		AActor* Here = Result.Tiles[I];
		if (Here == Goal)
			break;
		for (AActor* Tile : Neighbors(Here))
		{
			if (!FBoardTileLinks::IsWalkable(Tile) || Tile == Exclude || Result.Parent.Contains(Tile) ||
			    (AvoidPlayers && Tile != Goal && Occupied(Tile)))
				continue;
			Result.Parent.Add(Tile, Here);
			Result.Distance.Add(Tile, Result.Distance.FindChecked(Here) + 1);
			Result.Tiles.Add(Tile);
		}
	}
	return Result;
}

bool ABoardMonsterManager::HasMonsterAt(AActor* Tile, const ABoardMonster* Ignore) const
{
	for (const ABoardMonster* Monster : Monsters)
		if (IsValid(Monster) && Monster != Ignore && Monster->CurrentTile == Tile)
			return true;
	return false;
}

bool ABoardMonsterManager::SafeToBlock(AActor* Candidate, const ABoardMonster* Blocker) const
{
	if (!Turns || !FBoardTileLinks::IsWalkable(Candidate) || Occupied(Candidate) || Candidate == Turns->StartTile ||
	    RescueTiles.Contains(Candidate) || !BlockableTiles.Contains(Candidate) || HasMonsterAt(Candidate, Blocker))
		return false;
	const auto Map = Routes(Turns->StartTile);
	if (!Map.Parent.Contains(Candidate))
		return false;
	// Check every live player's routes and future routes from the start, including forced portals.
	TSet<AActor*> Origins{Turns->StartTile};
	for (int32 I = 0; I < Turns->GetPlayerCount(); ++I)
		if (IsStandingPlayer(I))
			Origins.Add(Turns->GetBoardPlayerState(I)->CurrentTile);
	for (AActor* From : Origins)
	{
		const auto Before = Routes(From);
		const auto After = Routes(From, Candidate);
		for (AActor* Tile : Before.Tiles)
		{
			const bool Essential =
			    Tile == Turns->StartTile || RescueTiles.Contains(Tile) || Tile->ActorHasTag(Turns->GetShopTileTag()) ||
			    Tile->ActorHasTag(TileManager ? TileManager->MinigameTileTag : FName(TEXT("MinigameTile"))) ||
			    (TileManager && (Tile == TileManager->Portal.EntranceTile || Tile == TileManager->Portal.ExitTile));
			if (Essential && !After.Parent.Contains(Tile))
				return false;
		}
		for (AActor* Tile : After.Tiles)
		{
			if (TileManager && TileManager->IsPortalEntrance(Tile))
				continue;
			auto Next = FBoardTileLinks::GetNextTiles(Tile);
			if (Next.Num() == 1 && Next[0] == Candidate)
				return false;
		}
	}
	return true;
}

AActor* ABoardMonsterManager::PickBlockTile() const
{
	TArray<AActor*> Safe;
	for (AActor* Tile : BlockableTiles)
		if (SafeToBlock(Tile))
			Safe.AddUnique(Tile);
	return Safe.IsEmpty() ? nullptr : Safe[FMath::RandHelper(Safe.Num())];
}

AActor* ABoardMonsterManager::PickSpawn(AActor* Goal, bool Charger) const
{
	const auto Map = Routes(Turns->StartTile);
	TArray<AActor*> ShortRunUps;
	TArray<AActor*> WaitingTiles;
	auto Pick = [&](const auto& Pool) -> AActor*
	{
		TArray<AActor*> Choices;
		for (AActor* Tile : Pool)
		{
			if (Tile == Goal || !Map.Parent.Contains(Tile) || Occupied(Tile) || HasMonsterAt(Tile) ||
			    (TileManager && TileManager->IsPortalEntrance(Tile)))
				continue;
			auto Path = Routes(Tile, nullptr, true, Goal);
			if (!Path.Parent.Contains(Goal))
			{
				if (!Charger || Routes(Tile, nullptr, false, Goal).Parent.Contains(Goal))
					WaitingTiles.AddUnique(Tile);
				continue;
			}
			if (Charger)
			{
				float Length = 0;
				for (AActor* To = Goal; To != Tile; To = Path.Parent.FindChecked(To))
					Length +=
					    FVector::Distance(To->GetActorLocation(), Path.Parent.FindChecked(To)->GetActorLocation());
				if (Length < ChargeDistance)
				{
					ShortRunUps.AddUnique(Tile);
					continue;
				}
			}
			Choices.Add(Tile);
		}
		return Choices.IsEmpty() ? nullptr : Choices[FMath::RandHelper(Choices.Num())];
	};
	if (AActor* Configured = Pick(SpawnTiles))
		return Configured;
	if (AActor* Tile = Pick(Map.Tiles))
		return Tile;
	// Prefer a short clear charge over a route blocked by another player.
	const auto& Fallback = ShortRunUps.IsEmpty() ? WaitingTiles : ShortRunUps;
	return Fallback.IsEmpty() ? nullptr : Fallback[FMath::RandHelper(Fallback.Num())];
}

AActor* ABoardMonsterManager::PickLaunchTile(AActor* From) const
{
	const auto Reach = Routes(From);
	TArray<AActor*> Choices;
	for (AActor* Tile : Reach.Tiles)
	{
		if (Tile != From && Reach.Distance.FindChecked(Tile) <= KnockbackRangeTiles && !Occupied(Tile) &&
		    !ActivationTiles.Contains(Tile) && !(TileManager && TileManager->IsPortalEntrance(Tile)))
			Choices.Add(Tile);
	}
	return Choices.IsEmpty() ? nullptr : Choices[FMath::RandHelper(Choices.Num())];
}

bool ABoardMonsterManager::Activate(AChaosCarnivalPlayerState* Player)
{
	if (bActivating || !ActivationTiles.Contains(Player->CurrentTile))
		return false;
	TGuardValue<bool> Guard(bActivating, true);
	struct FChoice
	{
		UClass* Type;
		float Weight;
	};
	TArray<FChoice, TInlineAllocator<3>> Choices{
		{HunterClass.Get(), GallowgrinWeight}, {ChargerClass.Get(), KnellmareWeight}, {BlockerClass.Get(), ThornmantleWeight}};
	Choices.RemoveAll([](const FChoice& Choice) {
		return !Choice.Type || Choice.Type->HasAnyClassFlags(CLASS_Abstract) || Choice.Weight <= 0;
	});
	if (Choices.IsEmpty()) return false;
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	while (!Choices.IsEmpty())
	{
		double Total = 0;
		for (const FChoice& Choice : Choices) Total += Choice.Weight;
		double Roll = FMath::FRand() * Total;
		int32 Index = 0;
		while (Index + 1 < Choices.Num() && Roll >= Choices[Index].Weight)
		{
			Roll -= Choices[Index].Weight;
			++Index;
		}
		UClass* Type = Choices[Index].Type;
		// If placement fails, roll again among the remaining types so one unavailable monster cannot veto the spawn.
		Choices.RemoveAtSwap(Index);
		AActor* Spawn = Type->IsChildOf(AThornmantle::StaticClass()) ? PickBlockTile()
			: PickSpawn(Player->CurrentTile, Type->IsChildOf(AKnellmare::StaticClass()));
		if (!Spawn) continue;
		auto* Spawned = GetWorld()->SpawnActor<ABoardMonster>(Type, Spawn->GetActorLocation(), FRotator::ZeroRotator, Params);
		if (!Spawned) continue;
		ActiveMonster = Spawned;
		Monsters.Add(Spawned);
		Spawned->OnDestroyed.AddUniqueDynamic(this, &ThisClass::MonsterRemoved);
		Spawned->Initialize(*this, Spawn, Player->BoardPlayerIndex);
		if (SpawnCameraSeconds > 0)
			Spawned->MulticastShowSpawnCamera(GetWorld()->GetTimeSeconds() + SpawnCameraSeconds);
		RefreshMonsters();
		Notify(FText::Format(NSLOCTEXT("Monsters", "Awoke", "{0} awakened {1}!"),
		                     Turns->GetPlayerLabel(Player->BoardPlayerIndex), Spawned->MonsterName));
		ForceNetUpdate();
		return true;
	}
	UE_LOG(LogBoardMonsters, Warning, TEXT("No enabled monster could spawn on landing at %s"), *Player->CurrentTile->GetName());
	Notify(NSLOCTEXT("Monsters", "NoRoute", "The monster could not enter the board."));
	return false;
}

bool ABoardMonsterManager::StartLanding(AChaosCarnivalPlayerState* Player)
{
	if (!HasAuthority() || !Turns || bActivating || Turns->GetCurrentPhase() != ETurnPhase::ResolvingTile || !IsValid(Player) ||
	    !IsValid(Player->CurrentTile) || !Turns->IsActivePlayer(Player->BoardPlayerIndex) || bActionPending)
		return false;
	Activate(Player);
	// Pop newest first so the revealed monster acts while its spawn camera is on screen.
	for (ABoardMonster* Monster : Monsters)
		if (IsValid(Monster) && Monster->State != EMonsterState::Blocking)
			PendingActions.Add(Monster);
	return BeginQueuedActions(FSimpleDelegate::CreateUObject(Turns.Get(), &ATurnManager::ResolveBoardLanding,
	                                                         TWeakObjectPtr<AActor>(Player->CurrentTile.Get())));
}

bool ABoardMonsterManager::FinishPendingAttacks(FSimpleDelegate OnFinished)
{
	if (!HasAuthority() || !Turns) return false;
	if (bActionPending)
	{
		// A bite can eliminate the active player. Finish the queue before passing the turn.
		AfterActions = MoveTemp(OnFinished);
		return true;
	}
	for (ABoardMonster* Monster : Monsters)
	{
		if (!IsValid(Monster)) continue;
		const auto* Hunter = Cast<AGallowgrin>(Monster);
		if ((Monster->IsA<AKnellmare>() && Monster->State == EMonsterState::LiningUp) ||
		    (Hunter && Hunter->CanFinishHunt()))
			PendingActions.Add(Monster);
	}
	return BeginQueuedActions(MoveTemp(OnFinished));
}

bool ABoardMonsterManager::BeginQueuedActions(FSimpleDelegate OnFinished)
{
	if (PendingActions.IsEmpty()) return false;
	AfterActions = MoveTemp(OnFinished);
	bActionPending = true;
	Turns->SetPhase(ETurnPhase::MonsterActing);
	FinishAction();
	return true;
}

void ABoardMonsterManager::FinishAction()
{
	if (!bActionPending)
		return;
	while (!PendingActions.IsEmpty())
	{
		if (ABoardMonster* Next = PendingActions.Pop().Get(); Next && Monsters.Contains(Next))
		{
			ActiveMonster = Next;
			ForceNetUpdate();
			Next->Act();
			return;
		}
	}
	ActiveMonster = Monsters.IsEmpty() ? nullptr : Monsters.Last().Get();
	// Resuming the turn can start another queue immediately. Release this queue before calling back.
	bActionPending = false;
	FSimpleDelegate Resume = MoveTemp(AfterActions);
	if (Turns && Turns->GetCurrentPhase() == ETurnPhase::MonsterActing)
	{
		Turns->SetPhase(ETurnPhase::ResolvingTile);
		Resume.ExecuteIfBound();
	}
}

void ABoardMonsterManager::InterruptAction()
{
	if (!bActionPending)
		return;
	bActionPending = false;
	AfterActions.Unbind();
	PendingActions.Reset();
	if (ActiveMonster)
		ActiveMonster->Interrupt();
}

void ABoardMonsterManager::ReachedTile(AActor* Tile)
{
	if (!HasAuthority() || !RescueTiles.Contains(Tile) || !HasGallowgrin()) return;
	// Defeat removes each hunter from Monsters during the loop.
	const auto Present = Monsters;
	for (ABoardMonster* Monster : Present)
		if (auto* Hunter = Cast<AGallowgrin>(Monster))
			Hunter->Defeat();
}

void ABoardMonsterManager::CompleteRound(int32 Round)
{
	if (!HasAuthority()) return;
	const auto Present = Monsters;
	for (ABoardMonster* Monster : Present)
		if (IsValid(Monster)) Monster->RoundEnded(Round);
}

void ABoardMonsterManager::PlayerOut(int32 Index)
{
	for (ABoardMonster* Monster : Monsters)
		if (auto* Hunter = Cast<AGallowgrin>(Monster); Hunter && Hunter->TargetIndex == Index)
			Hunter->Retarget();
}

bool ABoardMonsterManager::Strike(APlayerController* PC, ABoardMonster* Expected, int32 Round)
{
	auto* PS = PC ? PC->GetPlayerState<AChaosCarnivalPlayerState>() : nullptr;
	auto* Hunter = Cast<AGallowgrin>(Expected);
	return HasAuthority() && Turns && PS && IsValid(Hunter) && Monsters.Contains(Hunter) &&
	       Turns->GetCurrentPhase() == ETurnPhase::ItemChoice && Turns->GetRoundNumber() == Round &&
	       Turns->IsActivePlayer(PS->BoardPlayerIndex) && Turns->GetBoardPlayerState(PS->BoardPlayerIndex) == PS &&
	       Hunter->HitBy(PS->BoardPlayerIndex, Round);
}

void ABoardMonsterManager::Notify(const FText& Message)
{
	UE_LOG(LogBoardMonsters, Log, TEXT("%s"), *Message.ToString());
	if (Turns)
		Turns->ReportSabotage(nullptr, nullptr, Message, true);
}

void ABoardMonsterManager::SetTileBlocked(AActor* Tile, bool bBlocked)
{
	if (bBlocked)
		BlockedTiles.AddUnique(Tile);
	else
		BlockedTiles.RemoveSingle(Tile);
	OnRep_BlockedTiles();
	ForceNetUpdate();
}

void ABoardMonsterManager::OnRep_BlockedTiles()
{
	for (const auto& Previous : AppliedBlocks)
		if (AActor* Tile = Previous.Get(); Tile && !BlockedTiles.Contains(Tile))
			Tile->Tags.Remove(FBoardTileLinks::ThornBlockTag);
	AppliedBlocks.Reset();
	for (AActor* Tile : BlockedTiles)
		if (IsValid(Tile))
		{
			Tile->Tags.AddUnique(FBoardTileLinks::ThornBlockTag);
			AppliedBlocks.Add(Tile);
		}
	if (GetWorld())
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			if (auto* PC = Cast<AChaosCarnivalPlayerController>(It->Get()))
				PC->InvalidateBoardPathCache();
}

void ABoardMonsterManager::Retire(ABoardMonster& Monster)
{
	if (!Monsters.RemoveSingle(&Monster))
		return;
	if (Monster.IsA<AThornmantle>() && BlockedTiles.Contains(Monster.CurrentTile))
		SetTileBlocked(Monster.CurrentTile, false);
	if (ActiveMonster == &Monster)
	{
		ActiveMonster = Monsters.IsEmpty() ? nullptr : Monsters.Last().Get();
		FinishAction();
	}
	RefreshMonsters();
	ForceNetUpdate();
}

void ABoardMonsterManager::MonsterRemoved(AActor* Monster)
{
	if (auto* Removed = Cast<ABoardMonster>(Monster))
		Retire(*Removed);
}

void ABoardMonsterManager::ResetMonsters(bool bResumeLanding)
{
	if (!HasAuthority())
		return;
	ActiveMonster = nullptr;
	Monsters.Reset();
	PendingActions.Reset();
	// Include defeated actors still playing their exit animation when a match ends or restarts.
	for (TActorIterator<ABoardMonster> It(GetWorld()); It; ++It)
		if (It->GetOwner() == this)
			It->Destroy();
	BlockedTiles.Reset();
	OnRep_BlockedTiles();
	ForceNetUpdate();
	RefreshMonsters();
	if (bResumeLanding)
		FinishAction();
	bActionPending = false;
	AfterActions.Unbind();
}

void ABoardMonsterManager::EndPlay(const EEndPlayReason::Type Reason)
{
	if (HasAuthority())
		ResetMonsters(Reason == EEndPlayReason::Destroyed);
	else
	{
		BlockedTiles.Reset();
		OnRep_BlockedTiles();
	}
	Super::EndPlay(Reason);
}
