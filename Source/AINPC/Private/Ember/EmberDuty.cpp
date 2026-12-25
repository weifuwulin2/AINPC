#include "Ember/EmberDuty.h"
#include "Ember/EmberwatchSubsystem.h"
#include "Controller/UtilityAIController.h"
#include "Components/UtilityAIComponent.h"
#include "Components/SmartObjectComponent.h"
#include "Components/PersonalityComponent.h"
#include "UtilityAI/UNPCMentalState.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/Character.h"
#include "NativeGameplayTags.h"
#include "EngineUtils.h"
#include "Social/SocialGameplayTags.h"

using namespace Village;

namespace
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(DepotDrop, "Interaction.Work.Ember.Deposit");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(DepotSmelt, "Interaction.Work.Ember.Smelt");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(DepotCoal, "Interaction.Work.Ember.Coal");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(FireTend, "Interaction.Work.Ember.Tend");
	UE_DEFINE_GAMEPLAY_TAG_STATIC(FireCook, "Interaction.Work.Ember.Cook");

	FGameplayTag JobTag(ETask Job)
	{
		switch (Job)
		{
		case ETask::Harvest: return FGameplayTag::RequestGameplayTag(TEXT("Interaction.Work.Farm"));
		case ETask::Mine: return FGameplayTag::RequestGameplayTag(TEXT("Interaction.Work.Mine"));
		case ETask::Sell: return DepotDrop;
		case ETask::Smelt: return DepotSmelt;
		case ETask::Collect: return DepotCoal;
		case ETask::Tend: return FireTend;
		case ETask::Cook: return FireCook;
		default: return {};
		}
	}

	UAnimMontage* VillageMotion(const TCHAR* Name)
	{
		const FString Path = FString::Printf(TEXT("/Game/CityAnimations_pack2/Animation/%s.%s"),Name,Name);
		auto* Sequence = LoadObject<UAnimSequence>(nullptr,*Path);
		return Sequence ? UAnimMontage::CreateSlotAnimationAsDynamicMontage(Sequence,TEXT("DefaultSlot"),.15f,.15f,1.f,1) : nullptr;
	}
}

void UEmberwatchSubsystem::AddStations()
{
	// These are real Smart Objects. The native manager owns selection and reservations.
	auto Station = [this](FGameplayTag Tag, FVector Center, float Radius, int32 Count)
	{
		if (!Tag.IsValid()) return;
		// Keep level-authored props, including their own slot offsets and restore rates.
		// Only supply a missing station at this site. A distant stall belongs to another site.
		for (TActorIterator<AActor> It(GetWorld()); It; ++It)
		{
			const auto* Existing = It->FindComponentByClass<USmartObjectComponent>();
			if (!Existing || !Existing->IsRegistered() || Existing->Semantics.SocialTag != Tag) continue;
			if (FVector::Dist2D(It->GetActorLocation(), Center) <= Radius + 180.f &&
				FMath::Abs(It->GetActorLocation().Z - Center.Z) < 170.f) return;
		}
		auto* Site = GetWorld()->SpawnActor<AActor>();
		if (!Site) return;
		auto* Root = NewObject<USceneComponent>(Site);
		Site->SetRootComponent(Root);
		Root->RegisterComponent();
		Site->SetActorLocation(Center);
		auto* Smart = NewObject<USmartObjectComponent>(Site);
		Smart->Semantics.SocialTag = Tag;
		Smart->SlotOffsets.Reset();
		Smart->RestoreValue = Tag == AINPCTags::Interaction_Eat ? .16f : Tag == AINPCTags::Interaction_Rest ? .09f : .035f;
		for (int32 Index=0; Index<Count; ++Index)
		{
			const double Angle = PI + Index * (2. * PI / Count);
			Smart->SlotOffsets.Add(FVector(Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle),0));
		}
		Smart->RegisterComponent();
	};
	Station(JobTag(ETask::Harvest),Field,150,4);
	Station(JobTag(ETask::Mine),Seam,205,4);
	Station(AINPCTags::Interaction_Eat,Hearth+FVector(410,105,0),165,5);
	Station(AINPCTags::Interaction_Rest,FVector(8950,1010,0),180,6);
	for (const auto Job : {ETask::Sell, ETask::Smelt, ETask::Collect})
		Station(JobTag(Job), Depot, 230, 5);
	for (const auto Job : {ETask::Tend, ETask::Cook})
		Station(JobTag(Job), Hearth, 200, 4);
	Station(FGameplayTag::RequestGameplayTag(TEXT("Interaction.Work.Trade")),Depot,225,4);
	Station(FGameplayTag::RequestGameplayTag(TEXT("Interaction.Work.Command")),FVector(9020,590,0),120,2);
	Station(FGameplayTag::RequestGameplayTag(TEXT("Interaction.Work.Guard")),FVector(7860,10,0),120,2);
}

void UEmberwatchSubsystem::InstallDuties(FResident& R)
{
	auto* AI = Cast<AUtilityAIController>(R.Pawn->GetController());
	auto* U = AI ? AI->FindComponentByClass<UUtilityAIComponent>() : nullptr;
	if (!U || !U->ActionDataTable) return;
	// Leave the action table and the designer's animation assignments intact.
	for (auto* Entry : U->AvailableActions)
	{
		auto* Action = Cast<UAction_SmartObject>(Entry);
		if (!Action) continue;
		if (Action->SmartObjectTag == JobTag(ETask::Mine) || Action->SmartObjectTag == JobTag(ETask::Harvest))
		{
			const ETask Job = Action->SmartObjectTag == JobTag(ETask::Mine) ? ETask::Mine : ETask::Harvest;
			Action->CanEnterAction.BindWeakLambda(this, [this, Pawn=R.Pawn, Job]()
			{
				if (!Pawn.IsValid()) return false;
				const auto* Resident = People.FindByPredicate([Pawn](const auto& E){ return E.Pawn == Pawn; });
				return Resident && CanComplete(Resident->Person, Town, Job);
			});
		}
		if (!Action->SmartObjectTag.MatchesTag(AINPCTags::Interaction_Eat)) continue;
		Action->bRequiresResource = true;
		Action->CanReserveResource.BindUObject(this, &UEmberwatchSubsystem::HasFreeMeal);
		Action->CommitResource.BindUObject(this, &UEmberwatchSubsystem::CommitMeal);
	}
	const auto* Farm = U->ActionDataTable->FindRow<FUtilityActionConfig>(TEXT("Work_Farm"),TEXT("Emberwatch"),false);
	if (!Farm) return;
	for (const auto Job : {ETask::Harvest, ETask::Sell, ETask::Smelt, ETask::Collect, ETask::Tend, ETask::Cook})
	{
		if (Job == ETask::Sell && R.Person.Role != ERole::Miner) continue;
		if (Job == ETask::Smelt && R.Person.Role != ERole::Trader && R.Person.Role != ERole::Steward) continue;
		if ((Job == ETask::Tend || Job == ETask::Collect) && R.Person.Role != ERole::Guard && R.Person.Role != ERole::Steward) continue;
		if ((Job == ETask::Harvest || Job == ETask::Cook) && R.Person.Role != ERole::Miner && R.Person.Role != ERole::Steward && R.Person.Role != ERole::Trader) continue;
		if (U->AvailableActions.ContainsByPredicate([Job](const auto* Entry){
			const auto* Duty = Cast<UEmberDuty>(Entry);
			return Duty && Duty->Job == Job;
		})) continue;
		auto* Duty = NewObject<UEmberDuty>(U);
		Duty->InitFromConfig(*Farm);
		Duty->Job = Job;
		Duty->SmartObjectTag = JobTag(Job);
		Duty->ActivityTag = Duty->SmartObjectTag;
		Duty->DirectiveTag = AINPCTags::Directive_Work;
		Duty->ActionName = Job == ETask::Harvest ? Farm->ActionName : Duty->SmartObjectTag.ToString();
		Duty->ActionDuration = 0.f;
		Duty->CommitmentTime = .4f;
		Duty->Priority = EActionPriority::Work;
		Duty->InteractionMontage = Job == ETask::Harvest && Farm->InteractionMontage ?
			Farm->InteractionMontage : VillageMotion(TEXT("Collect_in_basket_1"));
		Duty->bLoopAnimation = true;
		if (Duty->InteractionMontage) U->AvailableActions.Add(Duty);
	}
	if (R.Person.Role != ERole::Courier &&
		!U->AvailableActions.ContainsByPredicate([](auto* Entry){ return Entry && Entry->IsA(UEmberRelay::StaticClass()); }))
	{
		auto* Relay = NewObject<UEmberRelay>(U);
		Relay->Lift = VillageMotion(TEXT("Collect_in_basket_1"));
		Relay->ActivityTag = AINPCTags::Interaction_Social;
		Relay->Priority = EActionPriority::Social;
		Relay->ActionName = TEXT("Help carry supplies");
		if (Relay->Lift) U->AvailableActions.Add(Relay);
	}
}

float UEmberDuty::CalculateScore(UNPCMentalState* State, AAIController* Controller, bool bLogDebug)
{
	if (!Controller || !State || !Controller->GetPawn()) return 0.f;
	const float Now = Controller->GetWorld()->GetTimeSeconds();
	const auto* Town = Controller->GetWorld()->GetSubsystem<UEmberwatchSubsystem>();
	// A hungry cook can still prepare food when no unclaimed meal is left.
	const bool bPantryEmpty = Town && (Job == ETask::Harvest || Job == ETask::Cook) && !Town->HasFreeMeal();
	if (Now < PathRetryAfter || Now < BackoffUntil || State->Fatigue >= .6f) return 0.f;
	if (!bPantryEmpty && State->Hunger >= .58f) return 0.f;
	const auto* Utility = Controller->FindComponentByClass<UUtilityAIComponent>();
	if (Utility && Utility->CurrentAction)
	{
		const auto* Current = Utility->CurrentAction;
		if (Current->Priority == EActionPriority::Needs && !Current->CheckExitConditions(State,Controller) &&
			(Current->IsCommitted(Now) || State->Hunger > .28f || State->Fatigue > .28f)) return 0.f;
		if (Current == this && Now - ActionStartTime > 14.f)
		{
			BackoffUntil = Now + 6.f;
			return 0.f;
		}
	}
	const float Raw = Town ? Town->DutyScore(Controller->GetPawn(), Job) : 0.f;
	if (Raw <= 0.f) return 0.f; // Schedule cannot conjure supplies or a legal job.

	// Preserve the urgency of finishing a load and preventing an empty pantry or cold hearth.
	const bool Carrying = Job == ETask::Cook || Job == ETask::Sell || Job == ETask::Tend;
	const bool Shortage = (Job == ETask::Harvest && Town->Town.Meals <= 1) ||
		((Job == ETask::Collect || Job == ETask::Smelt) && Town->Town.Heat < 32.f);
	const float Bonus = CalculateScheduleBonus(Controller, bLogDebug);
	// Routine extra work uses the same motivation scale as authored work actions.
	// 18 is the maximum unboosted work value (12 + 4 duty + 2 kindness).
	float Score = Carrying || Shortage ? Raw + BaseReward * Bonus : BaseReward * (Raw / 18.f + Bonus);
	if (Job == ETask::Harvest)
		Score *= 1.f + CalculateIntentionBonus(State, bLogDebug);
	Score = ApplyEmotionMatrix(Score, Controller, bLogDebug);
	return Carrying || Shortage ? Score : ApplyDirectiveModifier(Score, Controller, bLogDebug);
}

float UEmberwatchSubsystem::DutyScore(const APawn* Pawn, ETask Job) const
{
	const auto* R = People.FindByPredicate([Pawn](const auto& Entry){return Entry.Pawn.Get()==Pawn;});
	if (!R) return 0.f;
	const auto& P = R->Person;
	if (!CanComplete(P, Town, Job)) return 0.f;
	const auto* Traits = Pawn->GetController()->FindComponentByClass<UPersonalityComponent>();
	const float Duty = Traits ? Traits->GetTraitValue(EOCEANTrait::Conscientiousness) : .5f;
	const float Kind = Traits ? Traits->GetTraitValue(EOCEANTrait::Agreeableness) : .5f;
	const float Curious = Traits ? Traits->GetTraitValue(EOCEANTrait::Openness) : .5f;
	const float Work = 12.f + 4.f*Duty + 2.f*Kind;
	if (P.Grain) return Job == ETask::Cook && Town.Meals <= 9 ? Work : 0.f;
	if (P.Fuel) return Job == ETask::Tend && Town.Heat < 99 ? Work : 0.f;
	if (P.Ore && Town.Ore < 6) return Job == ETask::Sell ? Work + (Town.Leader == 0 ? 3.f : 0.f) : 0.f;
	if (P.Ore) return 0.f;
	switch (Job)
	{
	case ETask::Harvest:
		// Help replenish the pantry before a shortage. Never create grain here.
		if (KnowsAid(*R) && bDeliveredFood && Town.Meals <= 6 &&
			(P.Role == ERole::Trader || (P.Role == ERole::Miner && Kind > .45f)))
			return 10.f + 4.f*Kind + 3.f*Curious;
		if (Town.Meals > (Town.Leader == 1 ? 6 : 4)) return 0.f;
		if (P.Role == ERole::Steward || (P.Role == ERole::Trader && Town.Meals <= 2) ||
			(P.Role == ERole::Miner && Town.Meals == 0 && Kind > .45f)) return 9.f + Kind*4.f + Curious*3.f;
		break;
	case ETask::Smelt:
		if (Town.Ore && Town.Fuel < 4 && (P.Role == ERole::Trader || Town.Heat < 32)) return Work;
		break;
	case ETask::Collect:
		if (KnowsAid(*R) && !bDeliveredFood && Town.Fuel && Town.Heat < 64.f &&
			P.Role == ERole::Steward) return Work;
		if (Town.Fuel && Town.Heat < (P.Role == ERole::Guard ? (Town.Leader == 2 ? 82 : 69) : 32)) return Work;
		break;
	default: break;
	}
	return 0.f;
}

bool UEmberwatchSubsystem::HasFreeMeal() const
{
	int32 Claims = 0;
	for (const FResident& R : People)
	{
		const auto* AI = R.Pawn.IsValid() ? Cast<AUtilityAIController>(R.Pawn->GetController()) : nullptr;
		const auto* U = AI ? AI->UtilityComp : nullptr;
		const auto* Action = U ? Cast<UAction_SmartObject>(U->CurrentAction) : nullptr;
		if (!Action) continue;
		if (Action->HasResourceClaim()) ++Claims;
	}
	return Claims < Town.Meals;
}

bool UEmberwatchSubsystem::CommitMeal(APawn* Pawn, UAction_SmartObject* Action)
{
	if (!Pawn || !Action || !Action->HasResourceClaim() || !Action->IsInteracting()) return false;
	FResident* R = People.FindByPredicate([Pawn](const FResident& E){ return E.Pawn.Get() == Pawn; });
	if (!R || R->Job != ETask::Eat) return false;
	auto* C = Cast<AAIController>(Pawn->GetController());
	auto* AI = Cast<AUtilityAIController>(C);
	auto* U = AI ? AI->FindComponentByClass<UUtilityAIComponent>() : nullptr;
	if (!U || U->CurrentAction != Action || R->Active.Get() != Action) return false;
	if (R->bSettled || !Action->bResourceReady || !Action->IsAtReservedSlot(C)) return false;
	if (!Village::Complete(R->Person, Town, Village::ETask::Eat)) return false;
	Action->MarkCommitted();
	++MealPlays;
	R->bSettled = true;
	++R->Completed;
	bDirty = true;
	UE_LOG(LogTemp, Log, TEXT("[NativeVillage] %s meal committed (meals=%d)"), *R->Name, Town.Meals);
	return true;
}

void UEmberwatchSubsystem::Work(FResident& R)
{
	auto* Pawn = R.Pawn.Get();
	auto* AI = Cast<AUtilityAIController>(Pawn->GetController());
	if (!AI || !AI->MentalState) return;
	auto& P = R.Person;
	const float OldFatigue = P.Fatigue;
	P.Hunger = AI->MentalState->Hunger;
	P.Fatigue = AI->MentalState->Fatigue;
	auto* U = AI->FindComponentByClass<UUtilityAIComponent>();
	auto* Action = U ? Cast<UAction_SmartObject>(U->CurrentAction) : nullptr;
	auto* Target = Action ? Action->GetInteractionTarget() : nullptr;
	auto* Smart = IsValid(Target) ? Target->FindComponentByClass<USmartObjectComponent>() : nullptr;
	if (!Smart || !Smart->Slots.IsValidIndex(Action->GetInteractionSlot()))
	{
		R.Active.Reset();
		if (FVector::Dist2D(Pawn->GetActorLocation(), R.LastPositionWorld) > 180)
		{
			R.LastPositionWorld = Pawn->GetActorLocation();
			R.bMoving = true;
		}
		return;
	}
	if (!Action->IsAtReservedSlot(AI)) return;
	auto* Extra = Cast<UEmberDuty>(Action);
	if (R.Active.Get()!=Action || R.Started != Action->ActionStartTime)
	{
		R.Active = Action;
		R.Started = Action->ActionStartTime;
		R.LastPosition = -1.f;
		R.Played = 0.f;
		R.bSettled = false;
		if (Extra) R.Job = Extra->Job;
		else if (Action->SmartObjectTag == JobTag(ETask::Mine)) R.Job = ETask::Mine;
		else if (Action->SmartObjectTag == JobTag(ETask::Harvest)) R.Job = ETask::Harvest;
		else if (Action->SmartObjectTag.MatchesTag(AINPCTags::Interaction_Eat)) R.Job = ETask::Eat;
		else if (Action->SmartObjectTag.MatchesTag(AINPCTags::Interaction_Rest)) R.Job = ETask::Rest;
		else R.Job = ETask::Inspect;
	}
	if (R.bSettled) return;
	if (R.Job == ETask::Inspect) { R.bSettled = true; ++P.Work; return; }

	// A reservation or elapsed travel time alone cannot create inventory.
	auto* Character = Cast<ACharacter>(Pawn);
	auto* Anim = Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
	auto* Clip = Action->InteractionMontage;
	if (!Anim || !Clip || !Anim->Montage_IsPlaying(Clip)) return;
	const float Position = Anim->Montage_GetPosition(Clip);
	if (R.LastPosition >= 0.f && Position > R.LastPosition) R.Played += Position - R.LastPosition;
	R.LastPosition = Position;
	if (R.Played < FMath::Min(.65f, Clip->GetPlayLength() * .35f)) return;

	if (R.Job == ETask::Eat)
	{
		// The original recovery timer will spend one serving on its first valid tick.
		// Merely starting the animation cannot spend a meal or restore hunger.
		Action->bResourceReady = true;
		return;
	}
	if (R.Job == ETask::Rest)
	{
		if (P.Fatigue >= OldFatigue) return;
		++SleepPlays;
		++P.Work;
	}
	else
	{
		if (Extra) Extra->BackoffUntil = GetWorld()->GetTimeSeconds() + 1.5f;
		if (!Complete(P,Town,R.Job))
		{
			R.bSettled = true;
			Action->FinishInteraction(AI, false);
			return;
		}
		if (R.Job == ETask::Mine) ++MinePlays;
		if (R.Job == ETask::Harvest)
		{
			++HarvestPlays;
			CutWheat(Pawn->GetActorLocation());
		}
		Settle(R);
	}
	Action->MarkCommitted();
	R.bSettled = true;
	++R.Completed;
	UE_LOG(LogTemp,Log,TEXT("[NativeVillage] %s %s progress=%.2f hunger=%.3f fatigue=%.3f"),*R.Name,*Action->SmartObjectTag.ToString(),R.Played,P.Hunger,P.Fatigue);
}
