#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TrapMarker.generated.h"

class USkeletalMeshComponent;
class UTrapItemDefinition;

/**
 * @brief A trap waiting on the board: shows the trap's TriggerModel where it was put down, and plays its
 * TriggerAnimation when a rival lands there. Spawned and set off by the TurnManager on the server; every player sees it.
 */
UCLASS(NotPlaceable)
class CHAOSCARNIVAL_API ATrapMarker : public AActor
{
	GENERATED_BODY()

public:
	ATrapMarker();

	/** @brief Shows Trap (server only). */
	void SetTrap(UTrapItemDefinition* InTrap);

	/** @brief Plays the trap going off, then removes the marker once it is done (server only). */
	void GoOff();

	UTrapItemDefinition* GetTrap() const { return Trap; }
	bool HasGoneOff() const { return bGoneOff; }
	USkeletalMeshComponent* GetModel() const { return Model; }

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** @brief How long the marker stays after the trap's animation is done. */
	UPROPERTY(EditAnywhere, Category = "Trap", meta = (ClampMin = "0", Units = "s"))
	float LingerSeconds = 0.5f;

private:
	UFUNCTION()
	void OnRep_Trap();

	UFUNCTION()
	void OnRep_GoneOff();

	UPROPERTY(VisibleAnywhere, Category = "Trap")
	TObjectPtr<USkeletalMeshComponent> Model;

	UPROPERTY(ReplicatedUsing = OnRep_Trap)
	TObjectPtr<UTrapItemDefinition> Trap;

	UPROPERTY(ReplicatedUsing = OnRep_GoneOff)
	bool bGoneOff = false;
};
