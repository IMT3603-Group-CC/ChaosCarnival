#include "Items/ItemActionComponent.h"
#include "Audio/GameSounds.h"
#include "Items/ItemDefinition.h"
#include "Items/TrapItemDefinition.h"
#include "Items/UtilityItemDefinition.h"
#include "Items/WeaponItemDefinition.h"
#include "Movement/BoardPawnMovementComponent.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Character.h"
#include "Sound/SoundBase.h"

namespace
{
	/** About chest height on the carnival characters, from their feet. */
	constexpr float ChestHeight = 110.f;

	/** How long a popping shield takes to swell and vanish. */
	constexpr float PopSeconds = 0.15f;

	/** True if being hit by the item takes tickets: they swirl away instead of bursting out. */
	bool StealsTickets(const UItemDefinition& Item)
	{
		if (const UWeaponItemDefinition* Weapon = Cast<UWeaponItemDefinition>(&Item))
		{
			return Weapon->Effect == EWeaponEffect::StealTickets;
		}
		if (const UTrapItemDefinition* Trap = Cast<UTrapItemDefinition>(&Item))
		{
			return Trap->Effect == ETrapEffect::StealTickets;
		}
		return false;
	}

	bool IsShield(const UItemDefinition& Item)
	{
		const UUtilityItemDefinition* Utility = Cast<UUtilityItemDefinition>(&Item);
		return Utility && Utility->Effect == EUtilityEffect::Shield;
	}

	TArray<UStaticMesh*> LoadMeshes(const TArray<TSoftObjectPtr<UStaticMesh>>& Meshes)
	{
		TArray<UStaticMesh*> Loaded;
		for (const TSoftObjectPtr<UStaticMesh>& Mesh : Meshes)
		{
			if (UStaticMesh* Asset = Mesh.LoadSynchronous())
			{
				Loaded.Add(Asset);
			}
		}
		return Loaded;
	}
}

UItemActionComponent::UItemActionComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(false);
}

UItemActionComponent* UItemActionComponent::FindOrAdd(APawn* Pawn)
{
	if (!IsValid(Pawn))
	{
		return nullptr;
	}
	UItemActionComponent* Action = Pawn->FindComponentByClass<UItemActionComponent>();
	if (!Action)
	{
		Action = NewObject<UItemActionComponent>(Pawn, NAME_None, RF_Transient);
		Action->RegisterComponent();
	}
	return Action;
}

USkeletalMeshComponent* UItemActionComponent::GetBody() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	return Character ? Character->GetMesh() : nullptr;
}

FVector UItemActionComponent::GetChest() const
{
	const USkeletalMeshComponent* Body = GetBody();
	const FVector Feet = Body ? Body->GetComponentLocation() : GetOwner()->GetActorLocation();
	return Feet + FVector(0.f, 0.f, ChestHeight);
}

void UItemActionComponent::PlayUse(const UItemDefinition& Item, const AActor* FaceTowards)
{
	USkeletalMeshComponent* Body = GetBody();
	if (!Body)
	{
		return;
	}
	// A new action replaces one that is still playing.
	if (IsPlayingUse())
	{
		EndUse();
	}

	// Turn from where the body faces without a turn, which is where it faces unless it is still turning back.
	if (FMath::IsNearlyZero(TurnYaw))
	{
		BodyRotation = Body->GetRelativeRotation();
	}
	TargetTurnYaw = 0.f;
	if (FaceTowards)
	{
		const FVector ToTarget = FaceTowards->GetActorLocation() - GetOwner()->GetActorLocation();
		if (!ToTarget.IsNearlyZero())
		{
			TargetTurnYaw = FRotator::NormalizeAxis(ToTarget.Rotation().Yaw - GetOwner()->GetActorRotation().Yaw);
		}
	}

	const FItemAction& Action = Item.UseAction;
	if (UAnimSequence* Animation = Action.CharacterAnimation.LoadSynchronous())
	{
		// Board pawns go back to their idle by themselves afterwards.
		if (UBoardPawnMovementComponent* Movement = GetOwner()->FindComponentByClass<UBoardPawnMovementComponent>())
		{
			Movement->PlayOneShot(Animation);
			bPlayingCharacterAnimation = true;
		}
		else if (Body->GetSkeletalMeshAsset() && Body->GetSkeletalMeshAsset()->GetSkeleton() == Animation->GetSkeleton())
		{
			Body->PlayAnimation(Animation, false);
		}
	}

	// The item's animation is made on the character's model, so it sits on the body as it is and finds the hands.
	if (USkeletalMesh* Model = Action.ItemModel.LoadSynchronous())
	{
		ItemModel = NewObject<USkeletalMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		ItemModel->SetSkeletalMeshAsset(Model);
		ItemModel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ItemModel->SetGenerateOverlapEvents(false);
		ItemModel->SetupAttachment(Body);
		ItemModel->RegisterComponent();
		if (UAnimSequence* Animation = Action.ItemAnimation.LoadSynchronous())
		{
			ItemModel->PlayAnimation(Animation, false);
		}
	}

	// A taunt at the rival, then the item's own sounds, each at its moment in the action.
	if (Item.Type == EItemType::Weapon)
	{
		UGameSounds::Play(this, UGameSounds::Get().Taunt);
	}
	for (const FItemActionSound& Sound : Action.Sounds)
	{
		UGameSounds::PlaySound(this, Sound.Sound.LoadSynchronous(), 1.f, Sound.Seconds);
	}

	// The bubble stays up after the action until it blocks a hit.
	bKeepItemAsShield = IsShield(Item);
	if (bKeepItemAsShield)
	{
		ShieldPieces = Item.HitPieces;
	}
	UseTimeLeft = Action.Seconds;
	SetComponentTickEnabled(true);
	if (UseTimeLeft <= 0.f)
	{
		EndUse();
	}
}

void UItemActionComponent::EndUse()
{
	UseTimeLeft = 0.f;
	TargetTurnYaw = 0.f;
	if (ItemModel)
	{
		if (bKeepItemAsShield)
		{
			if (Shield)
			{
				Shield->DestroyComponent();
			}
			Shield = ItemModel;
		}
		else
		{
			ItemModel->DestroyComponent();
		}
		ItemModel = nullptr;
	}
	bKeepItemAsShield = false;

	if (bPlayingCharacterAnimation)
	{
		bPlayingCharacterAnimation = false;
		if (UBoardPawnMovementComponent* Movement = GetOwner()->FindComponentByClass<UBoardPawnMovementComponent>())
		{
			Movement->PlayOneShot(nullptr);
		}
	}
}

void UItemActionComponent::PlayHit(const UItemDefinition* Item, int32 Amount, bool bBlocked)
{
	// A trap goes off even when a shield blocks it.
	if (Item && !Item->HitSound.IsNull())
	{
		UGameSounds::PlaySound(this, Item->HitSound.LoadSynchronous());
	}
	if (bBlocked)
	{
		if (Amount <= 0)
		{
			PopShield();
		}
		return;
	}
	if (Item && StealsTickets(*Item))
	{
		Spiral(Item->HitPieces, FMath::Min(Amount, MaxTickets));
		return;
	}
	Squash();
	if (Item) Burst(Item->HitPieces, BurstPieces, 550.f, 450.f);
}

void UItemActionComponent::Squash()
{
	USkeletalMeshComponent* Body = GetBody();
	if (!Body)
	{
		return;
	}
	if (SquashAge < 0.f)
	{
		BodyScale = Body->GetRelativeScale3D();
	}
	SquashAge = 0.f;
	SetComponentTickEnabled(true);
}

void UItemActionComponent::PopShield()
{
	if (!Shield)
	{
		return;
	}
	if (PoppingShield)
	{
		PoppingShield->DestroyComponent();
	}
	UGameSounds::Play(this, UGameSounds::Get().ShieldPop);
	PoppingShield = Shield;
	Shield = nullptr;
	PoppingScale = PoppingShield->GetRelativeScale3D();
	PopAge = 0.f;
	Burst(ShieldPieces, 12, 320.f, 0.f);
	SetComponentTickEnabled(true);
}

UStaticMeshComponent* UItemActionComponent::SpawnPiece(UStaticMesh* Mesh)
{
	UStaticMeshComponent* Piece = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
	Piece->SetStaticMesh(Mesh);
	Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Piece->SetGenerateOverlapEvents(false);
	Piece->SetCastShadow(false);
	// Flies through the world by itself, even if the pawn moves.
	Piece->SetUsingAbsoluteLocation(true);
	Piece->SetUsingAbsoluteRotation(true);
	Piece->SetUsingAbsoluteScale(true);
	Piece->SetupAttachment(GetOwner()->GetRootComponent());
	Piece->RegisterComponent();
	return Piece;
}

void UItemActionComponent::Burst(const TArray<TSoftObjectPtr<UStaticMesh>>& Meshes, int32 Count, float Speed, float Gravity)
{
	const TArray<UStaticMesh*> Loaded = LoadMeshes(Meshes);
	if (Loaded.IsEmpty() || Count <= 0)
	{
		return;
	}
	const FVector Chest = GetChest();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FFlyingPiece& Piece = Pieces.AddDefaulted_GetRef();
		Piece.Mesh = SpawnPiece(Loaded[FMath::RandHelper(Loaded.Num())]);
		// Mostly up and out, so it rains back down around the character.
		FVector Direction = FMath::VRand();
		Direction.Z = FMath::Abs(Direction.Z) * 0.8f + 0.3f;
		Piece.Location = Chest;
		Piece.Velocity = Direction.GetSafeNormal() * Speed * FMath::FRandRange(0.5f, 1.f);
		Piece.Rotation = FRotator(FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f), FMath::FRandRange(0.f, 360.f));
		Piece.Spin = FRotator(FMath::FRandRange(-720.f, 720.f), FMath::FRandRange(-720.f, 720.f), FMath::FRandRange(-720.f, 720.f));
		Piece.Gravity = Gravity;
		Piece.Life = PieceSeconds * FMath::FRandRange(0.75f, 1.15f);
	}
	SetComponentTickEnabled(true);
	UpdatePieces(0.f);
}

void UItemActionComponent::Spiral(const TArray<TSoftObjectPtr<UStaticMesh>>& Meshes, int32 Count)
{
	const TArray<UStaticMesh*> Loaded = LoadMeshes(Meshes);
	if (Loaded.IsEmpty() || Count <= 0)
	{
		return;
	}
	const FVector Chest = GetChest();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FFlyingPiece& Piece = Pieces.AddDefaulted_GetRef();
		Piece.Mesh = SpawnPiece(Loaded[Index % Loaded.Num()]);
		Piece.bSpiral = true;
		Piece.Location = Chest;
		Piece.Angle = UE_TWO_PI * Index / Count;
		Piece.Delay = 0.08f * Index;
		Piece.Life = PieceSeconds;
	}
	SetComponentTickEnabled(true);
	UpdatePieces(0.f);
}

void UItemActionComponent::UpdatePieces(float DeltaTime)
{
	for (int32 Index = Pieces.Num() - 1; Index >= 0; --Index)
	{
		FFlyingPiece& Piece = Pieces[Index];
		UStaticMeshComponent* Mesh = Piece.Mesh.Get();
		Piece.Age += DeltaTime;
		const float Time = Piece.Age - Piece.Delay;
		if (!Mesh || Time >= Piece.Life)
		{
			if (Mesh)
			{
				Mesh->DestroyComponent();
			}
			Pieces.RemoveAtSwap(Index);
			continue;
		}
		// Waiting for its turn to fly.
		Mesh->SetVisibility(Time >= 0.f);
		if (Time < 0.f)
		{
			continue;
		}

		FVector Location;
		FRotator Rotation;
		if (Piece.bSpiral)
		{
			// Swirls up and out, as if sucked away by a tornado.
			const float Angle = Piece.Angle + Time * 7.f;
			const float Radius = 25.f + 70.f * Time;
			Location = Piece.Location + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 200.f * Time);
			Rotation = FRotator(0.f, FMath::RadiansToDegrees(Angle) + 90.f, 25.f);
		}
		else
		{
			// Light pieces like confetti slow down in the air and flutter down.
			Piece.Velocity.Z -= Piece.Gravity * DeltaTime;
			Piece.Velocity *= FMath::Max(0.f, 1.f - 2.f * DeltaTime);
			Piece.Location += Piece.Velocity * DeltaTime;
			Piece.Rotation += Piece.Spin * DeltaTime;
			Location = Piece.Location;
			Rotation = Piece.Rotation;
		}
		// Shrinks away over its last third.
		const float Size = FMath::Clamp((Piece.Life - Time) / (0.33f * Piece.Life), 0.f, 1.f);
		Mesh->SetWorldLocationAndRotation(Location, Rotation);
		Mesh->SetWorldScale3D(FVector(PieceScale * FMath::Max(Size, 0.01f)));
	}
}

bool UItemActionComponent::IsBusy() const
{
	return UseTimeLeft > 0.f || TurnYaw != TargetTurnYaw || SquashAge >= 0.f || PoppingShield || !Pieces.IsEmpty();
}

void UItemActionComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	USkeletalMeshComponent* Body = GetBody();

	if (UseTimeLeft > 0.f)
	{
		UseTimeLeft -= DeltaTime;
		if (UseTimeLeft <= 0.f)
		{
			EndUse();
		}
	}

	// Turns to the target during the action, and back once it is done.
	if (Body && TurnYaw != TargetTurnYaw)
	{
		TurnYaw = FMath::FInterpTo(TurnYaw, TargetTurnYaw, DeltaTime, TurnSpeed);
		if (FMath::IsNearlyEqual(TurnYaw, TargetTurnYaw, 0.5f))
		{
			TurnYaw = TargetTurnYaw;
		}
		Body->SetRelativeRotation(BodyRotation + FRotator(0.f, TurnYaw, 0.f));
	}

	if (Body && SquashAge >= 0.f)
	{
		SquashAge += DeltaTime;
		if (SquashAge >= SquashSeconds)
		{
			SquashAge = -1.f;
			Body->SetRelativeScale3D(BodyScale);
		}
		else
		{
			// Flattened by the hit, then wobbles back up. Keeps its volume: as flat as it gets, as wide it gets.
			const float Height = 1.f - 0.3f * FMath::Exp(-6.f * SquashAge) * FMath::Cos(20.f * SquashAge);
			const float Width = 1.f / FMath::Sqrt(Height);
			Body->SetRelativeScale3D(BodyScale * FVector(Width, Width, Height));
		}
	}

	if (PoppingShield)
	{
		PopAge += DeltaTime;
		if (PopAge >= PopSeconds)
		{
			PoppingShield->DestroyComponent();
			PoppingShield = nullptr;
		}
		else
		{
			PoppingShield->SetRelativeScale3D(PoppingScale * (1.f + 2.f * PopAge));
		}
	}

	UpdatePieces(DeltaTime);

	if (!IsBusy())
	{
		SetComponentTickEnabled(false);
	}
}
