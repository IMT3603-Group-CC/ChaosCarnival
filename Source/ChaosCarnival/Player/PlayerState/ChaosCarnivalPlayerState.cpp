#include "ChaosCarnivalPlayerState.h"
#include "Audio/GameSounds.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Player/Health/HealthComponent.h"
#include "Net/UnrealNetwork.h"
#include "Player/PlayerStatus/PlayerStatusComponent.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "Player/PlayerCharacterAnimComponent.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"

/**
 * @brief Creates one component per feature for this player.
 */
AChaosCarnivalPlayerState::AChaosCarnivalPlayerState()
{
	TicketComponent = CreateDefaultSubobject<UTicketComponent>(TEXT("TicketComponent"));
	JokerCardComponent = CreateDefaultSubobject<UJokerCardComponent>(TEXT("JokerCardComponent"));
	HealthComponent = CreateDefaultSubobject<UHealthComponent>(TEXT("HealthComponent"));
	PlayerStatusComponent = CreateDefaultSubobject<UPlayerStatusComponent>(TEXT("PlayerStatusComponent"));
}

/**
 * @brief Copies all components to the new PlayerState during seamless travel.
 * @param PlayerState The new PlayerState in the next level.
 */
void AChaosCarnivalPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	AChaosCarnivalPlayerState* NewPS = Cast<AChaosCarnivalPlayerState>(PlayerState);
	if (!NewPS) return;

	if (TicketComponent && NewPS->TicketComponent)
	{
		NewPS->TicketComponent->CopyFrom(*TicketComponent);
	}
	if (JokerCardComponent && NewPS->JokerCardComponent)
	{
		NewPS->JokerCardComponent->CopyFrom(*JokerCardComponent);
	}
	if (HealthComponent && NewPS->HealthComponent)
	{
		NewPS->HealthComponent->CopyFrom(*HealthComponent);
	}
	if (PlayerStatusComponent && NewPS->PlayerStatusComponent)
	{
		NewPS->PlayerStatusComponent->CopyFrom(*PlayerStatusComponent);
	}
	NewPS->SetCharacterIndex(CharacterIndex);
}

void AChaosCarnivalPlayerState::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	OnPawnSet.AddUniqueDynamic(this, &AChaosCarnivalPlayerState::HandlePawnSet);
	if (HealthComponent)
	{
		HealthComponent->OnHealthChanged.AddUniqueDynamic(this, &AChaosCarnivalPlayerState::HandleHealthChanged);
		HealthComponent->OnDied.AddUniqueDynamic(this, &AChaosCarnivalPlayerState::HandleDied);
	}
}

void AChaosCarnivalPlayerState::HandleHealthChanged(int32 NewHealth, int32 MaxHealth, int32 Delta)
{
	if (Delta < 0 && NewHealth > 0)
	{
		UGameSounds::Play(this, UGameSounds::Get().Hurt);
	}
}

void AChaosCarnivalPlayerState::HandleDied(AActor* DeadActor)
{
	UGameSounds::Play(this, UGameSounds::Get().Eliminated);
}

FText AChaosCarnivalPlayerState::GetCharacterName() const
{
	const FPlayerCharacterOption* Character = UChaosCarnivalSettings::GetPlayerCharacter(CharacterIndex);
	return Character ? Character->DisplayName : FText::GetEmpty();
}

FPlayerCharacterOption AChaosCarnivalPlayerState::GetCharacter() const
{
	const FPlayerCharacterOption* Character = UChaosCarnivalSettings::GetPlayerCharacter(CharacterIndex);
	return Character ? *Character : FPlayerCharacterOption();
}

void AChaosCarnivalPlayerState::SetCharacterIndex(int32 NewCharacterIndex)
{
	if (!HasAuthority() || CharacterIndex == NewCharacterIndex) return;
	CharacterIndex = NewCharacterIndex;
	ForceNetUpdate();
	// The server does not get OnRep calls, so show the character on its own copy straight away.
	OnRep_CharacterIndex();
}

void AChaosCarnivalPlayerState::OnRep_CharacterIndex()
{
	ApplyCharacterToPawn(GetPawn());
}

void AChaosCarnivalPlayerState::HandlePawnSet(APlayerState* Player, APawn* NewPawn, APawn* OldPawn)
{
	ApplyCharacterToPawn(NewPawn);
}

/**
 * @brief Swaps the pawn's model for the player's character and plays the character's own animations.
 * Board pawns get the idle and moving animations through their board movement component;
 * other pawns, like the minigame pawns, get them, the run and the push through a UPlayerCharacterAnimComponent
 * that follows their speed.
 */
void AChaosCarnivalPlayerState::ApplyCharacterToPawn(APawn* Pawn) const
{
	const FPlayerCharacterOption* Character = UChaosCarnivalSettings::GetPlayerCharacter(CharacterIndex);
	const ACharacter* PawnCharacter = Cast<ACharacter>(Pawn);
	USkeletalMeshComponent* MeshComponent = PawnCharacter ? PawnCharacter->GetMesh() : nullptr;
	if (!Character || !MeshComponent)
	{
		return;
	}
	// An Anim Blueprint is made for one skeleton, so a pawn that uses one keeps its own model.
	if (MeshComponent->GetAnimationMode() == EAnimationMode::AnimationBlueprint && MeshComponent->GetAnimClass())
	{
		return;
	}

	USkeletalMesh* Mesh = Character->Mesh.LoadSynchronous();
	if (!Mesh)
	{
		UE_LOG(LogTemp, Warning, TEXT("%s: character %d has no model at %s."),
			*GetPlayerName(), CharacterIndex, *Character->Mesh.ToString());
		return;
	}
	if (MeshComponent->GetSkeletalMeshAsset() != Mesh)
	{
		// The old animation was made for the old skeleton, so stop it before swapping.
		MeshComponent->Stop();
		MeshComponent->SetSkeletalMesh(Mesh, true);
		MeshComponent->EmptyOverrideMaterials();
	}
	// The models face +Y and the pawn faces +X, so turn the model a quarter turn to face where the pawn goes.
	MeshComponent->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));

	UAnimSequence* Idle = Character->IdleAnimation.LoadSynchronous();
	UAnimSequence* Moving = Character->MovingAnimation.LoadSynchronous();
	if (UBoardPawnMovementComponent* BoardMovement = Pawn->FindComponentByClass<UBoardPawnMovementComponent>())
	{
		BoardMovement->SetAnimations(Idle, Moving);
	}
	else
	{
		// Minigame pawns move with CharacterMovement: idle while standing, walk while moving, run while moving fast,
		// and push when they shove. Added on every machine.
		UPlayerCharacterAnimComponent* Animation = Pawn->FindComponentByClass<UPlayerCharacterAnimComponent>();
		if (!Animation)
		{
			Animation = NewObject<UPlayerCharacterAnimComponent>(Pawn);
			Animation->RegisterComponent();
		}
		Animation->SetAnimations(Idle, Moving, Character->RunAnimation.LoadSynchronous(),
			Character->PushAnimation.LoadSynchronous());
	}
}

void AChaosCarnivalPlayerState::GetLifetimeReplicatedProps(
	TArray<FLifetimeProperty>& OutLifetimeProps
) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AChaosCarnivalPlayerState, CurrentTile);
	DOREPLIFETIME(AChaosCarnivalPlayerState, BoardPlayerIndex);
	DOREPLIFETIME(AChaosCarnivalPlayerState, SuspendedRound);
	DOREPLIFETIME(AChaosCarnivalPlayerState, CharacterIndex);
}
