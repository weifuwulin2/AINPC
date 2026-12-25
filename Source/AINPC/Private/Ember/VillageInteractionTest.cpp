#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/AutomationCommon.h"
#include "Misc/AutomationTest.h"
#include "Actions/Action_SmartObject.h"
#include "Components/SmartObjectComponent.h"
#include "Components/UtilityAIComponent.h"
#include "Controller/UtilityAIController.h"
#include "Ember/EmberwatchSubsystem.h"
#include "Subsystems/SmartObjectManager.h"
#include "UtilityAI/UNPCMentalState.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Social/SocialGameplayTags.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "CombatEnemy.h"

namespace
{
	struct FMealState
	{
		AUtilityAIController* AI;
		UUtilityAIComponent* U;
		UAction_SmartObject* Meal;

		void Start() const
		{
			U->CurrentAction = Meal;
			Meal->Enter(AI);
		}

		bool Arrive() const
		{
			auto* Res = Meal->GetReservedActor();
			auto* Smart = Res ? Res->FindComponentByClass<USmartObjectComponent>() : nullptr;
			const int32 Slot = Meal->GetReservedSlot();
			if (!Smart || Smart->GetSlotReserver(Slot) != AI->GetPawn()) return false;
			AI->StopMovement();
			AI->GetPawn()->SetActorLocation(Smart->GetInteractionLocation(Slot) + FVector(0,0,94),
				false, nullptr, ETeleportType::TeleportPhysics);
			Meal->Execute(AI);
			return Meal->IsInteracting();
		}
	};

	UWorld* InteractionWorld()
	{
		if (!FParse::Param(FCommandLine::Get(), TEXT("EmberwatchQA")) ||
			!FParse::Param(FCommandLine::Get(), TEXT("VillageMealQA"))) return nullptr;
		for (const auto& C : GEngine->GetWorldContexts())
			if (C.WorldType == EWorldType::Game) return C.World();
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageSlotTest, "AINPC.Village.Interactions.Slots", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FVillageSlotTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(),TEXT("VillageMealQA"))) return true;
	auto* W = InteractionWorld();
	if (!W) return false;
	int32 Authored = 0;
	for (TActorIterator<AActor> It(W); It; ++It)
	{
		auto* Smart = It->FindComponentByClass<USmartObjectComponent>();
		if (!Smart || !It->GetClass()->HasAnyClassFlags(CLASS_CompiledFromBlueprint) || !Smart->Semantics.SocialTag.IsValid()) continue;
		++Authored;
		TestEqual(TEXT("Blueprint prop keeps all configured slots"),Smart->GetNumSlots(), FMath::Max(1,Smart->SlotOffsets.Num()));
	}
	TestTrue(TEXT("Original tagged props present"),Authored>0);
	auto* Obj = W->SpawnActor<AActor>();
	auto* Root = NewObject<USceneComponent>(Obj);
	Obj->SetRootComponent(Root);
	Root->RegisterComponent();
	Obj->SetActorLocationAndRotation(FVector(40000,40000,100),FRotator(0,90,0));
	auto* Comp = NewObject<USmartObjectComponent>(Obj);
	Comp->Semantics.SocialTag = AINPCTags::Interaction_Eat;
	Comp->SlotOffsets = {FVector(110,0,32), FVector(-110,0,12)};
	Comp->RegisterComponent();
	TestEqual(TEXT("Two user offsets"),Comp->GetNumSlots(),2);
	auto* Manager = W->GetSubsystem<USmartObjectManager>();
	if (!Manager) return false;
	APawn* Actor1 = W->GetFirstPlayerController()->GetPawn();
	auto* Actor2 = W->GetFirstPlayerController();
	auto* Actor3 = Obj;
	if (!Actor1 || !Actor2 || !Actor3) return false;
	// Probe the registry from this isolated location, away from other food sources.
	TestTrue(TEXT("Tag registered"),Manager->FindBestSmartObject(Obj,Comp->Semantics.SocialTag,250.f)==Obj);
	TestNull(TEXT("Wrong tag excluded"),Manager->FindBestSmartObject(Obj,AINPCTags::Interaction_Rest,250.f));
	TestEqual(TEXT("Actor1 gets nearest slot"), Comp->TryReserveSlot(Actor1), 1);
	TestEqual(TEXT("Actor2 gets remaining slot"), Comp->TryReserveSlot(Actor2), 0);
	TestEqual(TEXT("Actor3 fails contention"), Comp->TryReserveSlot(Actor3), -1);
	TestFalse(TEXT("No available slot"), Comp->HasAvailableSlot());

	// Release by non-owner is rejected.
	Comp->ReleaseSlot(1, Actor2);
	TestTrue(TEXT("Non-owner release ignored"), Comp->GetSlotReserver(1) == Actor1);

	// Release by owner restores availability.
	Comp->ReleaseSlot(1, Actor1);
	TestNull(TEXT("Slot 1 cleared"), Comp->GetSlotReserver(1));
	Obj->SetActorLocationAndRotation(FVector(40400,40000,130), FRotator(0,-90,0));
	const FVector Expected = Obj->GetActorTransform().TransformPosition(Comp->SlotOffsets[0]);
	TestTrue(TEXT("Occupied slot follows prop and preserves Z"), Comp->GetInteractionLocation(0).Equals(Expected,.1f) && Comp->GetSlotReserver(0)==Actor2);
	Comp->ReleaseSlot(0, Actor2);
	UE_LOG(LogTemp,Display,TEXT("SlotQA authored=%d slots=%d movedZ=%.1f"),Authored,Comp->GetNumSlots(),Comp->GetInteractionLocation(0).Z);
	Obj->Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageMealInteractionTest, "AINPC.Village.Interactions.Meal", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FVillageMealInteractionTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(),TEXT("VillageMealQA"))) { AddInfo(TEXT("Run separately with -VillageMealQA")); return true; }
	auto* W = InteractionWorld();
	auto* S = W ? W->GetSubsystem<UEmberwatchSubsystem>() : nullptr;
	if (!S || !TestEqual(TEXT("Full roster"),S->People.Num(),8)) return false;
	TArray<FMealState> Traders;
	for (auto& R : S->People)
	{
		auto* AI = R.Pawn.IsValid() ? Cast<AUtilityAIController>(R.Pawn->GetController()) : nullptr;
		if (!AI || !AI->UtilityComp || !AI->MentalState) return false;
		auto* U = AI->UtilityComp;
		U->SetComponentTickEnabled(false);
		U->StopCurrentAction();
		AI->StopMovement();
		if (R.Person.Role != Village::ERole::Trader) continue;
		for (UUtilityActionBase* A : U->AvailableActions)
		{
			auto* Meal = Cast<UAction_SmartObject>(A);
			if (!Meal || Meal->SmartObjectTag != AINPCTags::Interaction_Eat) continue;
			AI->MentalState->Hunger = .8f;
			Traders.Add(FMealState{AI,U,Meal});
			break;
		}
	}
	if (!TestEqual(TEXT("Two actual Eat actions"),Traders.Num(),2)) return false;
	const FMealState A = Traders[0], B = Traders[1];
	S->Town.Eaten += S->Town.Meals - 1;
	S->Town.Meals = 1;
	const int32 Before = S->Town.Eaten;
	A.Start();
	if (!TestTrue(TEXT("Last serving held while walking"), A.Meal->HasResourceClaim() && !S->HasFreeMeal())) return false;
	if (!TestTrue(TEXT("At the reserved seat with montage"), A.Arrive())) return false;
	auto* Site = A.Meal->GetReservedActor()->FindComponentByClass<USmartObjectComponent>();
	const int32 Slot = A.Meal->GetReservedSlot();
	B.Start();
	TestTrue(TEXT("Second diner rejected even with other seats"),B.Meal->IsFinished() && !B.Meal->HasResourceClaim() && Site->HasAvailableSlot());
	B.U->StopCurrentAction();
	A.U->StopCurrentAction();
	TestTrue(TEXT("Before the first bite releases seat and stock"), S->HasFreeMeal() && !Site->GetSlotReserver(Slot) &&
		S->Town.Meals == 1 && A.AI->MentalState->Hunger == .8f && A.Meal->GetInteractionPhase() == ESmartInteractionPhase::Interrupted);
	A.AI->GetPawn()->SetActorLocation(S->Hearth+FVector(-600,-300,94),false,nullptr,ETeleportType::TeleportPhysics);

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,S,A,B,Before,Start=W->GetTimeSeconds(),Began=false,Interrupted=-1.f,After=0.f,FinalSite=TWeakObjectPtr<USmartObjectComponent>(),FinalSlot=-1]() mutable
	{
		const float Now = S->GetWorld()->GetTimeSeconds();
		if (Now - Start > 20.f) { AddError(TEXT("Meal interaction timed out")); return true; }
		if (FinalSlot != INDEX_NONE)
		{
			A.Meal->Execute(A.AI);
			if (!A.Meal->IsFinished()) return false;
			TestTrue(TEXT("Natural completion, no repeat payment, no leaked reservation"),
				A.Meal->GetInteractionPhase() == ESmartInteractionPhase::Completed &&
				S->Town.Eaten == Before+2 && S->Town.Meals == 2 && A.AI->MentalState->Hunger <= .11f &&
				!A.Meal->HasResourceClaim() && FinalSite.IsValid() && !FinalSite->GetSlotReserver(FinalSlot));
			UE_LOG(LogTemp,Display,TEXT("MealQA finished hunger=%.3f left=%d"), A.AI->MentalState->Hunger,S->Town.Meals);
			A.U->StopCurrentAction();
			return true;
		}
		if (Now - Start < 1.2f) return false;
		if (!Began)
		{
			Began = true;
			B.Start();
			if (!TestTrue(TEXT("Released serving can be taken"), B.Meal->HasResourceClaim() && B.Arrive())) return true;
		}
		if (Interrupted < 0.f)
		{
			B.Meal->Execute(B.AI);
			if (S->Town.Meals != 0)
			{
				if (B.AI->MentalState->Hunger < .8f) { AddError(TEXT("Recovery before spend")); return true; }
				return false;
			}
			After = B.AI->MentalState->Hunger;
			TestTrue(TEXT("One debit and recovery on same tick"),After < .8f && S->Town.Eaten == Before+1 &&
				B.Meal->GetInteractionPhase() == ESmartInteractionPhase::Committed);
			auto* Table = B.Meal->GetReservedActor();
			if (!TestNotNull(TEXT("Own seat until exit"), Table)) return true;
			auto* Station = Table->FindComponentByClass<USmartObjectComponent>();
			const int32 Seat = B.Meal->GetReservedSlot();
			B.U->StopCurrentAction();
			TestNull(TEXT("Post-bite interrupt frees seat"),Station->GetSlotReserver(Seat));
			A.Start();
			TestTrue(TEXT("Empty pantry rejects direct enter"),A.Meal->IsFinished() && !A.Meal->HasResourceClaim());
			A.U->StopCurrentAction();
			Interrupted = Now;
			return false;
		}
		if (Now - Interrupted < 2.2f) return false;
		TestTrue(TEXT("No stale timer, refund or duplicate spend"),B.AI->MentalState->Hunger >= After &&
			A.AI->MentalState->Hunger >= .8f && S->Town.Meals == 0 && S->Town.Eaten == Before+1);
		UE_LOG(LogTemp,Display,TEXT("MealQA spent=%d left=%d hunger=%.3f afterExit=%.3f"),S->Town.Eaten-Before,S->Town.Meals,After,B.AI->MentalState->Hunger);
		Village::FPerson Cook;
		if (!TestTrue(TEXT("Replenish using real harvest and cooking"),
			Village::Complete(Cook,S->Town,Village::ETask::Harvest) && Village::Complete(Cook,S->Town,Village::ETask::Cook))) return true;
		A.Start();
		// Allow the real navigation system to take the diner back to the closest free slot.
		if (!TestTrue(TEXT("Fresh serving after cooldown"), A.Meal->HasResourceClaim() && A.Meal->GetReservedActor())) return true;
		FinalSite = A.Meal->GetReservedActor()->FindComponentByClass<USmartObjectComponent>();
		FinalSlot = A.Meal->GetReservedSlot();
		return false;
	}));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageMontageTest, "AINPC.Village.Interactions.CombatAnimations", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FVillageMontageTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(),TEXT("VillageMealQA"))) return true;
	auto* W = InteractionWorld();
	auto* S = W ? W->GetSubsystem<UEmberwatchSubsystem>() : nullptr;
	if (!S) return false;
	auto LoadMontage = [this](const TCHAR* Path) -> UAnimMontage*
	{
		UAnimMontage* M = LoadObject<UAnimMontage>(nullptr, Path);
		TestNotNull(FString::Printf(TEXT("Montage loaded: %s"), Path), M);
		return M;
	};
	LoadMontage(TEXT("/Game/Variant_Combat/Anims/AM_ComboAttack.AM_ComboAttack"));
	LoadMontage(TEXT("/Game/Variant_Combat/Anims/AM_ChargedAttack.AM_ChargedAttack"));
	LoadMontage(TEXT("/Game/AINPC/Animations/MM_ChargedAttack_Montage.MM_ChargedAttack_Montage"));

	TArray<ACombatEnemy*> Fighters;
	for (auto& R : S->People)
	{
		auto* E = Cast<ACombatEnemy>(R.Pawn.Get());
		if (!E) continue;
		auto* AI = Cast<AUtilityAIController>(E->GetController());
		if (!AI || !AI->UtilityComp) return false;
		AI->UtilityComp->SetComponentTickEnabled(false);
		AI->UtilityComp->StopCurrentAction();
		auto* ComboFP = FindFProperty<FObjectProperty>(E->GetClass(), TEXT("ComboAttackMontage"));
		auto* ChargedFP = FindFProperty<FObjectProperty>(E->GetClass(), TEXT("ChargedAttackMontage"));
		UAnimMontage* ComboMontage = ComboFP ? Cast<UAnimMontage>(ComboFP->GetObjectPropertyValue_InContainer(E)) : nullptr;
		UAnimMontage* ChargedMontage = ChargedFP ? Cast<UAnimMontage>(ChargedFP->GetObjectPropertyValue_InContainer(E)) : nullptr;

		TestNotNull(FString::Printf(TEXT("ComboAttackMontage bound on %s"), *E->GetName()), ComboMontage);
		TestNotNull(FString::Printf(TEXT("ChargedAttackMontage bound on %s"), *E->GetName()), ChargedMontage);
		if (!ComboMontage || !ChargedMontage) continue;

		UE_LOG(LogTemp,Display,TEXT("AnimationQA %s combo=%s charged=%s"),*E->GetName(),*ComboMontage->GetPathName(),*ChargedMontage->GetPathName());
		Fighters.Add(E);
	}
	if (!TestTrue(TEXT("Combat-capable residents"), !Fighters.IsEmpty())) return false;
	for (bool Charged : {false,true})
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,Fighters,W,Charged,Start=-1.f]() mutable {
			if (Start < 0.f)
			{
				Start=W->GetTimeSeconds();
				for (auto* E : Fighters)
				{
					if (Charged) E->DoAIChargedAttack();
					else E->DoAIComboAttack();
				}
				return false;
			}
			if (W->GetTimeSeconds()-Start < .2f) return false;
			for (auto* E : Fighters)
			{
				if (!IsValid(E)) { AddError(TEXT("Lost combatant")); continue; }
				auto* Anim = E->GetMesh()->GetAnimInstance();
				auto* Prop = FindFProperty<FObjectProperty>(E->GetClass(),Charged ? TEXT("ChargedAttackMontage") : TEXT("ComboAttackMontage"));
				auto* Clip = Cast<UAnimMontage>(Prop->GetObjectPropertyValue_InContainer(E));
				TestTrue(FString::Printf(TEXT("%s plays %s"),*E->GetName(), *GetNameSafe(Clip)),
					Anim && Clip && Anim->Montage_IsPlaying(Clip) && Anim->Montage_GetPosition(Clip) > 0.f);
				E->CancelAIInteractionAttack();
				TestFalse(TEXT("Interrupt releases attack"), E->IsAttacking());
			}
			UE_LOG(LogTemp,Display,TEXT("AnimationQA verified charged=%d actors=%d"),Charged,Fighters.Num());
			return true;
		}));
	}
	return true;
}
#endif
