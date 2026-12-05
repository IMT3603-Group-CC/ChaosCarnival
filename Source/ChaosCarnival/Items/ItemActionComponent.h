#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ItemActionComponent.generated.h"

class APawn;
class UItemDefinition;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * @brief Shows items on a player's pawn: the character using an item with the item's animated model, what it looks
 * like to be hit by one, and the shield bubble while it lasts.
 *
 * Only for show, on each machine by itself: the TurnManager decides what items do and tells every machine through
 * AChaosCarnivalPlayerController. Added to the pawn the first time it is needed, never replicated.
 */
UCLASS(ClassGroup = (Items))
class CHAOSCARNIVAL_API UItemActionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UItemActionComponent();

	/** @brief The pawn's item action component. Adds one if it has none. Null for an invalid pawn. */
	static UItemActionComponent* FindOrAdd(APawn* Pawn);

	/**
	 * @brief Plays the item's use action: the character's move, with the item's model in their hands.
	 * @param Item The item used.
	 * @param FaceTowards Turned to during the action, e.g. the rival a weapon is used on. Null to keep facing.
	 */
	void PlayUse(const UItemDefinition& Item, const AActor* FaceTowards);

	/**
	 * @brief Shows the pawn being hit by a weapon or trap: a squash and the item's hit pieces, or tickets swirling away.
	 * @param Item The weapon or trap.
	 * @param Amount Tickets taken, for items that steal. If blocked: how many shields the player has left.
	 * @param bBlocked The player's shield took the hit. The bubble pops if it was their last.
	 */
	void PlayHit(const UItemDefinition& Item, int32 Amount, bool bBlocked);

	/** @brief True while a use action is playing. */
	bool IsPlayingUse() const { return UseTimeLeft > 0.f; }

	/** @brief The item model of the use action that is playing, or null. */
	USkeletalMeshComponent* GetItemModel() const { return ItemModel; }

	/** @brief The shield bubble around the pawn, or null if it has none. */
	USkeletalMeshComponent* GetShield() const { return Shield; }

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** @brief How quickly the character turns to the rival they use a weapon on, and back afterwards. */
	UPROPERTY(EditAnywhere, Category = "Item Action", meta = (ClampMin = "0.1"))
	float TurnSpeed = 8.f;

	/** @brief Hit pieces are this many times their model's size, so they can be seen from the board camera. */
	UPROPERTY(EditAnywhere, Category = "Item Action", meta = (ClampMin = "0.1"))
	float PieceScale = 2.5f;

	/** @brief How many pieces burst out of a hit, e.g. confetti. */
	UPROPERTY(EditAnywhere, Category = "Item Action", meta = (ClampMin = "0"))
	int32 BurstPieces = 28;

	/** @brief Most tickets shown flying away, however many are stolen. */
	UPROPERTY(EditAnywhere, Category = "Item Action", meta = (ClampMin = "0"))
	int32 MaxTickets = 10;

	/** @brief About how long hit pieces fly before they are gone. */
	UPROPERTY(EditAnywhere, Category = "Item Action", meta = (ClampMin = "0.1", Units = "s"))
	float PieceSeconds = 1.3f;

	/** @brief How long the squash of a hit takes to wobble back. */
	UPROPERTY(EditAnywhere, Category = "Item Action", meta = (ClampMin = "0.1", Units = "s"))
	float SquashSeconds = 0.6f;

private:
	/** @brief A hit piece in the air. Burst pieces fly and fall; spiral pieces swirl up and away. */
	struct FFlyingPiece
	{
		TWeakObjectPtr<UStaticMeshComponent> Mesh;
		FVector Location = FVector::ZeroVector;
		FVector Velocity = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		FRotator Spin = FRotator::ZeroRotator;
		float Gravity = 0.f;
		float Age = 0.f;
		float Delay = 0.f;
		float Life = 1.f;
		bool bSpiral = false;
		float Angle = 0.f;
	};

	/** @brief The character model of the pawn. */
	USkeletalMeshComponent* GetBody() const;

	/** @brief Ends the use action: removes the item model, or keeps it as the shield, and turns back. */
	void EndUse();

	/** @brief Squashes the character flat, then lets them wobble back up. */
	void Squash();

	/** @brief Pops the shield bubble. */
	void PopShield();

	/** @brief Pieces fly out of the character's chest in every direction. */
	void Burst(const TArray<TSoftObjectPtr<UStaticMesh>>& Meshes, int32 Count, float Speed, float Gravity);

	/** @brief Pieces swirl up from the character, one after another. */
	void Spiral(const TArray<TSoftObjectPtr<UStaticMesh>>& Meshes, int32 Count);

	/** @brief A piece's model, placed in the world by itself. */
	UStaticMeshComponent* SpawnPiece(UStaticMesh* Mesh);

	/** @brief Where hit pieces come from: about the character's chest. */
	FVector GetChest() const;

	void UpdatePieces(float DeltaTime);

	/** @brief True while anything still moves, so the component has to tick. */
	bool IsBusy() const;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> ItemModel;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> Shield;

	UPROPERTY(Transient)
	TObjectPtr<USkeletalMeshComponent> PoppingShield;

	/** @brief What the shield bursts into when it pops. */
	UPROPERTY(Transient)
	TArray<TSoftObjectPtr<UStaticMesh>> ShieldPieces;

	float UseTimeLeft = 0.f;
	bool bKeepItemAsShield = false;
	bool bPlayingCharacterAnimation = false;

	/** @brief The body's rotation without the turn to a target, and how far it is turned now and should be. */
	FRotator BodyRotation = FRotator::ZeroRotator;
	float TurnYaw = 0.f;
	float TargetTurnYaw = 0.f;

	/** @brief The body's scale without the squash, and how far into the squash it is (negative: not squashed). */
	FVector BodyScale = FVector::OneVector;
	float SquashAge = -1.f;

	FVector PoppingScale = FVector::OneVector;
	float PopAge = 0.f;

	TArray<FFlyingPiece> Pieces;
};
