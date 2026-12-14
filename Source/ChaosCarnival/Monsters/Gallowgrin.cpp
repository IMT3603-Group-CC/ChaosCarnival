#include "Monsters/BoardMonster.h"
#include "Monsters/BoardMonsterManager.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "TurnSystem/TurnManager.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/Health/HealthComponent.h"
#include "Components/PointLightComponent.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"

AGallowgrin::AGallowgrin()
{
	MonsterName = NSLOCTEXT("Monsters", "Gallowgrin", "Gallowgrin");
	ConfigureArt(TEXT("Gallowgrin"), TEXT("Gallowgrin"), TEXT("_Stride"), TEXT("_Bite"), nullptr);
	Aura->SetLightColor(FLinearColor(1.f, .08f, .025f));
}

void AGallowgrin::Initialize(ABoardMonsterManager& Board, AActor* Tile, int32 Player)
{
	Health = FMath::Max(1, Board.HunterHealth);
	Super::Initialize(Board, Tile, Player);
}

FText AGallowgrin::Status() const
{
	if (TargetIndex == INDEX_NONE)
		return FText::Format(
		    NSLOCTEXT("Monsters", "HunterSearching", "Gallowgrin  ·  {0} HP  ·  Searching for a player"), Health);
	return FText::Format(
	    NSLOCTEXT("Monsters", "HunterStatus",
	              "Gallowgrin  ·  {0} HP  ·  Hunting {1}  ·  F to strike from an adjacent tile during item choice"),
	    Health, GetTargetLabel());
}

bool AGallowgrin::CanFinishHunt() const
{
	if (State != EMonsterState::Searching || AttackWait > 0 || !Manager->IsStandingPlayer(TargetIndex))
		return false;
	AActor* Goal = Manager->Turns->GetBoardPlayerState(TargetIndex)->CurrentTile;
	return Manager->Routes(CurrentTile, nullptr, true, Goal).Parent.Contains(Goal);
}

void AGallowgrin::Act()
{
	StepsLeft = FMath::Max(1, Manager->HuntStepsPerLanding);
	AttackWait = FMath::Max(0, AttackWait - 1);
	// Leave time for the spawn tell on the first landing.
	Wait(State == EMonsterState::Spawning ? .65f : .12f);
}

void AGallowgrin::Retarget()
{
	int32 BestDistance = MAX_int32;
	TargetIndex = INDEX_NONE;
	for (int32 I = 0; I < Manager->Turns->GetPlayerCount(); ++I)
	{
		if (!Manager->IsStandingPlayer(I))
			continue;
		AActor* Tile = Manager->Turns->GetBoardPlayerState(I)->CurrentTile;
		const auto Reach = Manager->Routes(CurrentTile, nullptr, true, Tile);
		if (const int32* Distance = Reach.Distance.Find(Tile); Distance && *Distance < BestDistance)
		{
			TargetIndex = I;
			BestDistance = *Distance;
		}
	}
	UpdateStatus();
	ForceNetUpdate();
}

void AGallowgrin::Think()
{
	if (!Manager || Manager->ActiveMonster != this)
		return;
	if (State == EMonsterState::Attacking)
	{
		SetState(EMonsterState::Searching);
		Manager->FinishAction();
		return;
	}
	if (!Manager->IsStandingPlayer(TargetIndex))
		Retarget();
	auto* Target = Manager->Turns->GetBoardPlayerState(TargetIndex);
	if (Target && CurrentTile == Target->CurrentTile && AttackWait == 0)
	{
		if (const APawn* Pawn = Target->GetPawn(); IsValid(Pawn))
		{
			SetActorRotation(FRotator(0, Pawn->GetActorRotation().Yaw, 0));
			// Publish the bite facing through the same travel state that positioned the hunter.
			Movement->StopTravel(false);
		}
		SetState(EMonsterState::Attacking);
		AttackWait = FMath::Max(1, Manager->AttackEveryLandings);
		MulticastCue(true, false, .7f);
		FDamageInfo Damage;
		Damage.Amount = FMath::Max(1, Manager->HunterDamage);
		Damage.SourceType = EDamageSourceType::Event;
		Damage.DamageCauser = this;
		Manager->Notify(FText::Format(NSLOCTEXT("Monsters", "Bite", "Gallowgrin hits {0} for {1} HP!"),
		                              FText::FromString(Target->GetPlayerName()), Damage.Amount));
		Target->GetHealthComponent()->ApplyDamage(Damage);
		// Applying damage can end the turn or match synchronously.
		if (IsValid(this) && Manager->ActiveMonster == this && State == EMonsterState::Attacking)
			Wait(.44f);
		return;
	}
	if (Target && StepsLeft > 0)
	{
		auto Route = Manager->Routes(CurrentTile, nullptr, true, Target->CurrentTile);
		if (AActor* Next = Route.NextStep(Target->CurrentTile))
		{
			--StepsLeft;
			SetState(EMonsterState::Pursuing);
			const float Length = FVector::Distance(CurrentTile->GetActorLocation(), Next->GetActorLocation());
			MoveTo(Next, FMath::Max(.05f, Length / FMath::Max(1.f, Manager->HunterSpeed)));
			return;
		}
	}
	SetState(EMonsterState::Searching);
	Manager->FinishAction();
}

bool AGallowgrin::HitBy(int32 Player, int32 Round)
{
	if (!HasAuthority() || !Manager->IsStandingPlayer(Player) || LastStrikeRound.FindRef(Player) == Round)
		return false;
	// Strikes can cross a one-way link in either direction, even though pursuit follows outgoing links only.
	auto* From = Manager->Turns->GetBoardPlayerState(Player)->CurrentTile.Get();
	if (From != CurrentTile && !Manager->Neighbors(From).Contains(CurrentTile) &&
	    !Manager->Neighbors(CurrentTile).Contains(From))
		return false;
	LastStrikeRound.Add(Player, Round);
	Health = FMath::Max(0, Health - FMath::Max(1, Manager->PlayerStrikeDamage));
	MulticastCue(true, true, 1.3f);
	UpdateStatus();
	ForceNetUpdate();
	if (Health == 0)
		Defeat();
	return true;
}

void AGallowgrin::Defeat()
{
	if (!HasAuthority() || !Manager || !Manager->Monsters.Contains(this))
		return;
	Health = 0;
	Interrupt();
	SetState(EMonsterState::Defeated);
	Manager->Notify(NSLOCTEXT("Monsters", "Defeated", "Gallowgrin has been defeated."));
	Manager->Retire(*this);
	// The encounter ends immediately; peers can finish the death animation.
	GetWorldTimerManager().SetTimer(Timer, this, &ABoardMonster::Withdraw, .5f, false);
}

void AGallowgrin::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGallowgrin, Health);
}
