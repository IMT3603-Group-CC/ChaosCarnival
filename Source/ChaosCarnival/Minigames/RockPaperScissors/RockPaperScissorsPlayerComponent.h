#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Minigames/RockPaperScissors/RockPaperScissorsMinigame.h"
#include "RockPaperScissorsPlayerComponent.generated.h"

class AChaosCarnivalPlayerState;
class URockPaperScissorsWidget;

/**
 * What one player sees in Rock Paper Scissors. Sent from the server to that player's machine.
 */
USTRUCT()
struct FRockPaperScissorsView
{
	GENERATED_BODY()

	UPROPERTY()
	int32 BracketRound = 0;

	/** Empty when the player has a bye or a placement. */
	UPROPERTY()
	FString OpponentName;

	UPROPERTY()
	int32 Wins = 0;

	UPROPERTY()
	int32 OpponentWins = 0;

	UPROPERTY()
	int32 ThrowsToWin = 2;

	/** The picks of the latest throw. None while picks are hidden, or if the player didn't pick in time. */
	UPROPERTY()
	ERockPaperScissorsChoice Choice = ERockPaperScissorsChoice::None;

	UPROPERTY()
	ERockPaperScissorsChoice OpponentChoice = ERockPaperScissorsChoice::None;

	/** True while the player has to pick. */
	UPROPERTY()
	bool bCanPick = false;

	/** True while the picks of the last throw are being shown. */
	UPROPERTY()
	bool bShowingThrow = false;

	/** When picking ends, in server time. */
	UPROPERTY()
	double PickEndTime = 0.0;

	/** 1 for first place, or 0 while still playing. */
	UPROPERTY()
	int32 Placement = 0;
};

/**
 * Connects one player to the Rock Paper Scissors minigame, on their own machine.
 *
 * The minigame only exists on the server, so it adds one of these to each player's PlayerController.
 * The server keeps the player's view up to date and it is sent to their machine, which shows the
 * picking popup. The player's pick is sent back to the server.
 */
UCLASS()
class CHAOSCARNIVAL_API URockPaperScissorsPlayerComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URockPaperScissorsPlayerComponent();

	/**
	 * Server only: links the component to the minigame and the player it shows. Call before registering it.
	 *
	 * @param InMinigame The minigame being played
	 * @param InPlayer The player this component belongs to
	 */
	void Init(ARockPaperScissorsMinigame* InMinigame, AChaosCarnivalPlayerState* InPlayer);

	/** Server only: copies the player's current state from the minigame, to be sent to their machine. */
	void UpdateView();

	/** Gets what the player sees. */
	const FRockPaperScissorsView& GetView() const { return View; }

	/** Gets the seconds left to pick, or 0 when it isn't time to pick. */
	float GetPickTimeRemaining() const;

	/**
	 * Sends the player's pick to the server.
	 *
	 * @param Choice Rock, paper or scissors
	 */
	void SubmitChoice(ERockPaperScissorsChoice Choice);

protected:
	/** Shows the popup on the player's own machine. */
	virtual void BeginPlay() override;

	/** Removes the popup when the minigame ends. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UFUNCTION(Server, Reliable)
	void ServerSubmitChoice(ERockPaperScissorsChoice Choice);

	void ShowScreen();
	void HideScreen();

	/** Server time, the same on every machine. */
	double GetServerTime() const;

	/** What the player sees, sent to their machine. */
	UPROPERTY(Replicated)
	FRockPaperScissorsView View;

	/** The popup layout: a Widget Blueprint with RockPaperScissorsWidget as its parent. The same on every machine. */
	UPROPERTY(EditDefaultsOnly, Category = "Rock Paper Scissors")
	TSoftClassPtr<URockPaperScissorsWidget> WidgetClass;

	/** Server only. */
	TWeakObjectPtr<ARockPaperScissorsMinigame> Minigame;
	TWeakObjectPtr<AChaosCarnivalPlayerState> Player;

	/** The popup, on the player's own machine. */
	UPROPERTY(Transient)
	TObjectPtr<URockPaperScissorsWidget> Widget;

	bool bPrevShowMouseCursor = false;
};
