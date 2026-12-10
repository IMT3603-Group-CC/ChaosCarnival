#include "ShopTransactionComponent.h"
#include "Inventory/InventoryComponent.h"
#include "Items/ItemDefinition.h"
#include "Shop/ChaosShopCatalog.h"
#include "Shop/ChaosShopWidget.h"
#include "Shop/ShopCamera.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Engine/World.h"
#include "Camera/PlayerCameraManager.h"
#include "TimerManager.h"
#include "GameFramework/SpringArmComponent.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "GameFramework/PlayerController.h"
#include "Player/ChaosCarnivalPlayerController.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "TurnSystem/TurnManager.h"

UShopTransactionComponent::UShopTransactionComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetIsReplicatedByDefault(true);
}

UInventoryComponent* UShopTransactionComponent::GetInventory() const
{
    const APlayerController* PC = Cast<APlayerController>(GetOwner());
    if (!PC) return nullptr;
    if (UInventoryComponent* Inventory = PC->FindComponentByClass<UInventoryComponent>()) return Inventory;
    if (PC->PlayerState)
    {
        if (UInventoryComponent* Inventory = PC->PlayerState->FindComponentByClass<UInventoryComponent>()) return Inventory;
    }
    return PC->GetPawn() ? PC->GetPawn()->FindComponentByClass<UInventoryComponent>() : nullptr;
}

UTicketComponent* UShopTransactionComponent::GetTickets() const
{
    const APlayerController* PC = Cast<APlayerController>(GetOwner());
    return PC && PC->PlayerState ? PC->PlayerState->FindComponentByClass<UTicketComponent>() : nullptr;
}

bool UShopTransactionComponent::TryPurchase(UItemDefinition* Item)
{
    if (!GetOwner() || !GetOwner()->HasAuthority()) return false;
    FText Message;
    bool bSuccess = false;
    UInventoryComponent* Inventory = GetInventory();
    UTicketComponent* Tickets = GetTickets();
    if (!Item || !UChaosShopCatalog::GetChaosItems().Contains(Item) || Item->Price <= 0)
        Message = NSLOCTEXT("Shop", "Unavailable", "This item is not sold here.");
    else if (!Inventory || !Tickets)
        Message = NSLOCTEXT("Shop", "NotReady", "Your inventory or tickets are not ready.");
    else if (!Inventory->CanAddItem(Item, 1))
        Message = NSLOCTEXT("Shop", "Full", "Your inventory is full.");
    else if (!Tickets->SpendTickets(Item->Price))
        Message = NSLOCTEXT("Shop", "Poor", "You need more tickets for that chaos!");
    else if (!Inventory->AddItem(Item, 1))
    {
        Tickets->AddTickets(Item->Price);
        Message = NSLOCTEXT("Shop", "Refund", "Purchase failed. Your tickets were refunded.");
    }
    else
    {
        bSuccess = true;
        Message = FText::Format(NSLOCTEXT("Shop", "Bought", "Bought {0}!"), Item->Name);
    }
    ClientPurchaseResult(bSuccess, Message);
    return bSuccess;
}

void UShopTransactionComponent::Server_AttemptPurchase_Implementation(UItemDefinition* Item, int32 Price)
{
    TryPurchase(Item);
}

void UShopTransactionComponent::ClientPurchaseResult_Implementation(bool bSuccess, const FText& Message)
{
    OnPurchaseResult.Broadcast(bSuccess, Message);
}

void UShopTransactionComponent::OpenShop(const AActor* ShopTile)
{
    APlayerController* PC = Cast<APlayerController>(GetOwner());
    if (!PC || !PC->IsLocalController()) return;
    if (ShopWidget) return;
    ShopWidget = CreateWidget<UChaosShopWidget>(PC, UChaosShopWidget::StaticClass());
    if (!ShopWidget) return;
    ShopWidget->SetShop(this);
    bPreviousMouseCursor = PC->bShowMouseCursor;

    // The menu slides in when the camera has (nearly) reached the shop, so the flight can be seen.
    if (StartShopCamera(*PC, ShopTile) && GetWorld())
    {
        GetWorld()->GetTimerManager().SetTimer(ShowWidgetTimer, this, &UShopTransactionComponent::ShowShopWidget,
            CameraBlendTime * 0.8f, false);
    }
    else
    {
        ShowShopWidget();
    }
}

void UShopTransactionComponent::ShowShopWidget()
{
    APlayerController* PC = Cast<APlayerController>(GetOwner());
    if (!PC || !ShopWidget || ShopWidget->IsInViewport()) return;
    ShopWidget->AddToViewport(50);
    ShopWidget->PlayIntro();
    if (AChaosCarnivalPlayerController* ChaosPC = Cast<AChaosCarnivalPlayerController>(PC))
    {
        ChaosPC->AddUIInputRequest(this);
    }
    PC->bShowMouseCursor = true;
    // UI only with focus on the shop, so Esc closes the shop instead of opening the pause menu.
    FInputModeUIOnly InputMode;
    InputMode.SetWidgetToFocus(ShopWidget->TakeWidget());
    PC->SetInputMode(InputMode);
}

void UShopTransactionComponent::ClientOpenShop_Implementation(const AActor* ShopTile)
{
    OpenShop(ShopTile);
    // The server holds the turn until this shop closes, so a shop that could not open must not keep it waiting.
    if (!IsShopOpen())
    {
        ServerShopClosed();
    }
}

void UShopTransactionComponent::ServerShopClosed_Implementation()
{
    if (ATurnManager* Turns = Cast<ATurnManager>(UGameplayStatics::GetActorOfClass(this, ATurnManager::StaticClass())))
    {
        Turns->ShopClosed(Cast<APlayerController>(GetOwner()));
    }
}

bool UShopTransactionComponent::StartShopCamera(APlayerController& PC, const AActor* ShopTile)
{
    UWorld* World = GetWorld();
    if (!World || CameraBlendTime <= 0.f) return false;

    if (!ShopTile)
    {
        const AChaosCarnivalPlayerState* PS = PC.GetPlayerState<AChaosCarnivalPlayerState>();
        ShopTile = PS ? PS->CurrentTile.Get() : nullptr;
    }
    APawn* Pawn = PC.GetPawn();
    if (!ShopTile && !Pawn) return false;
    const FVector ShopLocation = ShopTile ? ShopTile->GetActorLocation() : Pawn->GetActorLocation();

    if (AShopCamera* Old = ShopCamera.Get())
    {
        Old->Destroy();
    }
    else
    {
        // Reopened while still flying back from the last shop: go back to the pawn afterwards, not that camera.
        AActor* Current = PC.GetViewTarget();
        ViewBeforeShop = Cast<AShopCamera>(Current) ? Pawn : Current;
    }
    FreezeViewArm(ViewBeforeShop.Get());

    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Spawn.ObjectFlags |= RF_Transient;
    AShopCamera* Camera = World->SpawnActor<AShopCamera>(AShopCamera::StaticClass(), FTransform::Identity, Spawn);
    if (!Camera) return false;

    AActor* Stall = AShopCamera::FindNearestStall(World, ShopLocation, StallSearchRadius, StallClass.LoadSynchronous());
    const FVector ViewFrom = PC.PlayerCameraManager ? PC.PlayerCameraManager->GetCameraLocation() : ShopLocation;
    Camera->Frame(ShopTile, Stall, ViewFrom, {Pawn});
    ShopCamera = Camera;
    PC.SetViewTargetWithBlend(Camera, CameraBlendTime, VTBlend_EaseInOut, 2.f);
    return true;
}

void UShopTransactionComponent::StopShopCamera()
{
    AShopCamera* Camera = ShopCamera.Get();
    if (!Camera) return;
    ShopCamera.Reset();

    APlayerController* PC = Cast<APlayerController>(GetOwner());
    AActor* BackTo = ViewBeforeShop.Get();
    ViewBeforeShop.Reset();
    if (!BackTo && PC) BackTo = PC->GetPawn();
    // Also when closed during the flight in, while the view is still on its way to the shop camera.
    if (PC && BackTo)
    {
        PC->SetViewTargetWithBlend(BackTo, CameraReturnTime, VTBlend_EaseInOut, 2.f);
    }
    // Kept until the view has left it, so the flight back starts from the shop.
    Camera->SetLifeSpan(CameraReturnTime + 0.2f);

    // The view arrives where it left; after that the camera arm may glide after the pawn again.
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().SetTimer(UnfreezeArmTimer, this, &UShopTransactionComponent::UnfreezeViewArm,
            FMath::Max(CameraReturnTime, 0.01f), false);
    }
    else
    {
        UnfreezeViewArm();
    }
}

void UShopTransactionComponent::FreezeViewArm(AActor* View)
{
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().ClearTimer(UnfreezeArmTimer);
    }
    // Still frozen from a shop closed a moment ago: keep that spot.
    if (FrozenArm.IsValid()) return;

    USpringArmComponent* Arm = View ? View->FindComponentByClass<USpringArmComponent>() : nullptr;
    if (Arm && Arm->IsComponentTickEnabled())
    {
        Arm->SetComponentTickEnabled(false);
        FrozenArm = Arm;
    }
}

void UShopTransactionComponent::UnfreezeViewArm()
{
    if (USpringArmComponent* Arm = FrozenArm.Get())
    {
        Arm->SetComponentTickEnabled(true);
    }
    FrozenArm.Reset();
}

void UShopTransactionComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    UnfreezeViewArm();
    Super::EndPlay(EndPlayReason);
}

bool UShopTransactionComponent::IsShopOpen() const
{
    // Also while the camera is still flying to the shop, so Esc (the pause key) can cancel it.
    return ShopWidget != nullptr;
}

void UShopTransactionComponent::CloseShop()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ShowWidgetTimer);
    if (!ShopWidget) return;
    ShopWidget->RemoveFromParent();
    ShopWidget = nullptr;
    StopShopCamera();
    if (AChaosCarnivalPlayerController* ChaosPC = Cast<AChaosCarnivalPlayerController>(GetOwner()))
    {
        // Back to whatever the open HUD panels need, e.g. the cursor for another panel's buttons.
        ChaosPC->RemoveUIInputRequest(this);
        ChaosPC->RefreshUIInputMode();
    }
    else if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
    {
        PC->bShowMouseCursor = bPreviousMouseCursor;
        PC->SetInputMode(FInputModeGameOnly());
    }

    // The turn waits for the shop to close. Not while the game or this player is going away: the controller's EndPlay
    // closes the shop too, and the turn already moves on when a player leaves.
    const UWorld* World = GetWorld();
    const AActor* Owner = GetOwner();
    if (World && !World->bIsTearingDown && Owner && !Owner->IsActorBeingDestroyed())
    {
        ServerShopClosed();
    }
}
