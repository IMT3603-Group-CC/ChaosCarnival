#include "UI/MainMenu/MainMenuFlyover.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Level.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "Styling/CoreStyle.h"
#include "TurnSystem/BoardPathTypes.h"
#include "TurnSystem/TurnManager.h"
#include "UI/CarnivalPalette.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace MainMenuFlyoverConstants
{
	/** How much route is laid out past the point the camera looks at, in cm, so the camera never runs out of route. */
	constexpr double RouteMargin = 2000.0;

	/** Most tiles read from a board, in case the tile links are broken. */
	constexpr int32 MaxTiles = 4096;

	/** Most tiles added to the route at once, in case tiles in a loop all sit on the same spot. */
	constexpr int32 MaxTilesPerExtend = 64;

	/** How close to the end of a path that leads nowhere the camera gets before sweeping away, as a share of LookAheadDistance. */
	constexpr double DeadEndSweepShare = 0.75;

	/** How far out from the middle of the board the intro starts, as a share of the board's size. */
	constexpr double IntroRadiusShare = 0.5;

	/** How many least-visited tiles ahead of a sweep's landing spot count when picking it. About 12 tiles is 4000 cm of path. */
	constexpr int32 MaxFreshTiles = 12;

	/** Above the menu widgets and the tent curtain. */
	constexpr int32 SplashZOrder = 10000;
}

namespace MainMenuFlyoverSplash
{
	/**
	 * The games that have shown the splash screen. A game instance lasts from start to quit, so coming back to the menu
	 * from a match skips it. Several, because play in editor runs one game per window.
	 */
	TArray<TWeakObjectPtr<const UGameInstance>> GamesShown;

	/** True the first time it is asked for this game, false after that. */
	bool TakeFirstShow(const UGameInstance* GameInstance)
	{
		GamesShown.RemoveAll([](const TWeakObjectPtr<const UGameInstance>& Game) { return !Game.IsValid(); });
		if (!GameInstance || GamesShown.Contains(GameInstance))
		{
			return false;
		}
		GamesShown.Add(GameInstance);
		return true;
	}
}

AMainMenuFlyover::AMainMenuFlyover()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
	Camera->SetFieldOfView(70.f);
}

/**
 * Takes over the local player's view, blacks out the screen and starts loading the board level.
 */
void AMainMenuFlyover::BeginPlay()
{
	Super::BeginPlay();

	Random = RandomSeed != 0 ? FRandomStream(RandomSeed) : FRandomStream(FMath::Rand());

	ShowSplash();

	// Until the board is in, the camera stays where the actor was placed.
	CurrentPose.Location = Camera->GetComponentLocation();
	CurrentPose.LookAt = CurrentPose.Location + Camera->GetForwardVector();

	TSoftObjectPtr<UWorld> Level = BoardLevel;
	if (Level.IsNull())
	{
		Level = GetDefault<UChaosCarnivalSettings>()->BoardMap;
	}

	if (Level.IsNull())
	{
		UE_LOG(LogTemp, Warning,
			TEXT("MainMenuFlyover: no board level. Set Board Level on the flyover or Board Map in the Chaos Carnival project settings."));
		State = EFlightState::Hold;
		ClaimView();
		return;
	}

	// Loaded where it was made, so the tiles are where the board level has them.
	bool bLoading = false;
	BoardStreaming = ULevelStreamingDynamic::LoadLevelInstanceBySoftObjectPtr(
		this,
		Level,
		FVector::ZeroVector,
		FRotator::ZeroRotator,
		bLoading
	);

	if (!bLoading || !BoardStreaming)
	{
		UE_LOG(LogTemp, Warning, TEXT("MainMenuFlyover: could not load %s."), *Level.ToString());
		BoardStreaming = nullptr;
		State = EFlightState::Hold;
		ClaimView();
		return;
	}

	BoardStreaming->OnLevelShown.AddDynamic(this, &AMainMenuFlyover::HandleBoardShown);
	State = EFlightState::Loading;
	ClaimView();
}

/**
 * Stops listening to the board level. Unloads it if only this actor is going away; leaving the menu level unloads it anyway.
 */
void AMainMenuFlyover::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveSplash();

	if (BoardStreaming)
	{
		BoardStreaming->OnLevelShown.RemoveAll(this);
		if (EndPlayReason == EEndPlayReason::Destroyed)
		{
			BoardStreaming->SetIsRequestingUnloadAndRemoval(true);
		}
		BoardStreaming = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void AMainMenuFlyover::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	ClaimView();
	TickSplash(DeltaSeconds);

	switch (State)
	{
	case EFlightState::Loading:
		// In case the level was shown before OnLevelShown was bound, or while the splash screen was up.
		if (!IsSplashCovering() && BoardStreaming && BoardStreaming->IsLevelVisible())
		{
			HandleBoardShown();
		}
		break;
	case EFlightState::Transition:
		TickTransition(DeltaSeconds);
		break;
	case EFlightState::Cruise:
		TickCruise(DeltaSeconds);
		break;
	default:
		break;
	}
}

APlayerController* AMainMenuFlyover::GetLocalPlayerController() const
{
	UWorld* World = GetWorld();
	return World && GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
}

/**
 * Called every frame, because the board level can take the view when it is shown
 * (e.g. a camera set to Auto Activate for Player 0), and the player may not exist yet in BeginPlay.
 */
void AMainMenuFlyover::ClaimView()
{
	APlayerController* PlayerController = GetLocalPlayerController();
	if (!PlayerController)
	{
		return;
	}

	// Possessing a pawn would otherwise switch the view to the pawn.
	PlayerController->bAutoManageActiveCameraTarget = false;
	if (PlayerController->GetViewTarget() != this)
	{
		PlayerController->SetViewTarget(this);
	}

	// Black until the board is in, so the empty menu level is never seen.
	if (State == EFlightState::Loading && PlayerController->PlayerCameraManager)
	{
		PlayerController->PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::Black, false);
	}
}

void AMainMenuFlyover::FadeIn()
{
	if (bFadedIn)
	{
		return;
	}
	bFadedIn = true;

	APlayerController* PlayerController = GetLocalPlayerController();
	if (!PlayerController || !PlayerController->PlayerCameraManager)
	{
		return;
	}

	if (FadeInTime > 0.f)
	{
		PlayerController->PlayerCameraManager->StartCameraFade(1.f, 0.f, FadeInTime, FLinearColor::Black, false, false);
	}
	else
	{
		PlayerController->PlayerCameraManager->StopCameraFade();
	}
}

void AMainMenuFlyover::ShowSplash()
{
	UWorld* World = GetWorld();
	UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr;
	if (!bShowSplash || !Viewport || !MainMenuFlyoverSplash::TakeFirstShow(GetGameInstance()))
	{
		return;
	}

	SplashState = ESplashState::Showing;
	SplashElapsed = 0.f;
	SplashTextOpacity = SplashTextFadeTime > 0.f ? 0.f : 1.f;
	SplashBlackOpacity = 1.f;

	TWeakObjectPtr<AMainMenuFlyover> WeakThis(this);
	auto TextColor = [WeakThis](const FLinearColor& Color)
	{
		return FSlateColor(Color.CopyWithNewOpacity(WeakThis.IsValid() ? WeakThis->SplashTextOpacity : 0.f));
	};

	FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 64);
	TitleFont.LetterSpacing = 60;
	FSlateFontInfo SubtitleFont = FCoreStyle::GetDefaultFontStyle("Italic", 32);
	SubtitleFont.LetterSpacing = 200;

	// Visible, so the menu under it can't be clicked while it is up.
	SplashOverlay = SNew(SBorder)
		.Visibility(EVisibility::Visible)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor_Lambda([WeakThis]
		{
			return FSlateColor(FLinearColor(0.f, 0.f, 0.f, WeakThis.IsValid() ? WeakThis->SplashBlackOpacity : 0.f));
		})
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Center)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.Text(SplashTitle)
				.Font(TitleFont)
				.ColorAndOpacity_Lambda([TextColor] { return TextColor(CarnivalPalette::TarnishedGold); })
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Center)
			.Padding(0.f, 20.f, 0.f, 0.f)
			[
				SNew(STextBlock)
				.Text(SplashSubtitle)
				.Font(SubtitleFont)
				.ColorAndOpacity_Lambda([TextColor] { return TextColor(CarnivalPalette::AgedIvory); })
			]
		];

	Viewport->AddViewportWidgetContent(SplashOverlay.ToSharedRef(), MainMenuFlyoverConstants::SplashZOrder);
}

void AMainMenuFlyover::TickSplash(float DeltaSeconds)
{
	if (SplashState == ESplashState::None)
	{
		return;
	}

	SplashElapsed += DeltaSeconds;
	const auto Progress = [this](float Duration)
	{
		return Duration > 0.f ? FMath::Clamp(SplashElapsed / Duration, 0.f, 1.f) : 1.f;
	};

	switch (SplashState)
	{
	case ESplashState::Showing:
		{
			SplashTextOpacity = Progress(SplashTextFadeTime);
			const bool bBoardReady = State != EFlightState::Loading || (BoardStreaming && BoardStreaming->IsLevelVisible());
			if (bBoardReady && SplashElapsed >= SplashTextFadeTime + SplashHoldTime)
			{
				SplashState = ESplashState::Hiding;
				SplashElapsed = 0.f;
			}
			break;
		}
	case ESplashState::Hiding:
		SplashTextOpacity = 1.f - Progress(SplashTextFadeTime);
		if (SplashElapsed >= SplashTextFadeTime)
		{
			// Tick starts the flight and the camera fade-in this frame; the black fades out with it.
			SplashState = ESplashState::Revealing;
			SplashElapsed = 0.f;
			SplashTextOpacity = 0.f;
		}
		break;
	case ESplashState::Revealing:
		SplashBlackOpacity = 1.f - Progress(FadeInTime);
		if (SplashElapsed >= FadeInTime)
		{
			RemoveSplash();
		}
		break;
	default:
		break;
	}
}

void AMainMenuFlyover::RemoveSplash()
{
	SplashState = ESplashState::None;
	if (!SplashOverlay.IsValid())
	{
		return;
	}

	const UWorld* World = GetWorld();
	if (UGameViewportClient* Viewport = World ? World->GetGameViewport() : nullptr)
	{
		Viewport->RemoveViewportWidgetContent(SplashOverlay.ToSharedRef());
	}
	SplashOverlay.Reset();
}

bool AMainMenuFlyover::IsSplashCovering() const
{
	return SplashState == ESplashState::Showing || SplashState == ESplashState::Hiding;
}

/**
 * Reads the board's tiles from its TurnManager's Start Tile and starts the intro swoop.
 * Without tiles, shows the board from up high instead.
 */
void AMainMenuFlyover::HandleBoardShown()
{
	// While the splash screen is up, Tick starts the flight once it is gone, so the swoop is seen from the start.
	if (State != EFlightState::Loading || IsSplashCovering())
	{
		return;
	}

	AActor* StartTile = nullptr;
	if (const ULevel* Level = BoardStreaming ? BoardStreaming->GetLoadedLevel() : nullptr)
	{
		for (AActor* Actor : Level->Actors)
		{
			const ATurnManager* TurnManager = Cast<ATurnManager>(Actor);
			if (TurnManager && IsValid(TurnManager->StartTile))
			{
				StartTile = TurnManager->StartTile;
				break;
			}
		}
	}

	if (!ReadBoard(StartTile))
	{
		UE_LOG(LogTemp, Warning,
			TEXT("MainMenuFlyover: the board level has no TurnManager with a Start Tile that leads somewhere, so there are no paths to fly."));

		FMenuFlyoverPose Overview;
		Overview.Location = FVector(-IntroHeight * 0.5, 0.0, IntroHeight);
		Overview.LookAt = FVector::ZeroVector;
		ApplyPose(Overview);
		State = EFlightState::Hold;
		FadeIn();
		return;
	}

	StartRouteAt(StartTileIndex);

	// Start high up, part way round the island from the start tile, looking down on the middle of the board.
	const FVector ToStart = Tiles[StartTileIndex].Location - BoardCenter;
	const double StartAngle = ToStart.SizeSquared2D() > UE_KINDA_SMALL_NUMBER ? FMath::Atan2(ToStart.Y, ToStart.X) : 0.0;
	const double IntroAngle = StartAngle + FMath::DegreesToRadians(static_cast<double>(IntroArc));
	const double IntroRadius = BoardRadius * MainMenuFlyoverConstants::IntroRadiusShare;

	FMenuFlyoverPose IntroPose;
	IntroPose.Location = BoardCenter + FVector(
		FMath::Cos(IntroAngle) * IntroRadius,
		FMath::Sin(IntroAngle) * IntroRadius,
		IntroHeight);
	IntroPose.LookAt = BoardCenter;

	ApplyPose(IntroPose);
	StartTransition(IntroPose, IntroDuration, 0.f, 0.f);
	FadeIn();
}

bool AMainMenuFlyover::ReadBoard(AActor* StartTile)
{
	Tiles.Reset();
	VisitCounts.Reset();
	StartTileIndex = INDEX_NONE;

	if (!IsValid(StartTile))
	{
		return false;
	}

	TArray<AActor*> TileActors;
	TMap<AActor*, int32> IndexOfTile;
	auto AddTile = [&](AActor* Tile)
	{
		if (const int32* Found = IndexOfTile.Find(Tile))
		{
			return *Found;
		}
		const int32 Index = TileActors.Add(Tile);
		IndexOfTile.Add(Tile, Index);
		Tiles.AddDefaulted_GetRef().Location = Tile->GetActorLocation();
		return Index;
	};

	StartTileIndex = AddTile(StartTile);

	// Breadth first from the start tile; TileActors doubles as the queue.
	for (int32 Current = 0; Current < TileActors.Num() && TileActors.Num() < MainMenuFlyoverConstants::MaxTiles; ++Current)
	{
		for (AActor* Next : FBoardTileLinks::GetNextTiles(TileActors[Current]))
		{
			// AddTile can grow Tiles, so look Tiles[Current] up after it.
			const int32 NextIndex = AddTile(Next);
			Tiles[Current].Next.AddUnique(NextIndex);
		}
	}

	if (Tiles[StartTileIndex].Next.IsEmpty())
	{
		Tiles.Reset();
		StartTileIndex = INDEX_NONE;
		return false;
	}

	FBox Bounds(ForceInit);
	for (const FMenuFlyoverTile& Tile : Tiles)
	{
		Bounds += Tile.Location;
	}
	BoardCenter = Bounds.GetCenter();

	BoardRadius = 0.0;
	for (const FMenuFlyoverTile& Tile : Tiles)
	{
		BoardRadius = FMath::Max(BoardRadius, FVector::Dist2D(Tile.Location, BoardCenter));
	}

	VisitCounts.Init(0, Tiles.Num());

	UE_LOG(LogTemp, Log, TEXT("MainMenuFlyover: flying over %d board tiles."), Tiles.Num());
	return true;
}

void AMainMenuFlyover::StartRouteAt(int32 TileIndex)
{
	Route.Reset();
	RouteDistance = 0.0;
	RouteEndTile = TileIndex;
	bRouteDeadEnd = false;

	Route.AddPoint(Tiles[TileIndex].Location);
	++VisitCounts[TileIndex];
	ExtendRoute();
}

/**
 * At a fork, takes the branch added to a route the fewest times, so over time every path is flown.
 */
void AMainMenuFlyover::ExtendRoute()
{
	const double WantedAhead = LookAheadDistance + MainMenuFlyoverConstants::RouteMargin;

	for (int32 Added = 0; Added < MainMenuFlyoverConstants::MaxTilesPerExtend && !bRouteDeadEnd; ++Added)
	{
		if (Route.GetLength() - RouteDistance >= WantedAhead)
		{
			return;
		}

		const TArray<int32>& Next = Tiles[RouteEndTile].Next;
		if (Next.IsEmpty())
		{
			bRouteDeadEnd = true;
			return;
		}

		TArray<int32, TInlineAllocator<8>> NextVisitCounts;
		for (const int32 TileIndex : Next)
		{
			NextVisitCounts.Add(VisitCounts[TileIndex]);
		}

		const int32 Picked = Next[FMenuFlyoverMath::PickLeastVisited(NextVisitCounts, Random)];
		Route.AddPoint(Tiles[Picked].Location);
		++VisitCounts[Picked];
		RouteEndTile = Picked;
	}
}

FMenuFlyoverPose AMainMenuFlyover::GetCruisePose(double Distance) const
{
	FMenuFlyoverPose Pose;
	Pose.Location = Route.SampleAtDistance(Distance) + FVector(0.0, 0.0, CruiseHeight);
	Pose.LookAt = Route.SampleAtDistance(Distance + LookAheadDistance) + FVector(0.0, 0.0, LookHeight);
	return Pose;
}

void AMainMenuFlyover::StartTransition(const FMenuFlyoverPose& From, float Duration, float Lift, float Bulge)
{
	TransitionFrom = From;
	TransitionTo = GetCruisePose(RouteDistance);
	TransitionDuration = FMath::Max(Duration, 0.1f);
	TransitionLift = Lift;
	TransitionBulge = Bulge;
	TransitionElapsed = 0.f;
	State = EFlightState::Transition;
}

void AMainMenuFlyover::StartSweep()
{
	const int32 Destination = FMenuFlyoverMath::PickSweepDestination(
		Tiles,
		VisitCounts,
		CurrentPose.Location,
		MainMenuFlyoverConstants::MaxFreshTiles);

	if (Destination == INDEX_NONE)
	{
		// Only reachable if no tile leads anywhere, which ReadBoard rules out.
		State = EFlightState::Hold;
		return;
	}

	const FMenuFlyoverPose From = CurrentPose;
	StartRouteAt(Destination);
	StartTransition(From, SweepDuration, SweepLift, SweepBulge);

	UE_LOG(LogTemp, Verbose, TEXT("MainMenuFlyover: sweeping round the island to tile %d at %s."),
		Destination, *Tiles[Destination].Location.ToCompactString());
}

void AMainMenuFlyover::TickTransition(float DeltaSeconds)
{
	TransitionElapsed += DeltaSeconds;
	const float Linear = FMath::Clamp(TransitionElapsed / TransitionDuration, 0.f, 1.f);
	const float Eased = FMath::SmoothStep(0.f, 1.f, Linear);

	ApplyPose(FMenuFlyoverMath::EvaluateSweep(
		TransitionFrom,
		TransitionTo,
		BoardCenter,
		Eased,
		TransitionLift,
		TransitionBulge));

	if (Linear >= 1.f)
	{
		// The transition ends at rest exactly on the path's pose, so cruising picks up from there without a jump.
		SmoothedPose = TransitionTo;
		CruiseElapsed = 0.f;
		State = EFlightState::Cruise;

		UE_LOG(LogTemp, Verbose, TEXT("MainMenuFlyover: flying along the paths from %s."), *CurrentPose.Location.ToCompactString());
	}
}

void AMainMenuFlyover::TickCruise(float DeltaSeconds)
{
	CruiseElapsed += DeltaSeconds;

	// Ease up to speed after landing, since the transition ends at rest.
	const float SpeedShare = SpeedRampTime > 0.f ? FMath::SmoothStep(0.f, 1.f, CruiseElapsed / SpeedRampTime) : 1.f;
	RouteDistance += CruiseSpeed * SpeedShare * DeltaSeconds;

	ExtendRoute();
	RouteDistance -= Route.TrimBefore(RouteDistance);

	// Follow the path with a lag, which rounds off the corners at the tiles.
	const FMenuFlyoverPose Target = GetCruisePose(RouteDistance);
	const float Follow = SmoothingTime > 0.f ? 1.f - FMath::Exp(-DeltaSeconds / SmoothingTime) : 1.f;
	SmoothedPose.Location = FMath::Lerp(SmoothedPose.Location, Target.Location, Follow);
	SmoothedPose.LookAt = FMath::Lerp(SmoothedPose.LookAt, Target.LookAt, Follow);
	ApplyPose(SmoothedPose);

	const bool bNearDeadEnd = bRouteDeadEnd &&
		Route.GetLength() - RouteDistance <= LookAheadDistance * MainMenuFlyoverConstants::DeadEndSweepShare;
	const bool bSweepDue = SweepInterval > 0.f && CruiseElapsed >= SweepInterval;
	if (bNearDeadEnd || bSweepDue)
	{
		StartSweep();
	}
}

void AMainMenuFlyover::ApplyPose(const FMenuFlyoverPose& Pose)
{
	CurrentPose = Pose;

	const FVector Forward = Pose.LookAt - Pose.Location;
	const FRotator Rotation = Forward.IsNearlyZero() ? Camera->GetComponentRotation() : Forward.Rotation();
	Camera->SetWorldLocationAndRotation(Pose.Location, Rotation);
}
