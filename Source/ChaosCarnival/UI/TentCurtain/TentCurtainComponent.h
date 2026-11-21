#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"
#include "TentCurtainComponent.generated.h"

class UTentCurtainWidget;

/**
 * Closes and opens a circus tent curtain on every player's screen at the same time, driven by the server.
 *
 * The server calls Close, waits for WhenClosed before changing anything players would see jump (like moving them into
 * a minigame), then calls Open. The state is sent to every player's machine, which plays the curtain on its own screen.
 * Put it on a replicated actor that every player always has, like the MinigameManager.
 */
UCLASS(ClassGroup = (UI), meta = (BlueprintSpawnableComponent))
class CHAOSCARNIVAL_API UTentCurtainComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTentCurtainComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/**
	 * Server: closes the curtain on every player's screen. If it is already closed, only the title changes.
	 * @param InTitle Text on the sign in the middle, e.g. the minigame's name. Empty for no sign.
	 */
	void Close(const FText& InTitle);

	/**
	 * Server: opens the curtain on every player's screen.
	 * @param OnOpened Called once it is fully open, or straight away if it already is.
	 */
	void Open(FSimpleDelegate OnOpened = FSimpleDelegate());

	/**
	 * Server: calls OnClosed once the curtain is fully closed, or straight away if it already is.
	 * Players' machines start closing a moment later than the server, as the state travels, and the changes the server
	 * makes reach them just as late, so they are hidden too.
	 * @param OnClosed What to do behind the curtain.
	 */
	void WhenClosed(FSimpleDelegate OnClosed);

	/** @return True while the curtain is closed or closing. */
	bool IsClosed() const { return bClosed; }

	/** @return True while the curtain is closing or opening. Server only. */
	bool IsMoving() const;

	/** Seconds the curtain takes to close. */
	UPROPERTY(EditAnywhere, Category = "Curtain", meta = (ClampMin = "0", Units = "s"))
	float CloseTime = 1.0f;

	/** Seconds the curtain takes to open. */
	UPROPERTY(EditAnywhere, Category = "Curtain", meta = (ClampMin = "0", Units = "s"))
	float OpenTime = 1.2f;

	/** The curtain shown on screen. A Blueprint subclass can restyle it. */
	UPROPERTY(EditAnywhere, Category = "Curtain")
	TSubclassOf<UTentCurtainWidget> WidgetClass;

	/** Above every HUD, minigame and shop widget. */
	UPROPERTY(EditAnywhere, Category = "Curtain")
	int32 ZOrder = 100;

private:
	/** Starts the curtain moving on the server and sends the new state to every player's machine. */
	void Move(bool bClose, float Duration);

	/** Called on the server once the curtain has finished closing or opening. */
	void FinishMove();

	/** Plays the curtain on this machine's screens to match the state. */
	UFUNCTION()
	void OnRep_Curtain();

	/** True while the curtain is closed or closing. */
	UPROPERTY(ReplicatedUsing = OnRep_Curtain)
	bool bClosed = false;

	/** Text on the sign. */
	UPROPERTY(ReplicatedUsing = OnRep_Curtain)
	FText Title;

	/** Runs until the curtain has finished moving. Server only. */
	FTimerHandle MoveTimer;

	/** Waiting for the curtain to finish closing. Server only. */
	TArray<FSimpleDelegate> PendingClosed;

	/** Waiting for the curtain to finish opening. Server only. */
	TArray<FSimpleDelegate> PendingOpened;

	/** The curtain on each local player's screen on this machine. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTentCurtainWidget>> Widgets;
};
