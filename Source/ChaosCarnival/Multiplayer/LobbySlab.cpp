#include "Multiplayer/LobbySlab.h"
#include "Audio/GameSounds.h"

#include "Multiplayer/LobbyPlayerState.h"
#include "Multiplayer/UI/LobbySlabWidget.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "LobbySlab"

namespace
{
	const FLinearColor StageColor(0.018f, 0.022f, 0.038f);
	const FName SlabColorParameter = TEXT("Color");
	const FName GlowParameter = TEXT("Glow");

	/** The ring glows a little even with nobody on the slab, so the empty slabs can be seen. */
	constexpr float EmptyRingGlow = 0.6f;

	/** Seconds after the lobby opens before joins make a sound, so the players already in don't all pop at once. */
	constexpr float QuietStartSeconds = 1.0f;

	/** Size of the plain round stage used when the slab has no Stage Mesh. */
	constexpr float PlainStageRadius = 90.0f;
	constexpr float PlainStageHeight = 20.0f;

	UStaticMeshComponent* MakeDisc(AActor* Owner, const FName Name, UStaticMesh* Mesh, float Radius, float Height, float Bottom)
	{
		UStaticMeshComponent* Disc = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Disc->SetStaticMesh(Mesh);
		// The engine cylinder is 100 units wide and tall, centred on its origin.
		Disc->SetRelativeScale3D(FVector(Radius / 50.0f, Radius / 50.0f, Height / 100.0f));
		Disc->SetRelativeLocation(FVector(0.0f, 0.0f, Bottom + Height * 0.5f));
		Disc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		return Disc;
	}
}

ALobbySlab::ALobbySlab()
{
	PrimaryActorTick.bCanEverTick = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	PlainStageMesh = Cylinder.Object;
	Platform = MakeDisc(this, TEXT("Platform"), Cylinder.Object, PlainStageRadius, PlainStageHeight, 0.0f);
	Platform->SetupAttachment(RootComponent);
	// A thin ring around the bottom of the stage.
	Ring = MakeDisc(this, TEXT("Ring"), Cylinder.Object, 100.0f, 6.0f, 0.0f);
	Ring->SetupAttachment(RootComponent);

	Spotlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("Spotlight"));
	Spotlight->SetupAttachment(RootComponent);
	Spotlight->SetRelativeLocation(FVector(0.0f, 0.0f, 500.0f));
	Spotlight->SetRelativeRotation(FRotator(-90.0f, 0.0f, 0.0f));
	Spotlight->SetIntensityUnits(ELightUnits::Candelas);
	Spotlight->SetIntensity(0.0f);
	Spotlight->SetInnerConeAngle(12.0f);
	Spotlight->SetOuterConeAngle(22.0f);
	Spotlight->SetAttenuationRadius(900.0f);

	// Stands on the stage, turned to face the slab's forward (+X) like the player pawns.
	Character = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Character"));
	Character->SetupAttachment(RootComponent);
	Character->SetRelativeLocation(FVector(0.0f, 0.0f, PlainStageHeight));
	Character->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	Character->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Character->SetVisibility(false);

	// The name and character under the front edge of the stage, drawn flat on the screen.
	Label = CreateDefaultSubobject<UWidgetComponent>(TEXT("Label"));
	Label->SetupAttachment(RootComponent);
	Label->SetRelativeLocation(FVector(110.0f, 0.0f, 0.0f));
	Label->SetWidgetSpace(EWidgetSpace::Screen);
	Label->SetWidgetClass(ULobbySlabWidget::StaticClass());
	Label->SetDrawAtDesiredSize(true);
	Label->SetPivot(FVector2D(0.5f, 0.0f));
	Label->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

void ALobbySlab::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (StageMesh)
	{
		Platform->SetStaticMesh(StageMesh);
		Platform->SetRelativeScale3D(FVector::OneVector);
		Platform->SetRelativeLocation(FVector::ZeroVector);
		Character->SetRelativeLocation(FVector(0.0f, 0.0f, StageMesh->GetBounds().GetBox().Max.Z));
	}
	else
	{
		// The engine cylinder is 100 units wide and tall, centred on its origin.
		Platform->SetStaticMesh(PlainStageMesh);
		Platform->SetRelativeScale3D(FVector(PlainStageRadius / 50.0f, PlainStageRadius / 50.0f, PlainStageHeight / 100.0f));
		Platform->SetRelativeLocation(FVector(0.0f, 0.0f, PlainStageHeight * 0.5f));
		Character->SetRelativeLocation(FVector(0.0f, 0.0f, PlainStageHeight));
	}
}

void ALobbySlab::BeginPlay()
{
	Super::BeginPlay();

	if (SlabMaterial)
	{
		// A Stage Mesh keeps its own materials; only the plain stage is coloured.
		UMaterialInstanceDynamic* StageMaterial = StageMesh ? nullptr : Platform->CreateDynamicMaterialInstance(0, SlabMaterial);
		if (StageMaterial)
		{
			StageMaterial->SetVectorParameterValue(SlabColorParameter, StageColor);
			StageMaterial->SetScalarParameterValue(GlowParameter, 0.0f);
		}
		RingMaterial = Ring->CreateDynamicMaterialInstance(0, SlabMaterial);
		if (RingMaterial)
		{
			RingMaterial->SetVectorParameterValue(SlabColorParameter, SlabColor);
		}
	}
	Spotlight->SetLightColor(FMath::Lerp(FLinearColor::White, SlabColor, 0.35f));
}

void ALobbySlab::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const ALobbyPlayerState* Player = FindPlayer();
	Lit = FMath::FInterpConstantTo(Lit, Player ? 1.0f : 0.0f, DeltaSeconds, 1.0f / FadeTime);

	Spotlight->SetIntensity(SpotlightIntensity * Lit);
	Spotlight->SetVisibility(Lit > 0.0f);
	if (RingMaterial)
	{
		RingMaterial->SetScalarParameterValue(GlowParameter, FMath::Lerp(EmptyRingGlow, RingGlow, Lit));
	}

	PlaySounds(Player);
	ShowCharacter(Player ? Player->GetCharacterIndex() : INDEX_NONE);
	UpdateLabel(Player);
}

void ALobbySlab::PlaySounds(const ALobbyPlayerState* Player)
{
	const bool bJoined = Player && !ShownPlayer.IsValid();
	const bool bSwapped = Player && Player == ShownPlayer.Get() && ShownCharacter != INDEX_NONE
		&& Player->GetCharacterIndex() != ShownCharacter;
	ShownPlayer = Player;
	if (GetGameTimeSinceCreation() < QuietStartSeconds)
	{
		return;
	}

	const UGameSounds& Sounds = UGameSounds::Get();
	if (bJoined)
	{
		UGameSounds::Play(this, Sounds.LobbyJoin);
	}
	else if (bSwapped)
	{
		UGameSounds::Play(this, Sounds.CharacterSwap);
	}
}

const ALobbyPlayerState* ALobbySlab::FindPlayer() const
{
	const AGameStateBase* GameState = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	if (!GameState)
	{
		return nullptr;
	}

	for (const APlayerState* PlayerState : GameState->PlayerArray)
	{
		const ALobbyPlayerState* LobbyPlayer = Cast<ALobbyPlayerState>(PlayerState);
		if (LobbyPlayer && LobbyPlayer->GetSlabIndex() == SlabIndex)
		{
			return LobbyPlayer;
		}
	}
	return nullptr;
}

void ALobbySlab::ShowCharacter(int32 CharacterIndex)
{
	if (CharacterIndex == ShownCharacter)
	{
		return;
	}
	ShownCharacter = CharacterIndex;

	const FPlayerCharacterOption* Option = UChaosCarnivalSettings::GetPlayerCharacter(CharacterIndex);
	USkeletalMesh* Mesh = Option ? Option->Mesh.LoadSynchronous() : nullptr;
	if (!Mesh)
	{
		Character->SetVisibility(false);
		return;
	}

	Character->Stop();
	Character->SetSkeletalMesh(Mesh, true);
	Character->EmptyOverrideMaterials();
	if (UAnimSequence* Idle = Option->IdleAnimation.LoadSynchronous())
	{
		Character->PlayAnimation(Idle, true);
	}
	Character->SetVisibility(true);
}

void ALobbySlab::UpdateLabel(const ALobbyPlayerState* Player)
{
	ULobbySlabWidget* Widget = Cast<ULobbySlabWidget>(Label->GetUserWidgetObject());
	if (!Widget)
	{
		return;
	}
	if (!Player)
	{
		Widget->ShowPlayer(FText::GetEmpty(), FText::GetEmpty(), false);
		return;
	}

	const FText Name = Player->IsHost()
		? FText::Format(LOCTEXT("HostName", "{0} (host)"), FText::FromString(Player->GetPlayerName()))
		: FText::FromString(Player->GetPlayerName());
	const FPlayerCharacterOption* Option = UChaosCarnivalSettings::GetPlayerCharacter(Player->GetCharacterIndex());

	// Only the player standing here can change their character, on their own machine.
	const APlayerController* LocalController = GEngine ? GEngine->GetFirstLocalPlayerController(GetWorld()) : nullptr;
	const bool bOwnSlab = LocalController && LocalController->PlayerState == Player;

	Widget->ShowPlayer(Name, Option ? Option->DisplayName : FText::GetEmpty(), bOwnSlab);
}

#undef LOCTEXT_NAMESPACE
