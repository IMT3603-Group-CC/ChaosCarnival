#include "JokerCardTestPickup.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/JokerCardComponent.h"
#include "Components/SphereComponent.h"
#include "GameFramework/Pawn.h"

/**
 * @brief Creates a visible trigger sphere and binds the overlap event.
 */
AJokerCardTestPickup::AJokerCardTestPickup()
{
	bReplicates = true; // so Destroy() removes the pickup on all clients

	Trigger = CreateDefaultSubobject<USphereComponent>(TEXT("Trigger"));
	Trigger->InitSphereRadius(100.f);
	Trigger->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
	Trigger->SetHiddenInGame(false); // visible sphere so you can find it while testing
	RootComponent = Trigger;

	Trigger->OnComponentBeginOverlap.AddDynamic(this, &AJokerCardTestPickup::OnOverlap);
}

/**
 * @brief Gives the overlapping player Joker Cards and removes the pickup (server only).
 * @param OtherActor The actor that entered the trigger. Ignored if it is not a player pawn.
 */
void AJokerCardTestPickup::OnOverlap(UPrimitiveComponent* OverlappedComp, AActor* OtherActor,
									 UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
									 bool bFromSweep, const FHitResult& SweepResult)
{
	if (!HasAuthority()) return; // only the server awards cards

	const APawn* Pawn = Cast<APawn>(OtherActor);
	if (!Pawn) return;

	if (const AChaosCarnivalPlayerState* PS = Pawn->GetPlayerState<AChaosCarnivalPlayerState>())
	{
		PS->GetJokerCardComponent()->AddJokerCards(CardsToAward);
		Destroy();
	}
}