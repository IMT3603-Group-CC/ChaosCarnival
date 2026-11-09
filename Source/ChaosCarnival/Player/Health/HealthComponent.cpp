#include "HealthComponent.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"
#include "Settings/ChaosCarnivalSettings.h"

/**
 * @brief Sets up the component: no ticking, replicated, and initialized on spawn.
 */
UHealthComponent::UHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	bWantsInitializeComponent = true;
	SetIsReplicatedByDefault(true);
}

/**
 * @brief Sets starting health from Project Settings (server only).
 * During seamless travel, CopyFrom runs afterwards and overwrites these values.
 */
void UHealthComponent::InitializeComponent()
{
	Super::InitializeComponent();

	if (IsServer())
	{
		MaxHealth = GetDefault<UChaosCarnivalSettings>()->MaxHealth;
		Health = MaxHealth;
	}
}


/**
 * @brief Registers which properties replicate from the server to clients.
 *
 * Health, MaxHealth, bIsDead and LastDamageInfo are sent to all clients,
 * so UI can show each player's health and what caused their last hit.
 *
 * @param OutLifetimeProps Output array of replicated properties.
 */
void UHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UHealthComponent, Health);
	DOREPLIFETIME(UHealthComponent, MaxHealth);
	DOREPLIFETIME(UHealthComponent, bIsDead);
	DOREPLIFETIME(UHealthComponent, LastDamageInfo);
}

/**
 * @brief Reduces health and records where the damage came from (server only).
 * Triggers death at zero.
 * @param DamageInfo The hit. Amount must be positive; the rest is optional.
 * @return Damage actually applied.
 */
int32 UHealthComponent::ApplyDamage(const FDamageInfo& DamageInfo)
{
	if (!IsServer() || DamageInfo.Amount <= 0 || bIsDead) return 0;

	const int32 Old = Health;
	Health = FMath::Max(0, Health - DamageInfo.Amount);
	const int32 Applied = Old - Health;

	LastDamageInfo = DamageInfo;
	LastDamageInfo.Amount = Applied; // store what was actually applied

	OnHealthChanged.Broadcast(Health, MaxHealth, Health - Old);
	OnDamaged.Broadcast(LastDamageInfo, Health);

	if (Health == 0)
	{
		HandleDeath();
	}

	GetOwner()->ForceNetUpdate(); // send the change to clients right away
	return Applied;
}

/**
 * @brief Restores health, capped at MaxHealth (server only).
 * @param Amount Health to restore. Must be positive.
 * @return Health actually restored.
 */
int32 UHealthComponent::Heal(int32 Amount)
{
	if (!IsServer() || Amount <= 0 || bIsDead) return 0;

	const int32 Old = Health;
	Health = FMath::Min(MaxHealth, Health + Amount);
	if (Health != Old)
	{
		OnHealthChanged.Broadcast(Health, MaxHealth, Health - Old);
		GetOwner()->ForceNetUpdate();
	}
	return Health - Old;
}

/**
 * @brief Copies health values from another component (used during seamless travel).
 *
 * @param Other The component to copy from.
 */
void UHealthComponent::CopyFrom(const UHealthComponent& Other)
{
	Health = Other.Health;
	MaxHealth = Other.MaxHealth;
	bIsDead = Other.bIsDead;
}

/**
 * @brief Called on clients when Health replicates from the server.
 *
 * @param OldHealth Previous health value.
 */
void UHealthComponent::OnRep_Health(int32 OldHealth)
{
	OnHealthChanged.Broadcast(Health, MaxHealth, Health - OldHealth);
}

/**
 * @brief Called on clients when bIsDead replicates from the server.
 */
void UHealthComponent::OnRep_IsDead()
{
	if (bIsDead)
	{
		OnDied.Broadcast(GetOwner());
	}
}

/**
 * @brief Checks if this component is running on the server.
 * @return true if server; false otherwise.
 */
bool UHealthComponent::IsServer() const
{
	const AActor* Owner = GetOwner();
	return Owner && Owner->HasAuthority();
}

/**
 * @brief Handles the death of the actor.
 */
void UHealthComponent::HandleDeath()
{
	if (bIsDead) return;

	bIsDead = true;
	OnDied.Broadcast(GetOwner());
}