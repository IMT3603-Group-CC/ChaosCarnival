#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Items/WeaponItemDefinition.h"
#include "Items/TrapItemDefinition.h"
#include "Items/UtilityItemDefinition.h"
#include "ChaosShopCatalog.generated.h"

UCLASS()
class CHAOSCARNIVAL_API UConfettiCannonItem : public UWeaponItemDefinition
{
	GENERATED_BODY()
public:
	UConfettiCannonItem();
};

UCLASS()
class CHAOSCARNIVAL_API USpringLoadedBoxItem : public UWeaponItemDefinition
{
	GENERATED_BODY()
public:
	USpringLoadedBoxItem();
};

UCLASS()
class CHAOSCARNIVAL_API UTicketTornadoItem : public UWeaponItemDefinition
{
	GENERATED_BODY()
public:
	UTicketTornadoItem();
};

UCLASS()
class CHAOSCARNIVAL_API UPopcornMineItem : public UTrapItemDefinition
{
	GENERATED_BODY()
public:
	UPopcornMineItem();
};

UCLASS()
class CHAOSCARNIVAL_API UGlueGeyserItem : public UTrapItemDefinition
{
	GENERATED_BODY()
public:
	UGlueGeyserItem();
};

UCLASS()
class CHAOSCARNIVAL_API URocketSkatesItem : public UUtilityItemDefinition
{
	GENERATED_BODY()
public:
	URocketSkatesItem();
};

UCLASS()
class CHAOSCARNIVAL_API UBubbleOfTroubleItem : public UUtilityItemDefinition
{
	GENERATED_BODY()
public:
	UBubbleOfTroubleItem();
};

UCLASS()
class CHAOSCARNIVAL_API URiggedReelItem : public UUtilityItemDefinition
{
	GENERATED_BODY()
public:
	URiggedReelItem();
};

UCLASS()
class CHAOSCARNIVAL_API UChaosJuiceItem : public UUtilityItemDefinition
{
	GENERATED_BODY()
public:
	UChaosJuiceItem();
};

/** Native class defaults have stable network identities and need no external data assets. */
UCLASS()
class CHAOSCARNIVAL_API UChaosShopCatalog : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintPure, Category = "Shop")
	static TArray<UItemDefinition*> GetChaosItems();
};
