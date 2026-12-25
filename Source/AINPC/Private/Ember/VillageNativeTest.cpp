#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/AutomationCommon.h"
#include "Misc/AutomationTest.h"
#include "Components/UtilityAIComponent.h"
#include "Components/FactionReputationComponent.h"
#include "Components/PersonalityComponent.h"
#include "Components/CombatStatsComponent.h"
#include "Components/SmartObjectComponent.h"
#include "Actions/Action_SmartObject.h"
#include "Subsystems/SmartObjectManager.h"
#include "Social/SocialGameplayTags.h"
#include "Ember/EmberDefense.h"
#include "Ember/EmberwatchSubsystem.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "CombatEnemy.h"
#include "AIController.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FNativeVillageTest,"AINPC.Village.Danger", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FNativeVillageTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(),TEXT("VillageDangerQA")) || !FParse::Param(FCommandLine::Get(),TEXT("EmberwatchQA"))) { AddInfo(TEXT("Run separately with -VillageDangerQA")); return true; }
	UWorld* W = nullptr;
	for (const auto& C : GEngine->GetWorldContexts()) if (C.WorldType==EWorldType::Game) W=C.World();
	if (!W) return false;
	auto* S = W->GetSubsystem<UEmberwatchSubsystem>();
	auto* PC = W->GetFirstPlayerController();
	if (!S || !PC || !PC->GetPawn()) return false;
	APawn* Player = PC->GetPawn();
	TArray<APawn*> Subjects;
	for (auto& R : S->People)
	{
		auto* P = R.Pawn.Get();
		if (P && P->IsA<ACombatEnemy>() && R.Person.Role == Village::ERole::Trader)
			Subjects.Add(P);
	}
	if (!TestEqual(TEXT("Two traders in this level"),Subjects.Num(),2)) return false;
	auto* First = Subjects[0]->GetController()->FindComponentByClass<UPersonalityComponent>();
	if (First && First->PersonalityID == "Brave") Subjects.Swap(0,1);
	const FVector At(7020,0,94);
	Player->SetActorLocation(At,false,nullptr,ETeleportType::TeleportPhysics);
	for (int32 I = 0; I < 2; ++I)
	{
		auto* P = Subjects[I];
		auto* AI = Cast<AAIController>(P->GetController());
		auto* Stats = P->FindComponentByClass<UCombatStatsComponent>();
		auto* Rep = P->FindComponentByClass<UFactionReputationComponent>();
		auto* Traits = AI ? AI->FindComponentByClass<UPersonalityComponent>() : nullptr;
		if (!TestTrue(TEXT("Native components present"),AI && Traits && Rep && Stats)) return false;
		AI->StopMovement();
		const FVector Place = At + FVector(460, I ? 130 : -130,0);
		const FRotator Face = (At-Place).Rotation();
		P->SetActorLocationAndRotation(Place,Face,false,nullptr,ETeleportType::TeleportPhysics);
		AI->SetControlRotation(Face);
		TestEqual(TEXT("Actual authored personality"),Traits->PersonalityID,I ? FName("Brave") : FName("Cautious"));
		Rep->PersonalReputations.Add(Player,10.f);
		Stats->ReceiveDamage(1.f,Player);
		UE_LOG(LogTemp,Display,TEXT("Danger test %s N %.2f C %.2f E %.2f"),*Traits->PersonalityID.ToString(),
			Traits->Personality.Neuroticism,Traits->Personality.Conscientiousness,Traits->Personality.Extraversion);
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,S,Subjects,Player,At,Start=W->GetTimeSeconds(), Fled=false, Fought=false, Moved=false, Defense=TWeakObjectPtr<UEmberDefense>(), Last=FString(), Approached=false, Swung=false, Repositioned=false, Cycled=false]() mutable {
		if (!IsValid(Subjects[0]) || !IsValid(Subjects[1]) || !Subjects[0]->GetController() || !Subjects[1]->GetController())
		{
			AddError(TEXT("Lost test pawn"));
			return true;
		}
		auto* U0 = Subjects[0]->GetController()->FindComponentByClass<UUtilityAIComponent>();
		auto* U1 = Subjects[1]->GetController()->FindComponentByClass<UUtilityAIComponent>();
		if (!U0 || !U1) { AddError(TEXT("Lost utility component")); return true; }
		auto* Active = Cast<UEmberDefense>(U1->CurrentAction);
		if (Active && Active->IsCombatRunning())
		{
			if (!Defense.IsValid()) Defense = Active;
			const FString States = Active->GetCombatStates().Replace(TEXT("\n"), TEXT(" "));
			if (States != Last)
			{
				const float Dist = Subjects[1]->GetDistanceTo(Player);
				const auto* Fighter = CastChecked<ACombatEnemy>(Subjects[1]);
				UE_LOG(LogTemp,Display,TEXT("CombatQA %s distance=%.1f attacking=%d"), *States, Dist, Fighter->IsAttacking());
				Last = States;
				if (States.Contains(TEXT("Approach"))) Approached = true;
				if (Repositioned && (States.Contains(TEXT("Approach")) || States.Contains(TEXT("Strike")))) Cycled = true;
				if (Approached && States.Contains(TEXT("Strike")) && !Swung)
				{
					TestTrue(TEXT("Strike at melee distance"), Dist <= Fighter->GetMeleeReach() + Player->GetSimpleCollisionRadius() + 1.f);
					Swung = Fighter->IsAttacking();
				}
				if (Swung && States.Contains(TEXT("Reposition"))) Repositioned = true;
			}
			if (CastChecked<AAIController>(Subjects[1]->GetController())->GetFocusActor() == Player) Fought = true;
		}
		if (Defense.IsValid() && (Defense.Get() != Active || !Active->IsCombatRunning()))
		{
			AddError(TEXT("Combat ended before the second approach"));
			return true;
		}
		if (U0->CurrentAction && U0->CurrentAction->IsA<UEmberEscape>()) Fled = true;
		if (Fled && FVector::Dist2D(Subjects[0]->GetActorLocation(),At) > 585.f) Moved = true;
		if (!(Fled && Moved && Cycled) && S->GetWorld()->GetTimeSeconds() - Start < 12.f) return false;
		TestTrue(TEXT("Cautious trader flees actual attacker"), Fled && Moved);
		TestTrue(TEXT("Bold trader engages authorized aggressor"), Fought);
		TestTrue(TEXT("Approach and actual melee montage"), Approached && Swung);
		TestTrue(TEXT("Strike -> Reposition -> Approach in one action"), Repositioned && Cycled);
		for (auto* P : Subjects)
			P->FindComponentByClass<UFactionReputationComponent>()->PersonalReputations.Add(Player, 90.f);
		Player->SetActorLocation(FVector(3950,0,95),false,nullptr,ETeleportType::TeleportPhysics);
		return true;
	}));

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,S,Subjects,Start=-1.f]() mutable {
		if (Start<0) Start=S->Elapsed;
		if (S->Elapsed-Start<8.f) return false;
		for (auto* P : Subjects)
		{
			auto* U = P->GetController()->FindComponentByClass<UUtilityAIComponent>();
			TestTrue(TEXT("Calm restored after danger"),!P->ActorHasTag("Status.Fleeing") &&
				U && U->CurrentAction && !U->CurrentAction->IsA<UAction_Attack>() && !U->CurrentAction->IsA<UAction_Flee>());
		}
		return true;
	}));
	// Reproduce a blocked approach inside the old five-metre fallback radius.
	// Only this isolated QA process stops the walk. Use the authored eating action.
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,P=Subjects[0],Start=-1.f,Slot=int32(INDEX_NONE),
		Site=TWeakObjectPtr<USmartObjectComponent>(),Remote=false]() mutable {
		auto* AI = IsValid(P) ? Cast<AAIController>(P->GetController()) : nullptr;
		auto* U = AI ? AI->FindComponentByClass<UUtilityAIComponent>() : nullptr;
		if (!U) { AddError(TEXT("Lost blocked approach subject")); return true; }
		const float Now = AI->GetWorld()->GetTimeSeconds();
		if (Start < 0.f)
		{
			U->StopCurrentAction();
			auto** Found = U->AvailableActions.FindByPredicate([](UUtilityActionBase* A) {
				return A && A->IsA<UAction_SmartObject>() && A->SmartObjectTag == AINPCTags::Interaction_Eat;
			});
			auto* Manager = AI->GetWorld()->GetSubsystem<USmartObjectManager>();
			auto* Target = Manager ? Manager->FindBestSmartObject(P,AINPCTags::Interaction_Eat,5000.f) : nullptr;
			Site = Target ? Target->FindComponentByClass<USmartObjectComponent>() : nullptr;
			if (!TestTrue(TEXT("Native meal and seat available"),Found && Site.IsValid())) return true;
			U->SetComponentTickEnabled(false);
			U->CurrentAction = *Found;
			U->CurrentAction->Enter(AI);
			for (int I=0; I<Site->GetNumSlots(); ++I)
				if (Site->GetSlotReserver(I) == P) Slot = I;
			Start = Now;
		}
		auto* Meal = Cast<UAction_SmartObject>(U->CurrentAction);
		if (Slot == INDEX_NONE || !Site.IsValid() || !Meal)
			AddError(TEXT("Expected a reserved real meal slot"));
		else
		{
			AI->StopMovement();
			P->SetActorLocation(Site->GetInteractionLocation(Slot)+FVector(-350,0,95),false,nullptr,ETeleportType::TeleportPhysics);
			Meal->Execute(AI);
			AI->StopMovement();
			Remote |= Meal->GetInteractionTarget()!=nullptr;
			if (Site->GetSlotReserver(Slot)==P && Now-Start < 20.f) return false;
			TestFalse(TEXT("Cannot eat from 350 cm away"),Remote);
			TestTrue(TEXT("Blocked reservation released without external exit"),Site->GetSlotReserver(Slot)==nullptr);
		}
		U->StopCurrentAction();
		U->SetComponentTickEnabled(true);
		return true;
	}));
	return true;
}
#endif
