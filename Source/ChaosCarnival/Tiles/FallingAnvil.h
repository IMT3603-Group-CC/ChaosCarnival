#pragma once

#include "GameFramework/Actor.h"
#include "FallingAnvil.generated.h"

class UStaticMeshComponent;

/** A short, collision-free drop. The server resolves the hit and removes the actor. */
UCLASS(NotPlaceable)
class CHAOSCARNIVAL_API AFallingAnvil : public AActor
{
	GENERATED_BODY()

public:
	AFallingAnvil();
	FSimpleDelegate OnImpact;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void PostActorCreated() override;

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Model;

	UPROPERTY(Replicated)
	double DropStartedAt = 0.0;
};
