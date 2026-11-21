#include "UI/TentCurtain/TentCurtainComponent.h"

#include "UI/TentCurtain/TentCurtainWidget.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"

UTentCurtainComponent::UTentCurtainComponent()
{
	SetIsReplicatedByDefault(true);
	WidgetClass = UTentCurtainWidget::StaticClass();
}

void UTentCurtainComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UTentCurtainComponent, bClosed);
	DOREPLIFETIME(UTentCurtainComponent, Title);
}

void UTentCurtainComponent::Close(const FText& InTitle)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}

	Title = InTitle;
	if (bClosed)
	{
		GetOwner()->ForceNetUpdate();
		OnRep_Curtain();
		return;
	}
	Move(true, CloseTime);
}

void UTentCurtainComponent::Open(FSimpleDelegate OnOpened)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}

	if (!bClosed && !IsMoving())
	{
		OnOpened.ExecuteIfBound();
		return;
	}

	PendingOpened.Add(OnOpened);
	if (bClosed)
	{
		Move(false, OpenTime);
	}
}

void UTentCurtainComponent::WhenClosed(FSimpleDelegate OnClosed)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}

	if (bClosed && !IsMoving())
	{
		OnClosed.ExecuteIfBound();
		return;
	}
	PendingClosed.Add(OnClosed);
}

bool UTentCurtainComponent::IsMoving() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimerManager().IsTimerActive(MoveTimer);
}

void UTentCurtainComponent::Move(bool bClose, float Duration)
{
	// Turning around halfway: whatever waited for the other direction goes ahead now, so nothing waits forever.
	TArray<FSimpleDelegate> Interrupted = MoveTemp(bClose ? PendingOpened : PendingClosed);

	bClosed = bClose;
	GetOwner()->ForceNetUpdate();
	// The server does not get OnRep calls, so play the curtain on the host's own screen too.
	OnRep_Curtain();

	GetWorld()->GetTimerManager().ClearTimer(MoveTimer);
	if (Duration > 0.0f)
	{
		GetWorld()->GetTimerManager().SetTimer(MoveTimer, this, &UTentCurtainComponent::FinishMove, Duration, false);
	}
	else
	{
		FinishMove();
	}

	for (const FSimpleDelegate& Callback : Interrupted)
	{
		Callback.ExecuteIfBound();
	}
}

void UTentCurtainComponent::FinishMove()
{
	GetWorld()->GetTimerManager().ClearTimer(MoveTimer);

	// Taken out first, so a callback can close or open the curtain again.
	TArray<FSimpleDelegate> Done = MoveTemp(bClosed ? PendingClosed : PendingOpened);
	for (const FSimpleDelegate& Callback : Done)
	{
		Callback.ExecuteIfBound();
	}
}

/**
 * Shows the curtain on the screen of every local player on this machine: the host's own player on the server,
 * the player on a client. A screen gets its curtain the first time the curtain closes.
 */
void UTentCurtainComponent::OnRep_Curtain()
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer)
	{
		return;
	}

	Widgets.RemoveAll([](const UTentCurtainWidget* Widget) { return !IsValid(Widget); });

	const float Duration = bClosed ? CloseTime : OpenTime;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Controller = It->Get();
		if (!Controller || !Controller->IsLocalController() || !Controller->GetLocalPlayer())
		{
			continue;
		}

		const TObjectPtr<UTentCurtainWidget>* Found = Widgets.FindByPredicate(
			[Controller](const UTentCurtainWidget* Widget) { return Widget->GetOwningPlayer() == Controller; });
		UTentCurtainWidget* Widget = Found ? Found->Get() : nullptr;
		if (!Widget)
		{
			if (!bClosed || !WidgetClass)
			{
				continue;
			}
			Widget = CreateWidget<UTentCurtainWidget>(Controller, WidgetClass);
			if (!Widget)
			{
				continue;
			}
			Widget->AddToViewport(ZOrder);
			Widgets.Add(Widget);
		}

		Widget->SetTitle(Title);
		Widget->SetClosed(bClosed, Duration);
	}
}
