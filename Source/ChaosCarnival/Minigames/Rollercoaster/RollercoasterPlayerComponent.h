#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RollercoasterPlayerComponent.generated.h"

class AChaosCarnivalPlayerState;
class ARollercoasterCart;
class ARollercoasterMinigame;
class APawn;
class UMicLoudnessComponent;
class URollercoasterWidget;

/**
 * What kind of track the cart is on, which decides what screaming is worth.
 */
UENUM()
enum class ERollercoasterSection : uint8
{
	/** Not riding, or on a flat stretch. */
	Level,

	/** Going up: screaming loses points. */
	Climb,

	/** Going down: screaming gains the most points. */
	Drop,
};

/**
 * One player's row on the loudness board.
 */
USTRUCT()
struct FRollercoasterRow
{
	GENERATED_BODY()

	UPROPERTY()
	FString PlayerName;

	/** How loud they are right now, from 0 to 1. */
	UPROPERTY()
	float Loudness = 0.f;

	UPROPERTY()
	float Score = 0.f;

	/** True for the player looking at the board. */
	UPROPERTY()
	bool bIsYou = false;
};

/**
 * What one player sees in Scream Coaster. Sent from the server to that player's machine.
 */
USTRUCT()
struct FRollercoasterView
{
	GENERATED_BODY()

	/** Every player in the minigame, in the minigame's player order. */
	UPROPERTY()
	TArray<FRollercoasterRow> Rows;

	/** The cart, so the player's machine can show the countdown and ride progress. */
	UPROPERTY()
	TObjectPtr<ARollercoasterCart> Cart;

	/** The kind of track the cart is on right now, so the board can tell players to scream or keep quiet. */
	UPROPERTY()
	ERollercoasterSection Section = ERollercoasterSection::Level;

	/** True once the minigame is over. */
	UPROPERTY()
	bool bFinished = false;
};

/**
 * Connects one player to Scream Coaster, on their own machine.
 *
 * The minigame only exists on the server, so it adds one of these to each player's PlayerController.
 * On the player's machine it listens to their microphone (UMicLoudnessComponent), sends how loud they are
 * to the server a few times per second, and shows the loudness bars. The server keeps the player's view
 * (everyone's loudness and scores) up to date and it is sent to their machine.
 */
UCLASS()
class CHAOSCARNIVAL_API URollercoasterPlayerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URollercoasterPlayerComponent();

	/**
	 * Server only: links the component to the minigame and the player it belongs to. Call before registering it.
	 *
	 * @param InMinigame The minigame being played
	 * @param InPlayer The player this component belongs to
	 */
	void Init(ARollercoasterMinigame* InMinigame, AChaosCarnivalPlayerState* InPlayer);

	/** Server only: copies everyone's loudness and scores from the minigame, to be sent to the player's machine. */
	void UpdateView();

	/** Server only: gives the player's loudness to the minigame. Called by their controller's ServerReportScreamLoudness. */
	void ReceiveLoudness(float Loudness);

	/** Gets what the player sees. */
	const FRollercoasterView& GetView() const { return View; }

	/** Gets this player's own loudness straight from their mic, without waiting for the server. 0 if not listening. */
	float GetLocalLoudness() const;

protected:
	/** Starts the mic and shows the bars on the player's own machine. */
	virtual void BeginPlay() override;

	/** Turns off the mic and removes the bars. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** Sends the current loudness to the server, or stops listening once the minigame is over. */
	void SendLoudness();

	void StartListening();
	void StopListening();

	void ShowScreen();
	void HideScreen();

	/** Stops the player's character walking on this machine too, so it doesn't fight being seated in the cart. */
	void FreezeLocalPawn();
	void UnfreezeLocalPawn();

	/** True if this component is on the player's own machine. */
	bool IsLocal() const;

	/** What the player sees, sent to their machine. */
	UPROPERTY(Replicated)
	FRollercoasterView View;

	/** Server only. */
	TWeakObjectPtr<ARollercoasterMinigame> Minigame;
	TWeakObjectPtr<AChaosCarnivalPlayerState> Player;

	/** The player's mic, on their own machine. */
	UPROPERTY(Transient)
	TObjectPtr<UMicLoudnessComponent> Mic;

	/** The loudness bars, on the player's own machine. */
	UPROPERTY(Transient)
	TObjectPtr<URollercoasterWidget> Widget;

	/** The pawn frozen on this machine. */
	TWeakObjectPtr<APawn> FrozenPawn;

	FTimerHandle ReportTimer;
};
