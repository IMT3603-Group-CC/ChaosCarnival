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

protected:
	virtual void SetupInputComponent() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void ChooseBoardPath(int32 ChoiceIndex);
	int32 PendingPathCount = 0;
	int32 PendingPathRequestId = 0;
};
