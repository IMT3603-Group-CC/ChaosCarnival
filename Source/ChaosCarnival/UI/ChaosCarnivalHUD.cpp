#include "ChaosCarnivalHUD.h"
#include "CarnivalHudWidget.h"
#include "Monsters/BoardMonsterManager.h"
#include "Monsters/BoardMonster.h"
#include "Monsters/MonsterSpawnCamera.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "UI/SabotageFeed/SabotageFeedWidget.h"
#include "Settings/ChaosCarnivalSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"

/**
 * @brief Loads the HUD widget class and adds the widget to the screen, then adds the HUD panels.
 */
void AChaosCarnivalHUD::BeginPlay()
{
	Super::BeginPlay();

	APlayerController* PC = GetOwningPlayerController();
	if (!PC)
	{
		UE_LOG(LogTemp, Warning, TEXT("ChaosCarnivalHUD: no player controller found."));
		return;
	}

	// A missing card HUD should not stop the panels from appearing.
	if (UClass* WidgetClass = HudWidgetClass.LoadSynchronous())
	{
		HudWidget = CreateWidget<UCarnivalHudWidget>(PC, WidgetClass);
		if (HudWidget)
		{
			HudWidget->AddToViewport();
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("ChaosCarnivalHUD: no HUD widget class found."));
	}

	CreatePanels(PC);

	SabotageFeed = CreateWidget<USabotageFeedWidget>(PC, USabotageFeedWidget::StaticClass());
	if (SabotageFeed)
	{
		SabotageFeed->AddToViewport(SabotageFeedZOrder);
		TActorIterator<ABoardMonsterManager> Manager(GetWorld());
		if (Manager)
		{
			MonsterManager = *Manager;
			Manager->OnStatusChanged.AddUObject(this, &ThisClass::RefreshMonsterStatus);
			RefreshMonsterStatus();
		}
	}
}

void AChaosCarnivalHUD::DrawHUD()
{
	Super::DrawHUD();
	auto* Thorn = MonsterManager.IsValid() ? Cast<AThornmantle>(MonsterManager->ActiveMonster) : nullptr;
	if (!Canvas || !Thorn || Thorn->State != EMonsterState::SelectingTile)
		return;
	APlayerController* PC = GetOwningPlayerController();
	auto* Camera = PC ? PC->PlayerCameraManager.Get() : nullptr;
	if (!Camera || Camera->GetCameraLocation().Z - Thorn->GetActorLocation().Z < 1500)
		return;
	const auto* Shot = Camera->FindCameraModifierByClass(UMonsterSpawnCamera::StaticClass());
	if (!Shot || Shot->IsDisabled())
		return;

	const FVector Screen = Canvas->Project(Thorn->GetActorLocation());
	const FVector2D Tip(Screen.X, Screen.Y - 5);
	const float Size = FMath::Clamp(Canvas->SizeY * .016f, 7.f, 18.f);
	for (float Side : {-1.f, 1.f})
	{
		const FVector2D Wing = Tip + FVector2D(Side * Size, -Size);
		Canvas->K2_DrawLine(Wing, Tip, 5.f, FLinearColor::Black);
		Canvas->K2_DrawLine(Wing, Tip, 3.f, FLinearColor(.52f, 1.f, .22f));
	}
}

void AChaosCarnivalHUD::RefreshMonsterStatus()
{
	if (!SabotageFeed) return;
	TArray<FText> Statuses;
	if (MonsterManager.IsValid())
		for (const ABoardMonster* Monster : MonsterManager->Monsters)
			if (IsValid(Monster)) Statuses.Add(Monster->Status());
	SabotageFeed->SetMonsterStatus(FText::Join(FText::FromString(TEXT("\n")), Statuses));
}

void AChaosCarnivalHUD::ShowSabotageMessage(const APlayerState* By, const APlayerState* To, const FText& Message, bool bMonsterMessage)
{
	if (!SabotageFeed)
	{
		return;
	}

	const APlayerState* Local = GetOwningPlayerController() ? GetOwningPlayerController()->PlayerState.Get() : nullptr;
	const ESabotageMessageTone Tone = Local && To == Local ? ESabotageMessageTone::HitYou
		: Local && By == Local ? ESabotageMessageTone::ByYou
		: ESabotageMessageTone::Others;
	SabotageFeed->AddMessage(Message, Tone, bMonsterMessage);
}

void AChaosCarnivalHUD::HideBoardHud()
{
	if (HudWidget)
	{
		HudWidget->RemoveFromParent();
	}

	if (SabotageFeed)
	{
		SabotageFeed->RemoveFromParent();
	}
}

void AChaosCarnivalHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (UHudPanelWidget* Panel : Panels)
	{
		if (Panel)
		{
			Panel->RemoveFromParent();
		}
	}
	Panels.Reset();

	if (SabotageFeed)
	{
		SabotageFeed->RemoveFromParent();
		SabotageFeed = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

/**
 * @brief Creates every panel set in Project Settings > Game > Chaos Carnival > HUD | Panels.
 * Each panel starts hidden and shows itself when it is needed.
 */
void AChaosCarnivalHUD::CreatePanels(APlayerController* PC)
{
	const UChaosCarnivalSettings* Settings = GetDefault<UChaosCarnivalSettings>();
	const TSoftClassPtr<UHudPanelWidget> PanelClasses[] = {
		Settings->ActionPanelClass,
		Settings->InventoryPanelClass,
		Settings->PathDecisionPanelClass,
		Settings->SlotChoicePanelClass,
		Settings->ShopPanelClass,
		Settings->RoundCounterPanelClass,
		Settings->MinigameReadyPanelClass,
	};

	for (const TSoftClassPtr<UHudPanelWidget>& SoftPanelClass : PanelClasses)
	{
		CreatePanel(PC, SoftPanelClass,
			SoftPanelClass == Settings->MinigameReadyPanelClass ? ReadyPanelZOrder : PanelZOrder);
	}

	CreatePanel(PC, Settings->PauseMenuPanelClass, PauseMenuZOrder);
}

void AChaosCarnivalHUD::CreatePanel(APlayerController* PC, const TSoftClassPtr<UHudPanelWidget>& SoftPanelClass, int32 ZOrder)
{
	// Not set yet: the panel has not been made.
	if (SoftPanelClass.IsNull())
	{
		return;
	}

	UClass* PanelClass = SoftPanelClass.LoadSynchronous();
	if (!PanelClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("ChaosCarnivalHUD: could not load HUD panel class %s."), *SoftPanelClass.ToString());
		return;
	}

	UHudPanelWidget* Panel = CreateWidget<UHudPanelWidget>(PC, PanelClass);
	if (!Panel)
	{
		UE_LOG(LogTemp, Warning, TEXT("ChaosCarnivalHUD: could not create HUD panel %s."), *PanelClass->GetName());
		return;
	}

	Panel->AddToViewport(ZOrder);
	Panels.Add(Panel);
}

UHudPanelWidget* AChaosCarnivalHUD::FindPanelByClass(TSubclassOf<UHudPanelWidget> PanelClass) const
{
	if (!PanelClass)
	{
		return nullptr;
	}

	for (UHudPanelWidget* Panel : Panels)
	{
		if (Panel && Panel->IsA(PanelClass))
		{
			return Panel;
		}
	}
	return nullptr;
}
