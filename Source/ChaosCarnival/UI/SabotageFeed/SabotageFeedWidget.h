#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SabotageFeedWidget.generated.h"

class UBorder;
class UVerticalBox;

/** @brief Who a sabotage message is about, seen from the player reading it. Picks the message colour. */
UENUM()
enum class ESabotageMessageTone : uint8
{
	/** Something happened to this player (red). */
	HitYou,
	/** This player caused it (green). */
	ByYou,
	/** It was between other players (purple). */
	Others
};

/**
 * @brief Lists what items did to whom at the top of the screen, e.g. "Player 1 hit Player 2 with the Confetti Cannon: -25 health."
 * Each message stays for a few seconds, then fades out. Only the newest few are kept.
 * Created by AChaosCarnivalHUD and filled from AChaosCarnivalPlayerController::ClientShowSabotageMessage.
 * Built in code, so it needs no Widget Blueprint. It never takes clicks.
 */
UCLASS()
class CHAOSCARNIVAL_API USabotageFeedWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** @brief Adds a message under the ones already shown, dropping the oldest if there are too many. */
	void AddMessage(const FText& Message, ESabotageMessageTone Tone, bool bMonsterMessage = false);
	void SetMonsterStatus(const FText& Message);

	/** @brief How many messages are on screen. */
	int32 GetMessageCount() const { return Messages.Num(); }

	/** @brief Seconds a message stays fully visible before it fades. */
	static constexpr float ShowSeconds = 5.f;

	/** @brief Seconds a message takes to fade out. */
	static constexpr float FadeSeconds = 0.75f;

	/** @brief Most messages on screen at once. */
	static constexpr int32 MaxMessages = 4;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	friend class FMonsterMessageLifetimeTest;
	UPROPERTY(Transient)
	TObjectPtr<class UTextBlock> MonsterStatus;
	float MonsterStatusSecondsLeft = 0.f;
	struct FShownMessage
	{
		TWeakObjectPtr<UBorder> Line;
		float SecondsLeft;
	};

	void RemoveMessage(int32 Index);

	UPROPERTY(Transient)
	TObjectPtr<UVerticalBox> List;

	TArray<FShownMessage> Messages;
};
