#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/AutomationCommon.h"
#include "Misc/AutomationTest.h"
#include "Ember/EmberwatchSubsystem.h"
#include "Ember/EmberDuty.h"
#include "Ember/VillageArchive.h"
#include "Controller/UtilityAIController.h"
#include "Components/UtilityAIComponent.h"
#include "Components/FactionReputationComponent.h"
#include "UtilityAI/UNPCMentalState.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageRelayTest,"AINPC.Village.Relay",EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FVillageRelayTest::RunTest(const FString&)
{
	using namespace Village;
	if (!FParse::Param(FCommandLine::Get(),TEXT("EmberwatchQA")) ||
		!FParse::Param(FCommandLine::Get(),TEXT("VillageRelayQA"))) { AddInfo(TEXT("Run separately with -VillageRelayQA")); return true; }
	UWorld* W = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) W = Context.World();
	auto* S = W ? W->GetSubsystem<UEmberwatchSubsystem>() : nullptr;
	auto* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!S || !Player || !TestEqual(TEXT("Full village"),S->People.Num(),8)) return false;
	const bool Fuel = FParse::Param(FCommandLine::Get(),TEXT("VillageFuelQA"));
	auto* R = S->People.FindByPredicate([Fuel](const auto& Entry){return Entry.Person.Role == (Fuel ? ERole::Guard : ERole::Trader);});
	auto* Worker = R ? R->Pawn.Get() : nullptr;
	auto* AI = Worker ? Cast<AUtilityAIController>(Worker->GetController()) : nullptr;
	auto* U = AI ? AI->FindComponentByClass<UUtilityAIComponent>() : nullptr;
	auto* Rep = Worker ? Worker->FindComponentByClass<UFactionReputationComponent>() : nullptr;
	if (!U || !AI->MentalState || !Rep) return false;
	U->StopCurrentAction();
	AI->StopMovement();
	AI->MentalState->Hunger = R->Person.Hunger = .1f;
	AI->MentalState->Fatigue = R->Person.Fatigue = .1f;
	Rep->PersonalReputations.Add(Player,50.f);
	const FVector At(7040,0,95);
	Player->SetActorLocation(At,false,nullptr,ETeleportType::TeleportPhysics);
	PC->SetControlRotation(FRotator::ZeroRotator);
	Worker->SetActorLocationAndRotation(At+FVector(480,0,0),FRotator(0,180,0),false,nullptr,ETeleportType::TeleportPhysics);
	AI->SetControlRotation(FRotator(0,180,0));
	if (Fuel)
	{
		// Return any initial sack the guard has already collected before the test started.
		if (R->Person.Fuel) { --R->Person.Fuel; ++S->Town.Fuel; }
		S->Town.Heat = 46.f;
	}
	if (!TestTrue(TEXT("One load picked"),Complete(S->Visitor,S->Town,Fuel ? ETask::Collect : ETask::Harvest))) return false;
	S->UpdateOffer(Player,.25f);
	TestFalse(TEXT("A stranger cannot take the load"),S->Volunteer.IsValid());
	// A previous witnessed delivery establishes the connection, independent of short-lived news.
	++S->DeliveryId;
	S->Observe(*R,Player,.25f,true);
	S->AidExpires = S->Elapsed;
	TestTrue(TEXT("Eyewitness recognizes player"),R->Person.Trust == 1 && S->MayHelp(*R,Player));
	const EEmotionState SavedEmotion = AI->MentalState->CurrentEmotion;
	AI->CurrentEmotion = AI->MentalState->CurrentEmotion = EEmotionState::Disgust;
	TestFalse(TEXT("Disgust suppresses cooperation"), S->MayHelp(*R, Player));
	S->UpdateOffer(Player,.25f);
	TestTrue(TEXT("Volunteer not this worker"), S->Volunteer.Get() != Worker);
	AI->CurrentEmotion = AI->MentalState->CurrentEmotion = EEmotionState::Happy;
	float Willing = 0.f;
	TestTrue(TEXT("Happy villager will help"), S->MayHelp(*R, Player, &Willing));
	TestTrue(TEXT("Willingness above baseline"), Willing > 1.f);
	AI->CurrentEmotion = AI->MentalState->CurrentEmotion = SavedEmotion;
	S->UpdateOffer(Player,2.1f);
	TestFalse(TEXT("No handoff from 480 cm"),S->TakeLoad(Worker));
	PC->SetControlRotation(FRotator(0,180,0));
	S->UpdateOffer(Player,.25f);
	TestTrue(TEXT("Turning away cancels without losing cargo"),!S->Volunteer.IsValid() &&
		S->Visitor.Grain+S->Visitor.Fuel==1 && !R->Person.Grain && !R->Person.Fuel);
	PC->SetControlRotation(FRotator::ZeroRotator);
	R->Danger=Player;
	TestFalse(TEXT("Danger suspends cooperation"),S->MayHelp(*R,Player));
	R->Danger.Reset();
	R->Person.Hunger=.8f;
	TestFalse(TEXT("Hungry villagers put their needs first"),S->MayHelp(*R,Player));
	R->Person.Hunger=.1f;
	S->UpdateOffer(Player,.25f);
	S->bTestSave = true;
	// From here the AI runs unaided. No forced movement, action selection, or production.
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,S,Worker,Player,Fuel,Start=S->Elapsed,
		Approached=false,Took=false,Delivered=false,Before=0]() mutable {
		if (!IsValid(S) || !IsValid(Player)) { AddError(TEXT("Lost test world or player")); return true; }
		auto* Entry = S->People.FindByPredicate([Worker](const auto& Candidate){return Candidate.Pawn.Get()==Worker;});
		if (!Entry || !IsValid(Worker) || !Worker->GetController()) { AddError(TEXT("Lost volunteer")); return true; }
		auto* Utility = Worker->GetController()->FindComponentByClass<UUtilityAIComponent>();
		auto* Action = Utility ? Utility->CurrentAction : nullptr;
		if (Action && Action->IsA<UEmberRelay>() && Worker->GetDistanceTo(Player)<320.f) Approached=true;
		if (!Took && Entry->bCarryingForPlayer)
		{
			Took = true;
			Before = Fuel ? S->Town.Burned : S->Town.Cooked;
			TestTrue(TEXT("Actual approach and transfer"),Approached && Worker->GetDistanceTo(Player)<=185.f &&
				!S->Visitor.Grain && !S->Visitor.Fuel && (Fuel ? Entry->Person.Fuel : Entry->Person.Grain)==1 && !S->TakeLoad(Worker));
			auto* Save = Cast<UVillageArchive>(UGameplayStatics::LoadGameFromSlot(S->SavePrefix()+(S->Generation%2 ? TEXT("_A") : TEXT("_B")),0));
			TestTrue(TEXT("One recorded owner in transit"),Save && Save->Valid() && !Save->PlayerGrain && !Save->PlayerFuel &&
				Save->People.ContainsByPredicate([Entry,Fuel](const auto& Record) {
					return Record.Id==Entry->Id && Record.bCarryingForPlayer && (Fuel ? Record.Fuel : Record.Grain)==1 && Record.Trust==1;
				}));
		}
		if (Took && !Entry->bCarryingForPlayer)
		{
			Delivered = Entry->Job == (Fuel ? ETask::Tend : ETask::Cook) && !Entry->Person.Grain && !Entry->Person.Fuel &&
				(Fuel ? S->Town.Burned : S->Town.Cooked)>Before &&
				FVector::Dist2D(Worker->GetActorLocation(),S->Hearth)<425.f && Entry->Person.Trust==1;
		}
		if (!Delivered && S->Elapsed - Start < 35.f) return false;
		TestTrue(TEXT("Helper reached hearth and completed work"),Delivered);
		UE_LOG(LogTemp,Display,TEXT("Village relay fuel=%d approach=%d transfer=%d delivered=%d"),Fuel,Approached,Took,Delivered);
		S->bTestSave = false;
		for (const auto End : {TEXT("_A"),TEXT("_B")}) UGameplayStatics::DeleteGameInSlot(S->SavePrefix()+End,0);
		return true;
	}));
	return true;
}
#endif
