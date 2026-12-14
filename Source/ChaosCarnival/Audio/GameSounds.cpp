#include "Audio/GameSounds.h"

#include "Core/ChaosCarnivalGameState.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "TurnSystem/TurnManager.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SViewport.h"

namespace
{
	/** A recording in /Game/Audio, like "Board/S_Slot_Lever". */
	TSoftObjectPtr<USoundBase> Recording(const FString& Path)
	{
		const FString Name = FPaths::GetCleanFilename(Path);
		return TSoftObjectPtr<USoundBase>(FSoftObjectPath(FString::Printf(TEXT("/Game/Audio/%s.%s"), *Path, *Name)));
	}

	/** A sound with one recording. */
	FGameSound OneTake(const TCHAR* Path, float Volume = 1.f)
	{
		FGameSound Sound;
		Sound.Takes.Add(Recording(Path));
		Sound.Volume = Volume;
		return Sound;
	}

	/** A sound with the recordings Path_01 to Path_<Count>. */
	FGameSound NumberedTakes(const TCHAR* Path, int32 Count, float Volume = 1.f)
	{
		FGameSound Sound;
		for (int32 Take = 1; Take <= Count; ++Take)
		{
			Sound.Takes.Add(Recording(FString::Printf(TEXT("%s_%02d"), Path, Take)));
		}
		Sound.Volume = Volume;
		return Sound;
	}

	/** If a countdown would start this many seconds late, its "3" is lost, so it is left out. */
	constexpr double CountdownLateness = 0.25;

	/** Seconds after "Step right up!" that the first player is told it's their turn. */
	constexpr float FirstTurnDelay = 2.2f;
}

UGameSounds::UGameSounds()
{
	CategoryName = TEXT("Game");
	SectionName = TEXT("Chaos Carnival Sounds");

	SlotLever = OneTake(TEXT("Board/S_Slot_Lever"));
	SlotSpin = OneTake(TEXT("Board/S_Slot_ReelSpin"), 0.7f);
	SlotReelStop = NumberedTakes(TEXT("Board/S_Slot_ReelStop"), 3);
	BoardHop = NumberedTakes(TEXT("Board/S_Board_Hop"), 4, 0.7f);
	Portal = OneTake(TEXT("UI/S_Lobby_CharacterSwap"));
	TicketsGain = OneTake(TEXT("Board/S_Tile_TicketsGain"));
	TicketsLose = OneTake(TEXT("Board/S_Tile_TicketsLose"));
	MinigameDrumroll = OneTake(TEXT("Board/S_Tile_Minigame"), 0.9f);
	BoardAmbience = OneTake(TEXT("Ambience/S_Ambience_Carnival"), 0.3f);

	StepRightUp = OneTake(TEXT("Barker/S_Barker_StepRightUp"));
	YourTurn = OneTake(TEXT("Barker/S_Barker_YourTurn"));
	MinigameTime = OneTake(TEXT("Barker/S_Barker_MinigameTime"));
	Countdown = OneTake(TEXT("Barker/S_Barker_Countdown"));
	ShopWelcome = OneTake(TEXT("Barker/S_Barker_ShopWelcome"));
	Sold = OneTake(TEXT("Barker/S_Barker_Sold"));
	NotEnoughTickets = OneTake(TEXT("Barker/S_Barker_NotEnoughTickets"));
	GameOver = OneTake(TEXT("Barker/S_Barker_GameOver"));
	Winner = OneTake(TEXT("Barker/S_Barker_Winner"));

	Hurt = NumberedTakes(TEXT("Voices/S_Voice_Hurt"), 4);
	Eliminated = NumberedTakes(TEXT("Voices/S_Voice_Eliminated"), 2);
	Win = NumberedTakes(TEXT("Voices/S_Voice_Win"), 3);
	Taunt = NumberedTakes(TEXT("Voices/S_Voice_Taunt"), 3);
	Shove = NumberedTakes(TEXT("Voices/S_Voice_Shove"), 3);
	Fall = NumberedTakes(TEXT("Voices/S_Voice_Fall"), 2);

	ShieldPop = OneTake(TEXT("Items/S_Item_Bubble_Pop"));

	ShopBell = OneTake(TEXT("Board/S_Tile_Shop"));
	ShopBuy = OneTake(TEXT("UI/S_Shop_Buy"));
	ShopDenied = OneTake(TEXT("UI/S_Shop_Denied"));

	ButtonClick = OneTake(TEXT("UI/S_UI_Click"), 0.7f);
	ButtonHover = OneTake(TEXT("UI/S_UI_Hover"), 0.4f);

	LobbyJoin = OneTake(TEXT("UI/S_Lobby_Join"));
	CharacterSwap = OneTake(TEXT("UI/S_Lobby_CharacterSwap"));
	SecretUnlock = OneTake(TEXT("UI/S_Lobby_SecretUnlock"));

	Cheer = OneTake(TEXT("Crowd/S_Crowd_Cheer"), 0.8f);
	Applause = OneTake(TEXT("Crowd/S_Crowd_Applause"), 0.8f);

	CannonShot = OneTake(TEXT("CannonShow/S_CannonShow_Cannon"));
	CannonLanding = OneTake(TEXT("CannonShow/S_CannonShow_Explosion"), 0.8f);
}

const UGameSounds& UGameSounds::Get()
{
	return *GetDefault<UGameSounds>();
}

USoundBase* UGameSounds::PickTake(const FGameSound& Sound)
{
	TArray<const TSoftObjectPtr<USoundBase>*> Takes;
	for (const TSoftObjectPtr<USoundBase>& Take : Sound.Takes)
	{
		if (!Take.IsNull())
		{
			Takes.Add(&Take);
		}
	}
	return Takes.IsEmpty() ? nullptr : Takes[FMath::RandHelper(Takes.Num())]->LoadSynchronous();
}

UAudioComponent* UGameSounds::Play(const UObject* WorldContextObject, const FGameSound& Sound, float Delay)
{
	return PlaySound(WorldContextObject, PickTake(Sound), Sound.Volume, Delay);
}

UAudioComponent* UGameSounds::PlaySound(const UObject* WorldContextObject, USoundBase* Sound, float Volume, float Delay)
{
	UWorld* World = WorldContextObject && GEngine
		? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
		: nullptr;
	if (!Sound || !World || World->GetNetMode() == NM_DedicatedServer)
	{
		return nullptr;
	}

	if (Delay > 0.f)
	{
		// Held on to, so it can't be unloaded while it waits.
		FTimerHandle Timer;
		World->GetTimerManager().SetTimer(Timer, FTimerDelegate::CreateWeakLambda(World,
			[World, Held = TStrongObjectPtr<USoundBase>(Sound), Volume]()
			{
				PlaySound(World, Held.Get(), Volume);
			}), Delay, false);
		return nullptr;
	}
	return UGameplayStatics::SpawnSound2D(World, Sound, Volume);
}

void UGameSounds::PlayCountdown(const UObject* WorldContextObject, double GoServerTime)
{
	const UWorld* World = WorldContextObject && GEngine
		? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
		: nullptr;
	if (!World)
	{
		return;
	}

	const AGameStateBase* GameState = World->GetGameState();
	const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
	const UGameSounds& Sounds = Get();
	const double Start = GoServerTime - Sounds.CountdownGoSeconds;
	if (Start < Now - CountdownLateness)
	{
		return;
	}
	Play(World, Sounds.Countdown, static_cast<float>(FMath::Max(0.0, Start - Now)));
}

void UTurnSoundSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	UWorld* World = GetWorld();
	GameStateSetHandle = World->GameStateSetEvent.AddUObject(this, &UTurnSoundSubsystem::HandleGameStateSet);
	if (AGameStateBase* GameState = World->GetGameState())
	{
		HandleGameStateSet(GameState);
	}
}

void UTurnSoundSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GameStateSetEvent.Remove(GameStateSetHandle);
		if (AChaosCarnivalGameState* GameState = World->GetGameState<AChaosCarnivalGameState>())
		{
			GameState->OnTurnStateChanged.RemoveAll(this);
		}
	}
	Super::Deinitialize();
}

bool UTurnSoundSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UTurnSoundSubsystem::HandleGameStateSet(AGameStateBase* GameState)
{
	if (AChaosCarnivalGameState* CarnivalGameState = Cast<AChaosCarnivalGameState>(GameState))
	{
		CarnivalGameState->OnTurnStateChanged.AddUniqueDynamic(this, &UTurnSoundSubsystem::HandleTurnStateChanged);
	}
}

void UTurnSoundSubsystem::HandleTurnStateChanged(ETurnPhase Phase, int32 ActivePlayerIndex, int32 RoundNumber)
{
	const UGameSounds& Sounds = UGameSounds::Get();
	const ETurnPhase Previous = static_cast<ETurnPhase>(LastPhase);

	// A turn starts with its player choosing an item.
	if (Phase == ETurnPhase::ItemChoice && (ActivePlayerIndex != LastActivePlayer || RoundNumber != LastRound))
	{
		const bool bOwnTurn = IsLocalPlayersTurn(ActivePlayerIndex);
		if (!bMatchStarted && RoundNumber <= 1)
		{
			UGameSounds::Play(this, Sounds.StepRightUp);
			if (bOwnTurn)
			{
				UGameSounds::Play(this, Sounds.YourTurn, FirstTurnDelay);
			}
		}
		else if (bOwnTurn)
		{
			UGameSounds::Play(this, Sounds.YourTurn);
		}
		bMatchStarted = true;
	}
	else if (Phase == ETurnPhase::PlayingMinigame && Previous != ETurnPhase::PlayingMinigame)
	{
		UGameSounds::Play(this, Sounds.MinigameDrumroll);
		if (Sounds.MinigameTimeChance > 0.f && FMath::FRand() <= Sounds.MinigameTimeChance)
		{
			UGameSounds::Play(this, Sounds.MinigameTime);
		}
	}
	else if (Phase == ETurnPhase::GameOver && Previous != ETurnPhase::GameOver)
	{
		UGameSounds::Play(this, Sounds.GameOver);
	}

	LastPhase = static_cast<uint8>(Phase);
	LastActivePlayer = ActivePlayerIndex;
	LastRound = RoundNumber;
}

bool UTurnSoundSubsystem::IsLocalPlayersTurn(int32 ActivePlayerIndex) const
{
	// The world's own list, which every world has, even one made for a test.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		const AChaosCarnivalPlayerState* Player =
			Controller && Controller->IsLocalController() ? Controller->GetPlayerState<AChaosCarnivalPlayerState>() : nullptr;
		if (Player && Player->BoardPlayerIndex == ActivePlayerIndex)
		{
			return true;
		}
	}
	return false;
}

/** Watches the mouse for UButtonSoundSubsystem and plays the button sounds. Never stops the mouse event. */
class FButtonSoundListener : public IInputProcessor
{
public:
	explicit FButtonSoundListener(UButtonSoundSubsystem& InOwner) : Owner(&InOwner) {}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override
	{
		// A hidden mouse, like while the board is played, hovers nothing.
		const TSharedPtr<SWidget> Button = Cursor->GetType() == EMouseCursor::None
			? nullptr
			: FindButton(SlateApp, Cursor->GetPosition());
		if (Button && Button != HoveredButton.Pin())
		{
			Play(UGameSounds::Get().ButtonHover);
		}
		HoveredButton = Button;
	}

	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && FindButton(SlateApp, MouseEvent.GetScreenSpacePosition()))
		{
			Play(UGameSounds::Get().ButtonClick);
		}
		return false;
	}

	virtual const TCHAR* GetDebugName() const override { return TEXT("ButtonSounds"); }

private:
	/**
	 * The button under the mouse, if it can be clicked and is in this game's window. In the editor several players
	 * can play in their own windows, and each only plays the sounds for its own.
	 */
	TSharedPtr<SWidget> FindButton(FSlateApplication& SlateApp, const FVector2D& ScreenPosition) const
	{
		const UButtonSoundSubsystem* Subsystem = Owner.Get();
		const UGameInstance* GameInstance = Subsystem ? Subsystem->GetGameInstance() : nullptr;
		const UGameViewportClient* Viewport = GameInstance ? GameInstance->GetGameViewportClient() : nullptr;
		const TSharedPtr<SViewport> GameViewport = Viewport ? Viewport->GetGameViewportWidget() : nullptr;
		if (!GameViewport)
		{
			return nullptr;
		}

		const FWidgetPath Path = SlateApp.LocateWindowUnderMouse(ScreenPosition, SlateApp.GetInteractiveTopLevelWindows());
		if (!Path.IsValid() || !Path.ContainsWidget(GameViewport.Get()))
		{
			return nullptr;
		}
		// The innermost button: UMG buttons are SButtons, and anything in one (its text, its picture) is under it.
		static const FName ButtonType(TEXT("SButton"));
		for (int32 Index = Path.Widgets.Num() - 1; Index >= 0; --Index)
		{
			const TSharedRef<SWidget>& Widget = Path.Widgets[Index].Widget;
			if (Widget->GetType() == ButtonType)
			{
				return Widget->IsEnabled() ? TSharedPtr<SWidget>(Widget) : nullptr;
			}
		}
		return nullptr;
	}

	void Play(const FGameSound& Sound) const
	{
		const UButtonSoundSubsystem* Subsystem = Owner.Get();
		if (const UGameInstance* GameInstance = Subsystem ? Subsystem->GetGameInstance() : nullptr)
		{
			UGameSounds::Play(GameInstance->GetWorld(), Sound);
		}
	}

	TWeakObjectPtr<UButtonSoundSubsystem> Owner;

	/** The button the mouse was over last frame, so its hover sound plays once. */
	TWeakPtr<SWidget> HoveredButton;
};

void UButtonSoundSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (FSlateApplication::IsInitialized() && !IsRunningDedicatedServer() && !IsRunningCommandlet())
	{
		Listener = MakeShared<FButtonSoundListener>(*this);
		FSlateApplication::Get().RegisterInputPreProcessor(Listener);
	}
}

void UButtonSoundSubsystem::Deinitialize()
{
	if (Listener && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(Listener);
	}
	Listener.Reset();

	Super::Deinitialize();
}

#if WITH_DEV_AUTOMATION_TESTS

#include "Items/ItemDefinition.h"
#include "Misc/AutomationTest.h"
#include "Shop/ChaosShopCatalog.h"
#include "Sound/SoundWave.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGameSoundsTest,
	"ChaosCarnival.Audio.GameSounds",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/**
 * Every sound in Project Settings > Chaos Carnival Sounds and on the shop's items is a recording that loads,
 * the looping ones loop, and the barker's "GO!" is inside the countdown recording.
 */
bool FGameSoundsTest::RunTest(const FString& Parameters)
{
	const UGameSounds& Sounds = UGameSounds::Get();
	int32 Checked = 0;
	for (TFieldIterator<FStructProperty> It(UGameSounds::StaticClass()); It; ++It)
	{
		if (It->Struct != FGameSound::StaticStruct())
		{
			continue;
		}
		const FGameSound* Sound = It->ContainerPtrToValuePtr<FGameSound>(&Sounds);
		TestFalse(*FString::Printf(TEXT("%s has a recording"), *It->GetName()), Sound->Takes.IsEmpty());
		for (const TSoftObjectPtr<USoundBase>& Take : Sound->Takes)
		{
			TestNotNull(*FString::Printf(TEXT("%s: %s loads"), *It->GetName(), *Take.ToString()), Take.LoadSynchronous());
		}
		++Checked;
	}
	TestTrue(TEXT("All 37 of the game's sounds were checked"), Checked >= 37);
	TestEqual(TEXT("The hurt voice has four takes to pick from"), Sounds.Hurt.Takes.Num(), 4);

	for (const FGameSound* Loop : {&Sounds.SlotSpin, &Sounds.BoardAmbience})
	{
		const USoundWave* Wave = Cast<USoundWave>(UGameSounds::PickTake(*Loop));
		TestTrue(*FString::Printf(TEXT("%s loops"), *GetNameSafe(Wave)), Wave && Wave->bLooping);
	}
	const USoundBase* Countdown = UGameSounds::PickTake(Sounds.Countdown);
	TestTrue(TEXT("GO! is inside the countdown recording"), Countdown && Sounds.CountdownGoSeconds < Countdown->GetDuration());

	for (const UItemDefinition* Item : UChaosShopCatalog::GetChaosItems())
	{
		const FString Name = Item->Name.ToString();
		TestFalse(*FString::Printf(TEXT("%s makes a sound when used"), *Name), Item->UseAction.Sounds.IsEmpty());
		for (const FItemActionSound& Sound : Item->UseAction.Sounds)
		{
			TestNotNull(*FString::Printf(TEXT("%s: %s loads"), *Name, *Sound.Sound.ToString()), Sound.Sound.LoadSynchronous());
			TestTrue(*FString::Printf(TEXT("%s: its sound plays during the action"), *Name), Sound.Seconds < Item->UseAction.Seconds);
		}
		if (Item->Type == EItemType::Trap)
		{
			TestNotNull(*FString::Printf(TEXT("%s makes a sound when it goes off"), *Name), Item->HitSound.LoadSynchronous());
		}
	}
	return true;
}

#endif
