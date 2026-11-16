#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "ChaosCarnivalPlayerController.generated.h"

UCLASS()
class CHAOSCARNIVAL_API AChaosCarnivalPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	UFUNCTION(Client, Reliable)
	void ClientOfferBoardPaths(const TArray<FString>& Labels, int32 PlayerIndex, int32 RequestId);

	UFUNCTION(Client, Reliable)
	void ClientClearBoardPaths();

	UFUNCTION(Server, Reliable)
	void ServerChooseBoardPath(int32 ChoiceIndex, int32 RequestId);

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
	void ChooseBoardPath(int32 ChoiceIndex);
	int32 PendingPathCount = 0;
	int32 PendingPathRequestId = 0;

	/** @brief Drops requesters that were destroyed without removing their request. */
	void RemoveStaleUIInputRequests();

	/** @brief Switches between Game and UI with cursor (true) and Game Only without cursor (false). */
	void ApplyUIInputMode(bool bUIInput);

	/** @brief Everything that currently wants the cursor. Weak, so a destroyed requester never keeps it on. */
	TSet<TWeakObjectPtr<UObject>> UIInputRequesters;

	/** @brief True while this controller has switched to Game and UI for the requesters. */
	bool bUIInputModeActive = false;
};
