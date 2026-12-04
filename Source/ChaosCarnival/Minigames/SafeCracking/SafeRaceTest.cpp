#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "SafeRaceManager.h"
#include "SafeCrackingPawn.h"
#include "CrackableSafe.h"
#include "Player/PlayerState/ChaosCarnivalPlayerState.h"
#include "Player/PlayerResources/TicketComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSafeRaceRulesTest,"ChaosCarnival.SafeCracking.CircularDistanceAndRanking",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
/** Checks wraparound distance and deterministic ranking when progress or stage times tie. */
bool FSafeRaceRulesTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("99 to 1 is two steps"),SafeRules::Distance(99,1),2.f);
	TestEqual(TEXT("Negative rotation wraps"),SafeRules::Wrap(-1),99.f);
	TestEqual(TEXT("Multiple revolutions wrap"),SafeRules::Wrap(201),1.f);
	TArray<FSafeStanding> Rows; Rows.SetNum(4);
	for(int32 I=0;I<4;++I) Rows[I].Slot=I;
	Rows[0].Stage=1; Rows[0].StageTime=12;
	Rows[1].Stage=2; Rows[1].StageTime=20;
	Rows[2].Stage=1; Rows[2].StageTime=10;
	Rows[3].Stage=1; Rows[3].StageTime=10;
	Rows.Sort(SafeRules::Before);
	TestEqual(TEXT("Progress first"),Rows[0].Slot,1);
	TestEqual(TEXT("Earlier stage time"),Rows[1].Slot,2);
	TestEqual(TEXT("Stable slot breaks timestamp ties"),Rows[2].Slot,3);
	TestEqual(TEXT("Later confirmation last"),Rows[3].Slot,0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSafeLockFeedbackTest, "ChaosCarnival.SafeCracking.LockFeedback", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
/** Exercises both cue boundaries across zero and checks the reason returned for each failed lock condition. */
bool FSafeLockFeedbackTest::RunTest(const FString& Parameters)
{
	FSafeSecret Secret;
	Secret.Targets[1] = 0;
	Secret.Dial = SafeRules::Wrap(-SafeRules::NearTolerance - .5f);
	TestEqual(TEXT("Outside both cue windows"), Secret.GetProximity(1), ESafeProximity::Far);
	Secret.Dial = SafeRules::Wrap(-SafeRules::NearTolerance);
	TestEqual(TEXT("Outer edge gives the approach cue"), Secret.GetProximity(1), ESafeProximity::Near);
	TestEqual(TEXT("A stationary dial needs movement"), Secret.TryUnlockStage(1), ESafeLockResult::InsufficientTravel);
	Secret.Travel = 3.f;
	Secret.LastDirection = SafeRules::Direction(1);
	TestEqual(TEXT("Approach cue alone cannot lock"), Secret.TryUnlockStage(1), ESafeLockResult::WrongNumber);
	Secret.Dial = SafeRules::Wrap(-SafeRules::LockTolerance);
	TestEqual(TEXT("Inner edge gives the strongest cue"), Secret.GetProximity(1), ESafeProximity::InRange);
	Secret.LastDirection = -SafeRules::Direction(1);
	TestEqual(TEXT("In-range miss identifies the wrong direction"), Secret.TryUnlockStage(1), ESafeLockResult::WrongDirection);
	Secret.LastDirection = SafeRules::Direction(1);
	TestEqual(TEXT("Inner edge accepts the correct direction"), Secret.TryUnlockStage(1), ESafeLockResult::Locked);
	TestEqual(TEXT("A lock clears travel for the next stage"), Secret.Travel, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSafeRaceAuthorityTest,"ChaosCarnival.SafeCracking.AuthorityAndLifecycle",EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
/** Exercises server-side session setup, input validation, penalties, winner selection and cleanup in a test world. */
bool FSafeRaceAuthorityTest::RunTest(const FString& Parameters)
{
	UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
	if(!TestNotNull(TEXT("Test world"),World)) return false;
	FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Race=World->SpawnActor<ASafeRaceManager>();
	TArray<AChaosCarnivalPlayerState*> Participants;
	ASafeCrackingPawn* Pawns[4];
	for(int32 I=0;I<4;++I)
	{
		auto* PC=World->SpawnActor<APlayerController>();
		auto* PS=World->SpawnActor<AChaosCarnivalPlayerState>(); PC->PlayerState=PS;
		Pawns[I]=World->SpawnActor<ASafeCrackingPawn>(FVector(0,I*450,100),FRotator::ZeroRotator,Spawn);
		PC->Possess(Pawns[I]); Participants.Add(PS);
		auto* Safe=World->SpawnActor<ACrackableSafe>(FVector(0,I*450,0),FRotator::ZeroRotator,Spawn);
		Safe->Station=I; Race->Safes.Add(Safe);
	}
	for (int32 Count = 2; Count <= 3; ++Count)
	{
		auto* SmallerRace = World->SpawnActor<ASafeRaceManager>();
		SmallerRace->Safes = Race->Safes;
		TArray<AChaosCarnivalPlayerState*> Roster(Participants.GetData(), Count);
		SmallerRace->StartMinigame(Roster);
		TestEqual(TEXT("Only session players enter the standings"), SmallerRace->Standings.Num(), Count);
		SmallerRace->StartTime = SmallerRace->Now();
		SmallerRace->Pulse();
		TestEqual(TEXT("Smaller race starts"), SmallerRace->Phase, ESafeRacePhase::Active);
		SmallerRace->Finalize(INDEX_NONE);
		SmallerRace->Cleanup();
		TestEqual(TEXT("Results match the session roster"), SmallerRace->GetResults().Num(), Count);
	}
	Race->StartMinigame(Participants);
	TestEqual(TEXT("Countdown starts automatically for all four participants"),Race->Phase,ESafeRacePhase::Countdown);
	TestNotEqual(TEXT("Combinations differ"),Race->Secrets[0].Targets[0],Race->Secrets[1].Targets[0]);
	const float Travel=SafeRules::Wrap(Race->Secrets[0].Targets[0]-Race->Secrets[0].Dial);
	for(int32 I=1;I<4;++I) TestEqual(TEXT("Equal initial travel"),SafeRules::Wrap(Race->Secrets[I].Targets[0]-Race->Secrets[I].Dial),Travel);
	Race->StartTime=Race->Now(); Race->Pulse();
	TestEqual(TEXT("Countdown starts race"),Race->Phase,ESafeRacePhase::Active);
	for(int32 I=1;I<4;++I) TestEqual(TEXT("Shared deadline"),Race->Standings[I].Deadline,Race->Standings[0].Deadline);
	const double Deadline=Race->Standings[0].Deadline;
	Race->Input(Pawns[0],Race->Session-1,1,1,true);
	TestEqual(TEXT("Stale session has no penalty"),Race->Standings[0].Deadline,Deadline);
	Race->Input(Pawns[0],Race->Session,1,1,true);
	TestEqual(TEXT("Wrong confirmation costs three seconds"),Race->Standings[0].Deadline,Deadline-3);
	Race->Input(Pawns[0],Race->Session,1,1,true);
	TestEqual(TEXT("Duplicate cannot penalize twice"),Race->Standings[0].Deadline,Deadline-3);
	Race->Input(Pawns[0],Race->Session,2,1,true);
	TestEqual(TEXT("Spam is throttled"),Race->Standings[0].Deadline,Deadline-3);
	auto& Secret=Race->Secrets[0];
	Secret.Dial=Secret.Targets[0]; Secret.LastDirection=-1; Secret.Travel=5; Secret.LastConfirm=-1;
	Race->Input(Pawns[0],Race->Session,3,0,true);
	TestEqual(TEXT("Wrong direction rejected at correct number"),Race->Standings[0].Stage,0);
	Race->Input(Pawns[0],Race->Session,100,0,false);
	// Confirmation 4 was delayed in transit while rotation 100 arrived first.
	// It must still validate through the independent reliable sequence window.
	for(int32 Stage=0;Stage<3;++Stage)
	{
		Secret.Dial=Secret.Targets[Stage]; Secret.Rotation=0; Secret.LastDirection=SafeRules::Direction(Stage); Secret.Travel=5; Secret.LastConfirm=-1;
		Race->Input(Pawns[0],Race->Session,4+Stage,0,true);
		TestEqual(TEXT("Verified stage advances"),Race->Standings[0].Stage,Stage+1);
	}
	TestEqual(TEXT("Only completed participant wins"),Race->WinnerSlot,0);
	TestEqual(TEXT("Finalization is atomic"),Race->Phase,ESafeRacePhase::Finished);
	Race->Finalize(1); TestEqual(TEXT("Second winner rejected"),Race->WinnerSlot,0);
	TestEqual(TEXT("Other progress remains independent"),Race->Standings[1].Stage,0);
	Race->Cleanup(); TestFalse(TEXT("Controls restored"),Pawns[0]->bCracking);
	TestEqual(TEXT("Final results have four rows"),Race->GetResults().Num(),4);
	const int32 OriginalTickets=Participants[0]->GetTicketComponent()->GetTickets();
	auto* NoWinner=World->SpawnActor<ASafeRaceManager>();
	NoWinner->Safes=Race->Safes;
	NoWinner->StartMinigame(Participants);
	NoWinner->StartTime=NoWinner->Now(); NoWinner->Pulse();
	NoWinner->Standings[0].Stage=2;
	Pawns[0]->GetController()->UnPossess();
	NoWinner->Pulse();
	TestEqual(TEXT("Disconnect forfeits without removing row"),NoWinner->Standings[0].Status,ESafeStatus::Disconnected);
	TestEqual(TEXT("Disconnect preserves verified progress"),NoWinner->Standings[0].Stage,2);
	TestEqual(TEXT("Remaining players continue"),NoWinner->Phase,ESafeRacePhase::Active);
	NoWinner->Safes[1]->Destroy(); NoWinner->Pulse();
	TestEqual(TEXT("Destroyed safe safely forfeits"),NoWinner->Standings[1].Status,ESafeStatus::Disconnected);
	for(int32 I=2;I<4;++I) NoWinner->Standings[I].Deadline=NoWinner->Now()-1;
	NoWinner->Pulse();
	TestEqual(TEXT("All failed ends without winner"),NoWinner->WinnerSlot,INDEX_NONE);
	TestEqual(TEXT("No-winner race is finalized"),NoWinner->Phase,ESafeRacePhase::Finished);
	TestEqual(TEXT("No-winner first rank earns zero tickets"),NoWinner->GetRewardForPlacement(1).Tickets,0);
	TestEqual(TEXT("Resources unchanged"),Participants[0]->GetTicketComponent()->GetTickets(),OriginalTickets);
	TestEqual(TEXT("All four rows retained"),NoWinner->Standings.Num(),4);
	NoWinner->Cleanup();
	TestEqual(TEXT("Framework retains forfeited player's earned rank"),NoWinner->GetResults()[0].Player.Get(),Participants[0]);
	World->DestroyWorld(false);
	return true;
}
#endif
