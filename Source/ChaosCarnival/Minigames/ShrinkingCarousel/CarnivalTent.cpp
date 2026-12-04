#include "CarnivalTent.h"

#include "Algo/Sort.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/World.h"

// Named, not anonymous, so these never clash with another file's helpers when files are compiled together.
namespace CarnivalTentPrivate
{
	const FName SweepLightTag(TEXT("SweepLight"));
	const FName BalloonTag(TEXT("Balloon"));

	/** Gets an actor's components that have a tag, in name order, so every machine moves them the same way. */
	template <typename ComponentType>
	TArray<ComponentType*> GetTaggedComponents(const AActor& Actor, FName Tag)
	{
		TArray<ComponentType*> Components;
		Actor.GetComponents(Components);
		Components.RemoveAll([Tag](const ComponentType* Component) { return !Component->ComponentHasTag(Tag); });
		Algo::SortBy(Components, [](const ComponentType* Component) { return Component->GetName(); });
		return Components;
	}
}

namespace TentPrivate = CarnivalTentPrivate;

ACarnivalTent::ACarnivalTent()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ACarnivalTent::BeginPlay()
{
	Super::BeginPlay();

	SweepLights.Reset();
	for (USpotLightComponent* Light : TentPrivate::GetTaggedComponents<USpotLightComponent>(*this, TentPrivate::SweepLightTag))
	{
		SweepLights.Add(Light);
	}

	BalloonSets.Reset();
	BalloonRestTransforms.Reset();
	for (UInstancedStaticMeshComponent* Balloons :
		TentPrivate::GetTaggedComponents<UInstancedStaticMeshComponent>(*this, TentPrivate::BalloonTag))
	{
		TArray<FTransform>& RestTransforms = BalloonRestTransforms.AddDefaulted_GetRef();
		for (int32 BalloonIndex = 0; BalloonIndex < Balloons->GetInstanceCount(); ++BalloonIndex)
		{
			Balloons->GetInstanceTransform(BalloonIndex, RestTransforms.AddDefaulted_GetRef());
		}

		BalloonSets.Add(Balloons);
	}
}

/**
 * Sweeps the spotlights around the carousel while they change colour, and bobs the balloons up and down.
 * Only for looks, so every machine uses its own clock.
 */
void ACarnivalTent::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	const float Time = GetWorld()->GetTimeSeconds();
	const FTransform& TentTransform = GetActorTransform();
	const int32 LightCount = SweepLights.Num();

	for (int32 LightIndex = 0; LightIndex < LightCount; ++LightIndex)
	{
		// Every other light sweeps the other way, and each one drifts in and out, so their paths keep crossing.
		const float Direction = LightIndex % 2 == 0 ? 1.f : -1.f;
		const float TargetAngle = LightIndex * 360.f / LightCount + Direction * SweepSpeed * Time;
		const float TargetRadius = 250.f + 500.f * (0.5f + 0.5f * FMath::Sin(Time * 0.7f + LightIndex));
		const FVector Target = TentTransform.TransformPosition(
			FRotator(0.0, TargetAngle, 0.0).RotateVector(FVector(TargetRadius, 0.0, 0.0)));

		USpotLightComponent* SweepLight = SweepLights[LightIndex];
		SweepLight->SetWorldRotation((Target - SweepLight->GetComponentLocation()).Rotation());

		const float Hue = FMath::Fmod(Time * ColorCycleSpeed + static_cast<float>(LightIndex) / LightCount, 1.f);
		SweepLight->SetLightColor(FLinearColor(Hue * 360.f, 1.f, 1.f).HSVToLinearRGB());
	}

	for (int32 SetIndex = 0; SetIndex < BalloonSets.Num(); ++SetIndex)
	{
		const TArray<FTransform>& RestTransforms = BalloonRestTransforms[SetIndex];
		for (int32 BalloonIndex = 0; BalloonIndex < RestTransforms.Num(); ++BalloonIndex)
		{
			FTransform BalloonTransform = RestTransforms[BalloonIndex];
			const float Bob = FMath::Sin(Time * BalloonBobSpeed + BalloonIndex * 1.7f + SetIndex);
			BalloonTransform.AddToTranslation(FVector(0.0, 0.0, BalloonBobHeight * Bob));
			BalloonSets[SetIndex]->UpdateInstanceTransform(BalloonIndex, BalloonTransform);
		}

		BalloonSets[SetIndex]->MarkRenderStateDirty();
	}
}
