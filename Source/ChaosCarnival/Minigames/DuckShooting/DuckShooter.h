#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GenericPlatform/ICursor.h"
#include "DuckShooter.generated.h"

class AChaosCarnivalPlayerController;
class ADuckShootingMinigame;
class ADuckTarget;
class UCameraComponent;
class USceneComponent;
class USoundBase;

/**
 * What each player controls in Duck Shooting: a camera facing the booth, and click to shoot.
 *
 * The player aims with the mouse cursor, shown as a crosshair, and shoots with the left mouse button.
 * Their own machine checks which duck is under the cursor and asks the server to count the hit.
 * The server gives the duck to the player whose shot arrives first.
 */
UCLASS()
class CHAOSCARNIVAL_API ADuckShooter : public APawn
{
	GENERATED_BODY()

public:
	ADuckShooter();

	/**
	 * Server only: connects the pawn to the minigame its hits count in.
	 *
	 * @param InMinigame The minigame being played
	 */
	void SetMinigame(ADuckShootingMinigame* InMinigame);

	/**
	 * Server to this player's machine: starts the barker's countdown there, so its "GO!" comes when shots start
	 * to count. The minigame only runs on the server, so it tells each player through their pawn.
	 *
	 * @param GoServerTime When shots start to count, in server time
	 */
	UFUNCTION(Client, Reliable)
	void ClientPlayCountdown(double GoServerTime);

	/** Gets the points this player has scored. */
	UFUNCTION(BlueprintPure, Category = "Duck Shooting")
	int32 GetScore() const { return Score; }

	/** Gets how many shots this player has missed in a row since their last hit or penalty. */
	UFUNCTION(BlueprintPure, Category = "Duck Shooting")
	int32 GetMissStreak() const { return MissStreak; }

	/** Gets the seconds left before the minigame ends, or 0 before it starts. Works on every machine. */
	UFUNCTION(BlueprintPure, Category = "Duck Shooting")
	float GetTimeRemaining() const;

protected:
	/** Shoots with the left mouse button. */
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	/** Shows the crosshair when the player takes control, and gives back their cursor when they leave. */
	virtual void NotifyControllerChanged() override;

	/** Gives back the player's cursor when the minigame ends. */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	/** Shoots at whatever is under the cursor. Runs on the player's own machine. Does nothing before GO. */
	void Shoot();

	/**
	 * Asks the server to count a shot.
	 *
	 * @param Duck The duck under the player's cursor, or nullptr if the shot missed
	 */
	UFUNCTION(Server, Reliable)
	void ServerShoot(ADuckTarget* Duck);

	/** Shows the mouse cursor as a crosshair and lets the player click in the game. */
	void ShowCrosshair(AChaosCarnivalPlayerController* PlayerController);

	/** Puts the cursor shape back and ends this pawn's cursor request. */
	void HideCrosshair();

	/** Gets the server's game time, which every machine knows. */
	double GetServerTime() const;

	UPROPERTY(VisibleAnywhere, Category = "Duck Shooting")
	TObjectPtr<USceneComponent> Root;

	/** What the player looks through, at eye height above the spawn point. */
	UPROPERTY(VisibleAnywhere, Category = "Duck Shooting")
	TObjectPtr<UCameraComponent> Camera;

	/** The points this player has scored, sent to their machine so a HUD can show it. */
	UPROPERTY(Replicated)
	int32 Score = 0;

	/** Misses in a row since the last hit or penalty, sent to their machine so a HUD can warn them. */
	UPROPERTY(Replicated)
	int32 MissStreak = 0;

	/**
	 * When the minigame ends, in server time. Sent to the player's machine so their HUD can count down.
	 * 0 until GO, which is also how the player's machine knows shots don't count yet.
	 */
	UPROPERTY(Replicated)
	double EndTime = 0.0;

	/** Played on the player's own machine every time they shoot, hit or miss. */
	UPROPERTY(EditAnywhere, Category = "Duck Shooting|Sounds")
	TSoftObjectPtr<USoundBase> ShotSound;

	/** Server only. */
	TWeakObjectPtr<ADuckShootingMinigame> Minigame;

	/** The controller showing the crosshair, on the player's own machine. */
	TWeakObjectPtr<AChaosCarnivalPlayerController> CrosshairController;

	/** The cursor shape before the crosshair, restored when they leave. */
	TEnumAsByte<EMouseCursor::Type> PrevMouseCursor = EMouseCursor::Default;
};
