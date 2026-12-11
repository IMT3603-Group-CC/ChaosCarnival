#if WITH_DEV_AUTOMATION_TESTS

#include "TurnSystem/Testing/ItemTestBoard.h"
#include "Items/WeaponItemDefinition.h"
#include "Items/TrapItemDefinition.h"
#include "Items/UtilityItemDefinition.h"
#include "Shop/ChaosShopCatalog.h"
#include "UI/SabotageFeed/SabotageFeedWidget.h"
#include "Components/TextBlock.h"

namespace SabotageFeedbackTest
{
	/** One message the TurnManager reported. */
	struct FReport
	{
		AChaosCarnivalPlayerState* By = nullptr;
		AChaosCarnivalPlayerState* To = nullptr;
		FString Message;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSabotageFeedbackTest,
	"ChaosCarnival.Items.SabotageFeedback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** Every item effect is reported to the players with who caused it and who it happened to. */
bool FSabotageFeedbackTest::RunTest(const FString& Parameters)
{
	using SabotageFeedbackTest::FReport;

	const TArray<UItemDefinition*> Items = UChaosShopCatalog::GetChaosItems();
	UWeaponItemDefinition* Confetti = Cast<UWeaponItemDefinition>(Items[0]);
	UWeaponItemDefinition* SpringBox = Cast<UWeaponItemDefinition>(Items[1]);
	UTrapItemDefinition* Glue = Cast<UTrapItemDefinition>(Items[4]);
	UUtilityItemDefinition* Bubble = Cast<UUtilityItemDefinition>(Items[6]);
	if (!TestTrue(TEXT("Catalog items"), Confetti && SpringBox && Glue && Bubble
		&& Glue->Effect == ETrapEffect::SkipTurn && Bubble->Effect == EUtilityEffect::Shield))
	{
		return false;
	}

	FItemTestBoard Board;
	if (!Board.Build(*this, 8, 3, Items))
	{
		Board.Destroy();
		return false;
	}
	ATurnManager* Manager = Board.Manager;
	const TArray<AActor*>& Tiles = Board.Tiles;
	AChaosCarnivalPlayerState* Alex = Board.States[0];
	AChaosCarnivalPlayerState* Robin = Board.States[1];
	AChaosCarnivalPlayerState* Kim = Board.States[2];
	Alex->SetPlayerName(TEXT("Alex"));
	Robin->SetPlayerName(TEXT("Robin"));
	Kim->SetPlayerName(TEXT("Kim"));

	TArray<FReport> Reports;
	Manager->OnSabotageReported.AddLambda([&Reports](AChaosCarnivalPlayerState* By, AChaosCarnivalPlayerState* To, const FText& Message)
	{
		Reports.Add({By, To, Message.ToString()});
	});

	auto CheckLast = [this, &Reports](const TCHAR* What, AChaosCarnivalPlayerState* By, AChaosCarnivalPlayerState* To,
		std::initializer_list<const TCHAR*> Words)
	{
		if (!TestTrue(FString::Printf(TEXT("%s is reported"), What), !Reports.IsEmpty()))
		{
			return;
		}
		const FReport& Last = Reports.Last();
		AddInfo(Last.Message);
		TestTrue(FString::Printf(TEXT("%s: reported as caused by the right player"), What), Last.By == By);
		TestTrue(FString::Printf(TEXT("%s: reported as happening to the right player"), What), Last.To == To);
		for (const TCHAR* Word : Words)
		{
			TestTrue(FString::Printf(TEXT("%s: the message names %s"), What, Word), Last.Message.Contains(Word));
		}
	};

	// Round 1. Alex hits Robin.
	Manager->UseInventoryItem(0, Confetti, Robin);
	CheckLast(TEXT("A weapon hit"), Alex, Robin, {TEXT("Alex"), TEXT("Robin"), TEXT("Confetti Cannon"), TEXT("health")});
	Board.FinishTurn(0);

	// Robin puts up a shield, which blocks Kim's push.
	Manager->UseInventoryItem(1, Bubble, nullptr);
	CheckLast(TEXT("A utility item"), Robin, nullptr, {TEXT("Robin"), TEXT("Bubble of Trouble")});
	Board.FinishTurn(1);
	Manager->UseInventoryItem(2, SpringBox, Robin);
	CheckLast(TEXT("A blocked hit"), Kim, Robin, {TEXT("Kim"), TEXT("Robin"), TEXT("shield")});
	Board.FinishTurn(2);

	// Round 2. Alex drops glue on tile 4, and Robin lands on it.
	Alex->CurrentTile = Tiles[4];
	Manager->UseInventoryItem(0, Glue, nullptr);
	CheckLast(TEXT("A dropped trap"), Alex, nullptr, {TEXT("Alex"), TEXT("Glue Geyser")});
	Board.FinishTurn(0);
	Robin->CurrentTile = Tiles[3];
	Manager->SkipItem(1);
	Board.Move(1, 1);
	CheckLast(TEXT("A sprung trap"), Alex, Robin, {TEXT("Robin"), TEXT("Alex"), TEXT("Glue Geyser"), TEXT("skips")});
	Manager->OnTileResolved();
	Board.FinishTurn(2);

	// Round 3. Robin's turn is skipped.
	Board.FinishTurn(0);
	TestEqual(TEXT("Robin is passed over"), Board.ActivePlayer(), 2);
	CheckLast(TEXT("A skipped turn"), nullptr, Robin, {TEXT("Robin"), TEXT("skips")});

	Board.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMonsterMessageLifetimeTest, "ChaosCarnival.Board.Monsters.MessageLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonsterMessageLifetimeTest::RunTest(const FString&)
{
	auto* Feed = NewObject<USabotageFeedWidget>();
	Feed->Initialize();
	Feed->NativeOnInitialized();
	const FText Status = FText::FromString(TEXT("Gallowgrin is hunting"));
	Feed->SetMonsterStatus(Status);
	Feed->AddMessage(FText::FromString(TEXT("Gallowgrin has awakened!")), ESabotageMessageTone::Others, true);
	Feed->AddMessage(FText::FromString(TEXT("Item used")), ESabotageMessageTone::Others);

	Feed->NativeTick(FGeometry(), 4.75f);
	TestEqual(TEXT("Both announcements are still visible"), Feed->GetMessageCount(), 2);
	TestEqual(TEXT("Monster status is still visible"), Feed->MonsterStatus->GetVisibility(), ESlateVisibility::HitTestInvisible);
	TestTrue(TEXT("Monster status starts fading before the five-second deadline"), Feed->MonsterStatus->GetRenderOpacity() < 1.f);
	Feed->SetMonsterStatus(Status);
	Feed->NativeTick(FGeometry(), .25f);
	TestEqual(TEXT("Only the item announcement remains after five seconds"), Feed->GetMessageCount(), 1);
	TestEqual(TEXT("Repeating a status does not extend it"), Feed->MonsterStatus->GetVisibility(), ESlateVisibility::Collapsed);
	Feed->SetMonsterStatus(Status);
	TestEqual(TEXT("An expired status stays hidden on refresh"), Feed->MonsterStatus->GetVisibility(), ESlateVisibility::Collapsed);
	Feed->SetMonsterStatus(FText::FromString(TEXT("Gallowgrin is searching")));
	TestEqual(TEXT("A new status appears"), Feed->MonsterStatus->GetVisibility(), ESlateVisibility::HitTestInvisible);
	return true;
}
#endif
