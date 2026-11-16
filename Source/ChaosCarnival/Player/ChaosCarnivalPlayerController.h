#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TurnSystem/BoardPathTypes.h"
#include "ChaosCarnivalPlayerController.generated.h"

/**
 * @brief Fired on the choosing player's machine when they reach a fork.
 * @param Options The paths, sorted left to right as the camera sees them.
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnBoardPathsOffered, const TArray<FBoardPathOption>&, Options);

/** @brief Fired on the choosing player's machine when the fork choice is over (chosen, or cancelled by the server). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnBoardPathsCleared);

UCLASS()
class CHAOSCARNIVAL_API AChaosCarnivalPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	/**
	 * @brief Server to the active player's machine: they reached a fork and must choose a path.
	 * Works out Left / Straight / Right from the local camera and fires OnBoardPathsOffered.
	 * @param Labels Tile names, only for the log.
	 * @param ChoiceTiles The tile each path leads to, in the server's choice order. Index = ChoiceIndex.
	 * @param PlayerIndex Board index of the choosing player.
	 * @param RequestId Sent back with the choice, so the server can ignore stale answers.
	 */
	UFUNCTION(Client, Reliable)
	void ClientOfferBoardPaths(const TArray<FString>& Labels, const TArray<AActor*>& ChoiceTiles, int32 PlayerIndex, int32 RequestId);

	/** @brief Server to the active player's machine: the fork choice is over. Fires OnBoardPathsCleared. */
	UFUNCTION(Client, Reliable)
	void ClientClearBoardPaths();

	UFUNCTION(Server, Reliable)
	void ServerChooseBoardPath(int32 ChoiceIndex, int32 RequestId);

	/**
	 * @brief Sends the player's path choice to the server. Keys 1-9 call this too.
	 * Does nothing unless ChoiceIndex is one of the pending paths, so a second click or key press is ignored.
	 * @param ChoiceIndex FBoardPathOption::ChoiceIndex of the chosen path (not its position on screen).
	 */
	UFUNCTION(BlueprintCallable, Category="Board Path")
	void ChooseBoardPath(int32 ChoiceIndex);

	/** @brief True while this player has a fork choice to make. */
	UFUNCTION(BlueprintPure, Category="Board Path")
	bool HasPendingBoardPaths() const { return !PendingBoardPaths.IsEmpty(); }

	/** @brief The paths of the current fork, sorted left to right. Empty when there is no choice to make. */
	UFUNCTION(BlueprintPure, Category="Board Path")
	const TArray<FBoardPathOption>& GetPendingBoardPaths() const { return PendingBoardPaths; }

	/** @brief Fired when this player reaches a fork, on their own machine. */
	UPROPERTY(BlueprintAssignable, Category="Board Path")
	FOnBoardPathsOffered OnBoardPathsOffered;

	/** @brief Fired when the fork choice is over, on the choosing player's machine. */
	UPROPERTY(BlueprintAssignable, Category="Board Path")
	FOnBoardPathsCleared OnBoardPathsCleared;

	/**
	 * @brief Asks for the mouse cursor and clickable UI, for example while a HUD panel is open.
	 * While at least one request is open the input mode is Game and UI and the cursor is shown;
	 * the game keeps its keyboard input (e.g. keys 1-9 for path choice).
	 * Adding the same requester twice counts once. Only works on the local player's own controller.
	 * @param Requester Whoever needs the cursor, usually the widget itself. Pass the same object to RemoveUIInputRequest.
	 */
	UFUNCTION(BlueprintCallable, Category="UI Input")
	void AddUIInputRequest(UObject* Requester);

	/**
	 * @brief Ends a request made with AddUIInputRequest. When the last one ends,
	 * the input mode goes back to Game Only and the cursor is hidden.
	 * Removing a requester that has no open request does nothing.
	 * @param Requester The object that made the request.
	 */
	UFUNCTION(BlueprintCallable, Category="UI Input")
	void RemoveUIInputRequest(UObject* Requester);

	/** @brief True while at least one requester that still exists wants the cursor and clickable UI. */
	UFUNCTION(BlueprintPure, Category="UI Input")
	bool HasUIInputRequests() const;

protected:
	virtual void SetupInputComponent() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** @brief The paths of the current fork, sorted left to right. Empty when there is no choice to make. */
	UPROPERTY(Transient)
	TArray<FBoardPathOption> PendingBoardPaths;

	int32 PendingPathRequestId = 0;

	/** @brief Forgets the pending fork, removes the debug message and fires OnBoardPathsCleared if a fork was pending. */
	void ClearPendingBoardPaths();

	/** @brief Where the paths are measured from: the pawn, or the player's current tile if there is no pawn. */
	FVector GetBoardPathOrigin() const;

	/** @brief The right vector of the camera the player is looking through. */
	FVector GetBoardPathViewRight() const;

	/** @brief True if the HUD has a path decision panel, which then replaces the on-screen debug message. */
	bool HasPathDecisionPanel() const;

	/** @brief Drops requesters that were destroyed without removing their request. */
	void RemoveStaleUIInputRequests();

	/** @brief Switches between Game and UI with cursor (true) and Game Only without cursor (false). */
	void ApplyUIInputMode(bool bUIInput);

	/** @brief Everything that currently wants the cursor. Weak, so a destroyed requester never keeps it on. */
	TSet<TWeakObjectPtr<UObject>> UIInputRequesters;

	/** @brief True while this controller has switched to Game and UI for the requesters. */
	bool bUIInputModeActive = false;
};
