// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BoardTile.generated.h"

UCLASS()
class CHAOSCARNIVAL_API ABoardTile : public AActor
{
	GENERATED_BODY()

public:	
	// Sets default values for this actor's properties
	ABoardTile();

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;

public:
	// Called every frame
	virtual void Tick(float DeltaTime) override;

	// This creates the NextTile variable and makes it visible in the Unreal Editor
	UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category = "Board Path")
	ABoardTile* NextTile;

};
