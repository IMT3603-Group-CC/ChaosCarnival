// Copyright Epic Games, Inc. All Rights Reserved.

#include "MainPlayer.h"
#include "BoardTile.h"

// Sets default values
AMainPlayer::AMainPlayer()
{
 	// Set this character to call Tick() every frame.
	PrimaryActorTick.bCanEverTick = true;

}

// Called when the game starts or when spawned
void AMainPlayer::BeginPlay()
{
	Super::BeginPlay();
	
}

// Called every frame
void AMainPlayer::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

}

// Called to bind functionality to input
void AMainPlayer::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

}

void AMainPlayer::MoveToNextTile()
{
    // It checks if we have a CurrentTile, AND if that tile has a NextTile assigned.
    if (CurrentTile != nullptr && CurrentTile->NextTile != nullptr)
    {
        // Gets the target location 
        FVector TargetLocation = CurrentTile->NextTile->GetActorLocation();

        // Moves the player
        SetActorLocation(TargetLocation);

        // Updates the player's memory 
        CurrentTile = CurrentTile->NextTile;
    }
}

