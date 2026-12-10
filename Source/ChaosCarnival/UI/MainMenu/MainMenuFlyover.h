#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Math/RandomStream.h"
#include "UI/MainMenu/MainMenuFlyoverTypes.h"
#include "MainMenuFlyover.generated.h"

class APlayerController;
class SWidget;
class UCameraComponent;
class ULevelStreamingDynamic;
class UWorld;

/**
 * @brief The main menu's moving background: a camera flight over the real game board.
 *
 * Loads the board level into the menu level and shows it through its own camera:
 * - Starts high above the island and swoops down onto the start tile.
 * - Glides along the tile paths. At each fork it takes the branch it has flown least, so over time it flies them all.
 * - Every SweepInterval seconds, or at the end of a path, it climbs, circles round the island and dives onto
 *   the part of the board it has flown least.
 *
 * The route comes from the board's tiles (the TurnManager's Start Tile and each tile's links), so paths added
 * to the board are flown without any changes here. The board's gameplay actors stay idle, because the menu has
 * no board players.
 *
 * The first time the menu opens after the game starts, a splash screen ("Chaos Team Productions presents")
 * covers the menu while the board loads. It stays up for at least SplashHoldTime, then the menu and the flight fade in.
 *
 * Place one in the main menu level. Menu widgets show the flight wherever they have no background of their own.
 */
UCLASS()
class CHAOSCARNIVAL_API AMainMenuFlyover : public AActor
{
	GENERATED_BODY()

public:
	AMainMenuFlyover();

	virtual void Tick(float DeltaSeconds) override;

	/** @brief The board level to fly over. If empty, the Board Map from the Chaos Carnival project settings. */
	UPROPERTY(EditAnywhere, Category = "Flyover")
	TSoftObjectPtr<UWorld> BoardLevel;

	/** @brief Seed for the branch choices. 0 picks a new seed every time, so each visit to the menu flies differently. */
	UPROPERTY(EditAnywhere, Category = "Flyover")
	int32 RandomSeed = 0;

	/** @brief How high above the middle of the board the camera starts, in cm. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Intro", meta = (ClampMin = "0", Units = "cm"))
	float IntroHeight = 8000.f;

	/** @brief How long the swoop from up high down to the start tile takes. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Intro", meta = (ClampMin = "0.1", Units = "s"))
	float IntroDuration = 7.f;

	/** @brief How far round the island the camera circles on its way down. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Intro", meta = (ClampMin = "0", ClampMax = "170", Units = "deg"))
	float IntroArc = 120.f;

	/** @brief How long the screen takes to fade in from black once the board has loaded. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Intro", meta = (ClampMin = "0", Units = "s"))
	float FadeInTime = 1.5f;

	/** @brief How high above the tiles the camera flies, in cm. Raise it if the camera clips trees over the paths. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Cruise", meta = (ClampMin = "0", Units = "cm"))
	float CruiseHeight = 450.f;

	/** @brief How fast the camera flies along the paths. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Cruise", meta = (ClampMin = "1", Units = "cm/s"))
	float CruiseSpeed = 350.f;

	/** @brief How far along the path ahead of the camera it looks, in cm. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Cruise", meta = (ClampMin = "1", Units = "cm"))
	float LookAheadDistance = 1200.f;

	/** @brief How high above the tiles the point the camera looks at is, in cm. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Cruise", meta = (Units = "cm"))
	float LookHeight = 100.f;

	/** @brief How softly the camera rounds the corners between tiles. Higher is smoother but lags further behind. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Cruise", meta = (ClampMin = "0", Units = "s"))
	float SmoothingTime = 0.6f;

	/** @brief How long the camera takes to get up to speed after landing on a path. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Cruise", meta = (ClampMin = "0", Units = "s"))
	float SpeedRampTime = 2.f;

	/** @brief Seconds of flying along the paths between sweeps round the island. 0 sweeps only at the end of a path. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Sweep", meta = (ClampMin = "0", Units = "s"))
	float SweepInterval = 30.f;

	/** @brief How long a sweep round the island takes. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Sweep", meta = (ClampMin = "0.1", Units = "s"))
	float SweepDuration = 8.f;

	/** @brief How much the camera climbs in the middle of a sweep, in cm. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Sweep", meta = (ClampMin = "0", Units = "cm"))
	float SweepLift = 2500.f;

	/** @brief How much further out from the middle of the board the camera swings during a sweep, in cm. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Sweep", meta = (ClampMin = "0", Units = "cm"))
	float SweepBulge = 1500.f;

	/** @brief Shows the splash screen the first time the menu opens after the game starts. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Splash")
	bool bShowSplash = true;

	/** @brief The splash screen's big line. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Splash")
	FText SplashTitle = NSLOCTEXT("MainMenuFlyover", "SplashTitle", "Chaos Team Productions");

	/** @brief The smaller line under the title. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Splash")
	FText SplashSubtitle = NSLOCTEXT("MainMenuFlyover", "SplashSubtitle", "Presents");

	/** @brief Least time the text stays fully shown. It stays longer if the board is still loading. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Splash", meta = (ClampMin = "0", Units = "s"))
	float SplashHoldTime = 2.5f;

	/** @brief How long the text takes to fade in, and to fade out again. */
	UPROPERTY(EditAnywhere, Category = "Flyover|Splash", meta = (ClampMin = "0", Units = "s"))
	float SplashTextFadeTime = 0.75f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	enum class EFlightState : uint8
	{
		/** Waiting for the board level. The screen is black. */
		Loading,
		/** Moving along an arc from one pose to another: the intro swoop or a sweep round the island. */
		Transition,
		/** Gliding along the tile paths. */
		Cruise,
		/** No board to fly over. The camera stays where it is. */
		Hold
	};

	enum class ESplashState : uint8
	{
		/** No splash screen. */
		None,
		/** The text fades in and stays until SplashHoldTime has passed and the board has loaded. */
		Showing,
		/** The text fades out. */
		Hiding,
		/** The black behind the text fades out, together with the camera fade-in. */
		Revealing
	};

	UPROPERTY(VisibleAnywhere, Category = "Flyover")
	TObjectPtr<UCameraComponent> Camera;

	/** The loaded board level. */
	UPROPERTY(Transient)
	TObjectPtr<ULevelStreamingDynamic> BoardStreaming;

	/** @brief Reads the board's tiles and starts the intro. */
	UFUNCTION()
	void HandleBoardShown();

	/** @brief Makes this the local player's view, taking it back if something else took it. */
	void ClaimView();

	/** @brief The local player, or null before they exist. */
	APlayerController* GetLocalPlayerController() const;

	/** @brief Fades the screen in from black, once. */
	void FadeIn();

	/** @brief Puts the splash screen over everything, if this is the first menu since the game started. */
	void ShowSplash();

	/** @brief Fades the splash screen's text and black in and out. */
	void TickSplash(float DeltaSeconds);

	/** @brief Takes the splash screen off the screen. */
	void RemoveSplash();

	/** @brief True while the splash text is up, so the flight waits to start until it is gone. */
	bool IsSplashCovering() const;

	/** @brief Copies the tile graph reachable from StartTile into Tiles, and works out the board's middle and size. */
	bool ReadBoard(AActor* StartTile);

	/** @brief Starts a new route at this tile and lays it out far enough ahead to fly. */
	void StartRouteAt(int32 TileIndex);

	/** @brief Adds tiles to the end of the route until it reaches far enough ahead of the camera, or a dead end. */
	void ExtendRoute();

	/** @brief The pose for flying along the route at this distance. */
	FMenuFlyoverPose GetCruisePose(double Distance) const;

	/** @brief Starts moving along an arc round the middle of the board to the start of the route. */
	void StartTransition(const FMenuFlyoverPose& From, float Duration, float Lift, float Bulge);

	/** @brief Starts a sweep round the island onto the longest stretch of path flown least (see PickSweepDestination). */
	void StartSweep();

	void TickTransition(float DeltaSeconds);
	void TickCruise(float DeltaSeconds);

	/** @brief Moves the camera to the pose. */
	void ApplyPose(const FMenuFlyoverPose& Pose);

	EFlightState State = EFlightState::Loading;

	TArray<FMenuFlyoverTile> Tiles;
	/** How many times each tile has been added to a route. */
	TArray<int32> VisitCounts;
	int32 StartTileIndex = INDEX_NONE;
	FVector BoardCenter = FVector::ZeroVector;
	/** The furthest tile from BoardCenter, ignoring height, in cm. */
	double BoardRadius = 0.0;

	FMenuFlyoverRoute Route;
	/** How far along Route the camera is, in cm. */
	double RouteDistance = 0.0;
	/** The tile at the end of Route. */
	int32 RouteEndTile = INDEX_NONE;
	/** True when the tile at the end of Route leads nowhere. */
	bool bRouteDeadEnd = false;

	FMenuFlyoverPose TransitionFrom;
	FMenuFlyoverPose TransitionTo;
	float TransitionDuration = 1.f;
	float TransitionLift = 0.f;
	float TransitionBulge = 0.f;
	float TransitionElapsed = 0.f;

	/** Seconds since the camera landed on the current route. */
	float CruiseElapsed = 0.f;
	FMenuFlyoverPose SmoothedPose;

	/** The pose the camera was last moved to. */
	FMenuFlyoverPose CurrentPose;

	/** True once the screen has started fading in. */
	bool bFadedIn = false;

	ESplashState SplashState = ESplashState::None;
	/** Seconds since SplashState last changed. */
	float SplashElapsed = 0.f;
	float SplashTextOpacity = 0.f;
	float SplashBlackOpacity = 1.f;
	TSharedPtr<SWidget> SplashOverlay;

	FRandomStream Random;
};
