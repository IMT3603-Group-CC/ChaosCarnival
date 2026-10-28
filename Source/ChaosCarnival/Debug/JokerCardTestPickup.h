#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "JokerCardTestPickup.generated.h"

class USphereComponent;

/**
 * @brief TEMPORARY pickup that awards Joker Cards when a player walks into it.
 *
 * Development only. Used to test Joker Cards until the final acquisition
 * rules (minigames, events, special tiles) are decided. Delete when those exist.
 */
UCLASS()
class CHAOSCARNIVAL_API AJokerCardTestPickup : public AActor
{
	GENERATED_BODY()

public:
	/** @brief Sets up the trigger sphere and overlap event. */
	AJokerCardTestPickup();

protected:
	/** @brief Sphere that detects players walking into the pickup. */
	UPROPERTY(VisibleAnywhere, Category="Joker Cards")
	TObjectPtr<USphereComponent> Trigger;

	/** @brief Number of Joker Cards awarded on pickup. Editable per instance. */
	UPROPERTY(EditAnywhere, Category="Joker Cards", meta=(ClampMin="1"))
	int32 CardsToAward = 1;

	/**
	 * @brief Awards Joker Cards to the overlapping player, then destroys the pickup (server only).
	 * @param OtherActor The actor that entered the trigger.
	 */
	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
				   UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
				   bool bFromSweep, const FHitResult& SweepResult);
};