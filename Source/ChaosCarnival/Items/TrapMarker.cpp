#include "Items/TrapMarker.h"
#include "Items/TrapItemDefinition.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Net/UnrealNetwork.h"

ATrapMarker::ATrapMarker()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	// Players far from the trap on the board still see it.
	bAlwaysRelevant = true;

	Model = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Model"));
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Model->SetGenerateOverlapEvents(false);
	RootComponent = Model;
}

void ATrapMarker::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATrapMarker, Trap);
	DOREPLIFETIME(ATrapMarker, bGoneOff);
}

void ATrapMarker::SetTrap(UTrapItemDefinition* InTrap)
{
	if (!HasAuthority())
	{
		return;
	}
	Trap = InTrap;
	OnRep_Trap();
	ForceNetUpdate();
}

void ATrapMarker::GoOff()
{
	if (!HasAuthority() || bGoneOff)
	{
		return;
	}
	bGoneOff = true;
	OnRep_GoneOff();
	ForceNetUpdate();

	const UAnimSequence* Animation = Trap ? Trap->TriggerAnimation.LoadSynchronous() : nullptr;
	SetLifeSpan((Animation ? Animation->GetPlayLength() : 0.f) + LingerSeconds);
}

void ATrapMarker::OnRep_Trap()
{
	if (!Trap)
	{
		return;
	}
	Model->SetSkeletalMeshAsset(Trap->TriggerModel.LoadSynchronous());
	// Held on the first frame, the trap armed and waiting, until it goes off.
	if (UAnimSequence* Animation = Trap->TriggerAnimation.LoadSynchronous())
	{
		Model->PlayAnimation(Animation, false);
		Model->Stop();
	}
	if (bGoneOff)
	{
		OnRep_GoneOff();
	}
}

void ATrapMarker::OnRep_GoneOff()
{
	if (bGoneOff && Model->GetSkeletalMeshAsset())
	{
		Model->Play(false);
	}
}
