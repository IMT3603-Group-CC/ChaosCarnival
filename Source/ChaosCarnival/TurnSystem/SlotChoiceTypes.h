#pragma once

#include "CoreMinimal.h"
#include "Movement/SlotMachine/SlotSymbolTypes.h"
#include "SlotChoiceTypes.generated.h"

/**
 * @brief One value the active player can pick after a spin: what one reel landed on.
 * Sent from the server to the active player's machine with AChaosCarnivalPlayerController::ClientOfferSlotChoices.
 */
USTRUCT(BlueprintType)
struct CHAOSCARNIVAL_API FSlotChoiceOption
{
	GENERATED_BODY()

	/**
	 * @brief The reel (0-based, left to right). Send it back with ChooseSlotValue.
	 * For a three-of-a-kind jackpot value it is the value's position in the list instead.
	 */
	UPROPERTY(BlueprintReadOnly, Category="Slot Choice")
	int32 ReelIndex = INDEX_NONE;

	/** @brief The symbol the reel landed on, e.g. to pick an icon. */
	UPROPERTY(BlueprintReadOnly, Category="Slot Choice")
	ESlotSymbol Symbol = ESlotSymbol::None;

	/** @brief Display name of the symbol ("Apple", "Seven"...). */
	UPROPERTY(BlueprintReadOnly, Category="Slot Choice")
	FText SymbolName;

	/** @brief How many tiles the player moves when they pick this reel. */
	UPROPERTY(BlueprintReadOnly, Category="Slot Choice")
	int32 Value = 0;

	/** @brief True for a value offered by a three-of-a-kind jackpot (pick any move). Symbol is None and SymbolName is empty. */
	UPROPERTY(BlueprintReadOnly, Category="Slot Choice")
	bool bJackpot = false;

	/**
	 * @brief True for the "Spin again" option a Rigged Reel adds after the values. Picking it spins the reels again
	 * instead of moving. Its ReelIndex is FSlotChoiceOptions::SpinAgainIndex and Value is 0.
	 */
	UPROPERTY(BlueprintReadOnly, Category="Slot Choice")
	bool bSpinAgain = false;
};

/**
 * @brief Turns a spin's result into the options shown to the active player.
 * Pure data, so it can be tested without a world.
 */
struct CHAOSCARNIVAL_API FSlotChoiceOptions
{
	/**
	 * @brief Builds one option per reel, in reel order.
	 * @param Symbols The symbol each reel landed on (USlotMachineMechanic::GetRolledSymbols).
	 * @param Values The move amount for each reel (the values USlotMachineMechanic::OnSpinFinished reports, which is
	 *        what ChooseMove moves). A reel without a value uses USlotSymbolLibrary::GetStepValue.
	 */
	static TArray<FSlotChoiceOption> MakeOptions(const TArray<ESlotSymbol>& Symbols, const TArray<int32>& Values);

	/**
	 * @brief Builds the options for a three-of-a-kind jackpot: one per move amount, not tied to a reel.
	 * @param Moves The move amounts in order (USlotMachineMechanic::GetMoveOptions).
	 */
	static TArray<FSlotChoiceOption> MakeJackpotOptions(const TArray<int32>& Moves);

	/** @brief ReelIndex of the "Spin again" option. Never a real reel. */
	static constexpr int32 SpinAgainIndex = -2;

	/** @brief The "Spin again" option offered after the values while the player has an extra spin. */
	static FSlotChoiceOption MakeSpinAgainOption();

	/** @brief The symbol's display name, the same text the slot machine's own prompt shows. */
	static FText GetSymbolName(ESlotSymbol Symbol);
};
