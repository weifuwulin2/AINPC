#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Social/AINPCSocialSaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Character.h"
#include "Utilities/FactionHelpers.h"
#include "Actions/Action_Attack.h"
#include "CombatEnemy.h"
#include "Components/CognitionComponent.h"
#include "Components/CombatStatsComponent.h"
#include "Components/FactionReputationComponent.h"
#include "Components/GoalComponent.h"
#include "Components/MemoryComponent.h"
#include "Components/NPCDefinitionComponent.h"
#include "Components/UtilityAIComponent.h"
#include "Controller/UtilityAIController.h"
#include "LLM/LLMCommunicator.h"
#include "Social/SocialGameplayTags.h"
#include "Subsystems/EventBusSubsystem.h"
#include "Test/TestAction_Idle.h"
#include "UtilityAI/UNPCMentalState.h"

namespace
{
	constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	// No map travel, player account, network requests or saves to user slots.
	struct FAINPCTestWorld
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		~FAINPCTestWorld() { World->DestroyWorld(false); }

		ACharacter* Person(float X)
		{
			auto* Character = World->SpawnActor<ACharacter>(FVector(X, 0, 100), FRotator::ZeroRotator);
			auto* Rep = NewObject<UFactionReputationComponent>(Character);
			Rep->RegisterComponent();
			auto* Def = NewObject<UNPCDefinitionComponent>(Character);
			Def->RegisterComponent();
			Def->SetNameIDOverride(TEXT("SharedName"));
			return Character;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAINPCIntentTest, "AINPC.Reasoning.IntentTokens", Flags)
bool FAINPCIntentTest::RunTest(const FString&)
{
	TestTrue(TEXT("Allowed token"), UGoalComponent::DirectiveForIntention(TEXT(" Attack ")) == AINPCTags::Directive_Combat);
	TestFalse(TEXT("Negation cannot order attack"), UGoalComponent::DirectiveForIntention(TEXT("Do not attack")).IsValid());
	TestFalse(TEXT("Unknown token"), UGoalComponent::DirectiveForIntention(TEXT("Talkative")).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAINPCMemoryTest, "AINPC.Memory.SnapshotAndCapacity", Flags)
bool FAINPCMemoryTest::RunTest(const FString&)
{
	auto* Memory = NewObject<UMemoryComponent>();
	FSemanticEvent Event;
	Event.Verb = AINPCTags::Social_Chat;
	for (int32 Index = 0; Index < 100; ++Index)
	{
		Event.Content = FString::FromInt(Index);
		Memory->CommitEvent(Event);
	}
	TestEqual(TEXT("Offline cap"), Memory->RetrieveRelevantMemories(TEXT(""), 200).Num(), 30);
	TSet<FGuid> Snapshot;
	Memory->BuildSnapshot(Snapshot);
	TestEqual(TEXT("Only submitted batch"), Snapshot.Num(), 15);
	Event.Content = TEXT("new witness");
	Memory->CommitEvent(Event);
	Memory->ApplySnapshot(Snapshot, {});
	TestEqual(TEXT("Failure retains events"), Memory->RetrieveRelevantMemories(TEXT(""), 200).Num(), 30);
	Memory->ApplySnapshot(Snapshot, {TEXT("One"), TEXT("Two"), TEXT("Three")});
	TestTrue(TEXT("Late arrival survives"), Memory->GetAllRecentMemoriesAsString().Contains(TEXT("new witness")));
	TestEqual(TEXT("Unsubmitted events and reflections survive"), Memory->RetrieveRelevantMemories(TEXT(""), 200).Num(), 19);
	Memory->ApplySnapshot(Snapshot, {TEXT("Repeat")});
	TestFalse(TEXT("Replay ignored"), Memory->GetAllRecentMemoriesAsString().Contains(TEXT("Repeat")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAINPCDecisionTest, "AINPC.Actions.TargetAndCooldown", Flags)
bool FAINPCDecisionTest::RunTest(const FString&)
{
	FAINPCTestWorld Scene;
	auto* AI = Scene.World->SpawnActor<AUtilityAIController>();
	auto* Pawn = Scene.Person(0);
	auto* Other = Scene.Person(300);
	AI->Possess(Pawn);
	AI->MentalState = NewObject<UNPCMentalState>(AI);
	auto* Utility = AI->UtilityComp;
	Utility->OwnerController = AI;
	auto* Attack = NewObject<UAction_Attack>(Utility);
	Attack->BaseReward = 100.f;
	auto* Idle = NewObject<UTestAction_Idle>(Utility);
	Idle->BaseReward = 0.f;
	Idle->CooldownTime = 1.f;
	Utility->AvailableActions = {Attack, Idle};
	AI->SetFocus(Other);
	Utility->EvaluateAndDecide();
	TestNull(TEXT("Friendly focus and zero scores are insufficient"), Utility->CurrentAction);
	Idle->BaseReward = 1.f;
	Utility->EvaluateAndDecide();
	TestTrue(TEXT("Idle wins over impossible attack"), Utility->CurrentAction == Idle);
	TestTrue(TEXT("Active action does not cool down"), Idle->CalculateScore(AI->MentalState, AI) > 0.f);
	Utility->StopCurrentAction();
	TestEqual(TEXT("Cooldown begins on exit"), Idle->CalculateScore(AI->MentalState, AI), 0.f);
	auto* Rep = Pawn->FindComponentByClass<UFactionReputationComponent>();
	auto* System = Scene.World->GetSubsystem<UTargetSelectionSubsystem>();
	Rep->PersonalReputations.Add(Other, 90.f);
	TestFalse(TEXT("No friendly melee damage"), FactionHelpers::CanDamagePawn(Pawn, Other));
	System->CacheTarget(AI, ETargetSelectionContext::Combat, Other);
	TestNull(TEXT("Friendly cached target rejected"), System->SelectTarget(AI, ETargetSelectionContext::Combat, {}));
	Rep->PersonalReputations.Add(Other, 5.f);
	TestTrue(TEXT("Hostile melee allowed"), FactionHelpers::CanDamagePawn(Pawn, Other));
	System->CacheTarget(AI, ETargetSelectionContext::Combat, Other);
	TestTrue(TEXT("Hostile target allowed"), System->SelectTarget(AI, ETargetSelectionContext::Combat, {}) == Other);
	Other->Tags.Add(TEXT("Dead"));
	TestFalse(TEXT("No damage after death"), FactionHelpers::CanDamagePawn(Pawn, Other));
	TestNull(TEXT("Dead cached target rejected"), System->SelectTarget(AI, ETargetSelectionContext::Combat, {}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAINPCReplyTest, "AINPC.Reasoning.DelayedRecipient", Flags)
bool FAINPCReplyTest::RunTest(const FString&)
{
	FAINPCTestWorld Scene;
	auto* AI = Scene.World->SpawnActor<AAIController>();
	auto* Pawn = Scene.Person(0);
	auto* Original = Scene.Person(3000);
	auto* NewFocus = Scene.Person(6000);
	AI->Possess(Pawn);
	AI->SetFocus(NewFocus);
	auto* Brain = NewObject<UCognitionComponent>(AI);
	Brain->RegisterComponent();
	auto* OriginalRep = Original->FindComponentByClass<UFactionReputationComponent>();
	auto* OtherRep = NewFocus->FindComponentByClass<UFactionReputationComponent>();
	OriginalRep->PersonalReputations.Add(Pawn, 50.f);
	OtherRep->PersonalReputations.Add(Pawn, 50.f);
	FMentalState Reply;
	Reply.SocialImpact.Verb = TEXT("Threat");
	Reply.SocialImpact.Magnitude = 0.8f;
	Reply.SocialImpact.Target = TEXT("Gorthok");
	UCognitionComponent::FReplyContext Context{1, Pawn, Original, TEXT("Gorthok"), 20.};
	Brain->LatestSequence = 2;
	Brain->OnLLMReply(true, Reply, Context);
	TestEqual(TEXT("Stale response rejected"), OriginalRep->GetAttitudeTowards(Pawn), 50.f);
	Context.Sequence = 2;
	Reply.SocialImpact.Target = TEXT("Volkar");
	Brain->OnLLMReply(true, Reply, Context);
	TestEqual(TEXT("Mismatched recipient rejected"), OriginalRep->GetAttitudeTowards(Pawn), 50.f);
	Context.Sequence = 3;
	Reply.SocialImpact.Target = TEXT("Gorthok");
	Brain->OnLLMReply(true, Reply, Context);
	Brain->OnLLMReply(true, Reply, Context);
	TestEqual(TEXT("Exactly one change to original recipient"), OriginalRep->GetAttitudeTowards(Pawn), 42.f);
	TestEqual(TEXT("New focus unaffected"), OtherRep->GetAttitudeTowards(Pawn), 50.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAINPCReputationTest, "AINPC.Social.DamageDeathAndIdentity", Flags)
bool FAINPCReputationTest::RunTest(const FString&)
{
	FAINPCTestWorld Scene;
	auto* Victim = Scene.Person(0);
	auto* Attacker = Scene.Person(300);
	auto* Witness = Scene.Person(600);
	auto* Rep = Victim->FindComponentByClass<UFactionReputationComponent>();
	auto* WitnessRep = Witness->FindComponentByClass<UFactionReputationComponent>();
	TestTrue(TEXT("Names are not keys"), Rep->GetStableSocialID(Attacker) != Rep->GetStableSocialID(Witness));
	Rep->PersonalReputations.Add(Attacker, 50.f);
	WitnessRep->PersonalReputations.Add(Attacker, 80.f);
	auto* Stats = NewObject<UCombatStatsComponent>(Victim);
	Stats->RegisterComponent();
	Stats->ResetHealth();
	Stats->ReceiveDamage(50.f, Attacker);
	TestEqual(TEXT("Damage reaction"), Rep->GetAttitudeTowards(Attacker), 40.f);
	Rep->PersonalReputations.Reset();
	TestEqual(TEXT("Exact value survives cache removal"), Rep->GetAttitudeTowards(Attacker), 40.f);
	TestEqual(TEXT("One witness reaction"), WitnessRep->GetAttitudeTowards(Attacker), 77.5f);
	Stats->ReceiveDamage(1000.f, Attacker);
	Stats->ReceiveDamage(1000.f, Attacker);
	TestEqual(TEXT("Remaining 50 damage and one death"), WitnessRep->GetAttitudeTowards(Attacker), 45.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAINPCSaveTest, "AINPC.Social.SaveRoundTrip", Flags)
bool FAINPCSaveTest::RunTest(const FString&)
{
    FAINPCTestWorld Scene;
    auto* Subject = Scene.Person(0);
    auto* Rep = Subject->FindComponentByClass<UFactionReputationComponent>();
    auto* Other = Scene.Person(300);

    // Set initial reputation
    Rep->PersonalReputations.Add(Other, 75.0f);
    TestEqual(TEXT("Initial attitude"), Rep->GetAttitudeTowards(Other), 75.0f);

    // Capture the reputation state
    UAINPCSocialSaveGame* SaveGame = UAINPCSocialSaveGame::Capture(Rep);
    TestNotNull(TEXT("Capture returns valid object"), SaveGame);

    // Save to memory
    TArray<uint8> Data;
    bool bSaved = UGameplayStatics::SaveGameToMemory(SaveGame, Data);
    TestTrue(TEXT("SaveGameToMemory succeeds"), bSaved);
    TestTrue(TEXT("Memory data non-empty"), Data.Num() > 0);

    // Change reputation after save
    Rep->PersonalReputations.Add(Other, 10.0f);
    TestEqual(TEXT("Changed attitude"), Rep->GetAttitudeTowards(Other), 10.0f);

    // Load from memory
    USaveGame* LoadedGeneric = UGameplayStatics::LoadGameFromMemory(Data);
    UAINPCSocialSaveGame* LoadedSave = Cast<UAINPCSocialSaveGame>(LoadedGeneric);
    if (!TestNotNull(TEXT("Loaded save object"), LoadedSave)) return false;

    // Restore reputation from loaded data
    bool bRestored = LoadedSave->Restore(Rep);
    TestTrue(TEXT("Restore succeeds"), bRestored);
    TestEqual(TEXT("Attitude restored"), Rep->GetAttitudeTowards(Other), 75.0f);

    // Verify restore refusal on wrong owner
    bool bWrongOwner = LoadedSave->Restore(Other->FindComponentByClass<UFactionReputationComponent>());
    TestFalse(TEXT("Restore refuses wrong owner"), bWrongOwner);

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAINPCDreamTest, "AINPC.Memory.DelayedDream", Flags)
bool FAINPCDreamTest::RunTest(const FString&)
{
	FAINPCTestWorld Fixture;
	ACharacter* Character = Fixture.Person(0);
	UCognitionComponent* Cognition = NewObject<UCognitionComponent>(Character);
	Cognition->RegisterComponent();
	UMemoryComponent* MemoryComp = NewObject<UMemoryComponent>(Character);
	MemoryComp->RegisterComponent();
	Cognition->MemoryComp = MemoryComp;

	const uint64 InitialGeneration = 1;
	Cognition->RequestGeneration = InitialGeneration;
	FSemanticEvent Event;
	Event.Verb = AINPCTags::Social_Chat;
	Event.Content = TEXT("Before dream");
	MemoryComp->CommitEvent(Event);
	MemoryComp->BuildSnapshot(Cognition->DreamSnapshot);
	const FString Valid = TEXT("[\"First\",\"Second\",\"Third\"]");
	Cognition->OnDreamingAnalysisComplete(true, Valid, InitialGeneration - 1);
	TestEqual(TEXT("Stale reply cannot consume recent snapshot"), Cognition->DreamSnapshot.Num(), 1);
	Cognition->OnDreamingAnalysisComplete(true, TEXT("[\"Partial\",42,\"Invalid\"]"), InitialGeneration);
	TestTrue(TEXT("Malformed reply preserves batch"), MemoryComp->GetAllRecentMemoriesAsString().Contains(TEXT("Before dream")));
	TestTrue(TEXT("Failure releases pending request"), Cognition->DreamSnapshot.IsEmpty());
	MemoryComp->BuildSnapshot(Cognition->DreamSnapshot);
	Event.Content = TEXT("After dream");
	MemoryComp->CommitEvent(Event);
	Cognition->OnDreamingAnalysisComplete(true, Valid, InitialGeneration);
	const FString Result = MemoryComp->GetAllRecentMemoriesAsString();
	TestFalse(TEXT("Submitted entry retired"), Result.Contains(TEXT("Before dream")));
	TestTrue(TEXT("New event survives"), Result.Contains(TEXT("After dream")));
	TestTrue(TEXT("Insights applied"), Result.Contains(TEXT("[REFLECTION] Third")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAINPCLODTest, "AINPC.Actions.LOD", Flags)
bool FAINPCLODTest::RunTest(const FString& Parameters)
{
	for (const int32 FPS : {30, 60, 120})
	{
		auto* Utility = NewObject<UUtilityAIComponent>();
		int32 Count = 0;
		for (int32 Frame = 0; Frame < 2 * FPS; Frame += FPS / 5)
			if (Utility->IsDecisionDue(3000. * 3000., double(Frame) / FPS)) ++Count;
		TestEqual(TEXT("Five mid-distance decisions in two seconds"), Count, 5);
		TestFalse(TEXT("Far tier disabled"), Utility->IsDecisionDue(6000. * 6000., 1.81));
		TestTrue(TEXT("Re-entry resets throttle"), Utility->IsDecisionDue(3000. * 3000., 1.82));
		TestTrue(TEXT("Near actors always eligible"), Utility->IsDecisionDue(1000. * 1000., 1.83));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAINPCCombatTest, "AINPC.Actions.HumanBlueprint", Flags)
bool FAINPCCombatTest::RunTest(const FString&)
{
	FAINPCTestWorld Scene;
	auto* Human = LoadClass<ACombatEnemy>(nullptr, TEXT("/Game/AINPC/NPCBP/BP_NPC_Human_Base.BP_NPC_Human_Base_C"));
	if (!TestNotNull(TEXT("Load project human NPC"), Human)) return false;
	auto* Pawn = Scene.World->SpawnActor<ACombatEnemy>(Human, FVector(0, 0, 100), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Spawn human"), Pawn)) return false;
	auto* AI = Cast<AUtilityAIController>(Pawn->GetController());
	if (!AI)
	{
		AI = Scene.World->SpawnActor<AUtilityAIController>();
		AI->Possess(Pawn);
	}
	AI->MentalState = NewObject<UNPCMentalState>(AI);
	auto* Utility = AI->UtilityComp;
	Utility->OwnerController = AI;
	AI->bEvaluateResidentNeeds = true;
	TestTrue(TEXT("Distant resident still decides"), Utility->IsDecisionDue(6000. * 6000., 1.0));
	TestFalse(TEXT("Distant resident is throttled"), Utility->IsDecisionDue(6000. * 6000., 1.2));
	TestTrue(TEXT("Distant resident reevaluates"), Utility->IsDecisionDue(6000. * 6000., 1.4));
	AI->bEvaluateResidentNeeds = false;
	auto* Attack = NewObject<UAction_Attack>(Utility);
	Attack->BaseReward = 100.f;
	Utility->AvailableActions = {Attack};
	auto* Target = Scene.Person(500);
	auto* Rep = Pawn->FindComponentByClass<UFactionReputationComponent>();
	if (!TestNotNull(TEXT("NPC has faction component"), Rep)) return false;
	Rep->PersonalReputations.Add(Target, 90.f);
	AI->SetFocus(Target);
	Utility->EvaluateAndDecide();
	TestNull(TEXT("Dialogue focus cannot authorize attack"), Utility->CurrentAction);
	Rep->PersonalReputations.Add(Target, 5.f);
	auto* System = Scene.World->GetSubsystem<UTargetSelectionSubsystem>();
	System->CacheTarget(AI, ETargetSelectionContext::Combat, Target);
	Utility->EvaluateAndDecide();
	TestTrue(TEXT("Attack allowed against hostile"), Utility->CurrentAction == Attack);
	TestTrue(TEXT("Combat entered StateTree"), Attack->IsCombatRunning());
	auto* Replacement = Scene.Person(600);
	Rep->PersonalReputations.Add(Replacement, 5.f);
	System->CacheTarget(AI, ETargetSelectionContext::Combat, Replacement);
	Utility->EvaluateAndDecide();
	if (Utility->CurrentAction == Attack) Attack->Execute(AI);
	TestTrue(TEXT("Retarget inside the combat action"), Utility->CurrentAction == Attack && Attack->IsCombatRunning()
		&& AI->GetFocusActor() == Replacement);
	Rep->PersonalReputations.Add(Replacement, 90.f);
	Rep->PersonalReputations.Add(Target, 90.f);
	Utility->EvaluateAndDecide();
	TestNull(TEXT("Truce interrupts current attack"), Utility->CurrentAction);
	TestFalse(TEXT("Truce stops StateTree"), Attack->IsCombatRunning());
	TestFalse(TEXT("Truce clears target"), Attack->HasPreparedTarget());
	TestNull(TEXT("Truce clears focus"), AI->GetFocusActor());
	return true;
}

#endif
