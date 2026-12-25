#include "Ember/EmberDefense.h"
#include "Ember/EmberwatchSubsystem.h"
#include "Controller/UtilityAIController.h"
#include "Components/UtilityAIComponent.h"
#include "Components/PersonalityComponent.h"
#include "Components/CombatStatsComponent.h"
#include "Components/FactionReputationComponent.h"
#include "Components/MemoryComponent.h"
#include "Subsystems/TargetSelectionSubsystem.h"
#include "Social/SocialGameplayTags.h"
#include "Utilities/FactionHelpers.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISense_Sight.h"
#include "Perception/AISense_Hearing.h"
#include "CombatEnemy.h"
#include "VillageEmotion.h"
#include "Components/CognitionComponent.h"
#include "UtilityAI/MentalStateInterpolation.h"
#include "UtilityAI/UNPCMentalState.h"

namespace
{
	bool EmberResolve(float Courage, float Health, const AUtilityAIController* AI)
	{
		const float Threshold = .49f;
		const float Resolve = Courage * Health;
		if (!AI || !AI->EmotionMatrixTable || AI->CurrentEmotion == EEmotionState::Neutral)
			return Resolve >= Threshold;

		const auto* Row = Village::MoodRow(AI);
		if (!Row) return Resolve >= Threshold;

		// Weigh both alternatives here, before checking whether combat is authorized.
		const float CombatDrive = FMath::Max(0.f, Row->Combat) * Resolve;
		const float FleeDrive = FMath::Max(0.f, Row->Flee) * Threshold;
		if (FMath::IsNearlyEqual(CombatDrive,FleeDrive)) return Resolve >= Threshold;
		return CombatDrive > FleeDrive;
	}

	bool Alive(const AActor* Actor)
	{
		return IsValid(Actor) && !Actor->ActorHasTag(TEXT("Dead")) && !Actor->ActorHasTag(TEXT("Status.Dead"));
	}

	APawn* Threat(AAIController* AI, bool& Fight)
	{
		auto* S = AI ? AI->GetWorld()->GetSubsystem<UEmberwatchSubsystem>() : nullptr;
		return S ? S->ThreatFor(AI->GetPawn(),Fight) : nullptr;
	}
}

APawn* UEmberwatchSubsystem::ThreatFor(const APawn* Pawn, bool& Fight) const
{
	Fight = false;
	for (const auto& R : People)
	{
		if (R.Pawn.Get()!=Pawn || !Alive(R.Danger.Get())) continue;
		Fight = R.bStand;
		return R.Danger.Get();
	}
	return nullptr;
}

bool UEmberwatchSubsystem::AwaitingPerception(const APawn* Pawn) const
{
	for (const auto& R : People)
		if (R.Pawn.Get() == Pawn) return R.ListenUntil > Elapsed;
	return false;
}

void UEmberwatchSubsystem::InstallDefense(FResident& R)
{
	APawn* Pawn = R.Pawn.Get();
	auto* U = Pawn->GetController()->FindComponentByClass<UUtilityAIComponent>();
	if (!U) return;

	if (U->AvailableActions.ContainsByPredicate([](auto* A){return A && A->IsA(UEmberEscape::StaticClass());})) return;
	// Only village residents use the perception-aware variant. The generic Flee
	// would otherwise select the player again after the real threat has left.
	U->AvailableActions.RemoveAll([](const UUtilityActionBase* A)
	{
		return A && A->IsA<UAction_Flee>() && A->ActionName == TEXT("Flee");
	});
	auto* Flight = NewObject<UEmberEscape>(U);
	Flight->ActivityTag = AINPCTags::Interaction_Flee;
	Flight->Priority = EActionPriority::Threat;
	Flight->ActionName = TEXT("Escape danger");
	U->AvailableActions.Add(Flight);
	auto* Defense = NewObject<UEmberDefense>(U);
	Defense->ActivityTag = AINPCTags::Interaction_Combat;
	Defense->Priority = EActionPriority::Threat;
	Defense->ActionName = TEXT("Defend village");
	U->AvailableActions.Add(Defense);
}

void UEmberwatchSubsystem::OnResidentHit(const FEventMetadata& Data)
{
	const auto& Event = Data.Event;
	if (Event.Verb != AINPCTags::Event_Combat_Damage) return;
	auto* Damaged = Event.Target.Get();
	auto* Source = Event.Instigator.Get();
	APawn* Attacker = Cast<APawn>(Source);
	if (!Attacker && Source) Attacker = Source->GetInstigator();
	if (!Alive(Attacker) || !Damaged || Attacker == Damaged || !HasShift(Cast<APawn>(Damaged))) return;
	// The impact is audible even when a worker is facing the counter. Let the
	// native hearing sense and combat policy identify the aggressor.
	UAISense_Hearing::ReportNoiseEvent(GetWorld(), Damaged->GetActorLocation(),1.f,Attacker,950.f,TEXT("EmberImpact"));
	for (auto& R : People)
	{
		auto* Pawn = R.Pawn.Get();
		if (!Alive(Pawn) || Pawn == Attacker || !Pawn->GetController()) continue;
		const bool Victim = Pawn == Damaged;
		if (!Victim && !(Village::CanSee(Pawn,Attacker) && Village::CanSee(Pawn,Cast<APawn>(Damaged)))) continue;
		R.Danger = Attacker;
		R.ListenUntil = Elapsed + 1.f;
		R.Caution = Victim ? 6.f : 4.f;
		UpdateDanger(R,0.f);
		if (!Attacker->IsPlayerControlled()) continue;
		// A new assault supersedes earlier goodwill. Do not replay the same story.
		R.AidId = DeliveryId;
		R.bDisavowed = true;
		R.AidSource.Reset();
		R.bCanShare = false;
		// The existing reputation subsystem already handles damage. Do not apply it twice.
		R.Person.Trust = FMath::Max(0,R.Person.Trust - (Victim ? 3 : 1));
		R.LastAccount = Victim ? TEXT("是你打伤了我，别靠近。") : TEXT("我看见你伤了人。");
		if (Victim) Report(R.Name + TEXT("遭到旅人袭击。"));
	}
}

void UEmberwatchSubsystem::UpdateDanger(FResident& R, float Step)
{
	APawn* Pawn = R.Pawn.Get();
	AController* AI = Pawn->GetController();
	auto* Sense = AI->FindComponentByClass<UAIPerceptionComponent>();
	R.Caution = FMath::Max(0.f,R.Caution-Step);
	if (Sense)
	{
		TArray<AActor*> Visible;
		Sense->GetCurrentlyPerceivedActors(UAISense_Sight::StaticClass(),Visible);
		float Closest = R.bThreatActive ? 1850.f : 1100.f;
		for (auto* Actor : Visible)
		{
			auto* Other = Cast<APawn>(Actor);
			if (!Alive(Other) || Other == Pawn || !Village::CanSee(Pawn,Other)) continue;
			if (!FactionHelpers::AreActorsHostile(Pawn,Other)) continue;
			const float Distance = Pawn->GetDistanceTo(Other);
			if (Distance < Closest)
			{
				Closest = Distance;
				R.Danger = Other;
				R.Caution = FMath::Max(2.2f,R.Caution);
			}
		}
	}
	auto* Enemy = R.Danger.Get();
	if (!Alive(Enemy) || R.Caution <= 0 || Pawn->GetDistanceTo(Enemy)>1850.f)
	{
		R.Danger.Reset();
		R.bStand = false;
		if (R.bThreatActive)
		{
			R.bThreatActive = false;
			if (auto* UtilAI = Cast<AUtilityAIController>(AI); UtilAI && UtilAI->MentalState)
			{
				UtilAI->MentalState->Perceived_Threat = 0.f;
				if (UtilAI->CognitionComp && UtilAI->CognitionComp->Interpolator)
					UtilAI->CognitionComp->Interpolator->SetTargetValue(TEXT("Perceived_Threat"), 0.f);
				UtilAI->RefreshResidentEmotion();
			}
		}
		return;
	}
	if (!R.bThreatActive)
	{
		R.bThreatActive = true;
		if (auto* UtilAI = Cast<AUtilityAIController>(AI))
		{
			if (UtilAI->MentalState)
				UtilAI->MentalState->Perceived_Threat = FMath::Max(UtilAI->MentalState->Perceived_Threat, .9f);
			UtilAI->RefreshResidentEmotion();
		}
	}
	auto* Traits = AI->FindComponentByClass<UPersonalityComponent>();
	const float Fear = Traits ? Traits->GetTraitValue(EOCEANTrait::Neuroticism) : .5f;
	const float Duty = Traits ? Traits->GetTraitValue(EOCEANTrait::Conscientiousness) : .5f;
	const float Ext = Traits ? Traits->GetTraitValue(EOCEANTrait::Extraversion) : .5f;
	const auto* Stats = Pawn->FindComponentByClass<UCombatStatsComponent>();
	const float Health = Stats ? Stats->GetHealthPercent() : 1.f;
	const float Courage = 0.40f*Duty + .20f*Ext + .40f*(1.f-Fear) + (R.Person.Role == Village::ERole::Guard ? .16f : 0.f);
	R.bStand = Health > .3f && EmberResolve(Courage, Health, Cast<AUtilityAIController>(AI)) && Pawn->IsA<ACombatEnemy>() &&
		FactionHelpers::AreActorsHostile(Pawn,Enemy);
}

float UEmberDefense::CalculateScore(UNPCMentalState*, AAIController* AI, bool)
{
	bool Fight = false;
	APawn* Enemy = Threat(AI,Fight);
	if (!Enemy || !Fight) return 0.f;
	auto* System = AI->GetWorld()->GetSubsystem<UTargetSelectionSubsystem>();
	// The normal target selector and combat policy must authorize this particular attacker.
	const bool Allowed = System && System->SelectTarget(AI,ETargetSelectionContext::Combat,TargetConfigOverride) == Enemy;
	UE_LOG(LogTemp,Verbose,TEXT("Village defender %s target confirmed %d"),*AI->GetName(),Allowed);
	return Allowed ? 85.f : 0.f;
}

float UEmberEscape::CalculateScore(UNPCMentalState*, AAIController* AI, bool)
{
	bool Fight = false;
	if (!Threat(AI,Fight)) return 0.f;
	// A willing defender waits briefly for sight/hearing to acquire the attacker.
	if (Fight)
	{
		const auto* S = AI->GetWorld()->GetSubsystem<UEmberwatchSubsystem>();
		return S && S->AwaitingPerception(AI->GetPawn()) ? 0.f : 55.f;
	}
	return 90.f;
}

void UEmberEscape::Enter_Implementation(AAIController* AI)
{
	bFleeFromPlayerIfNoThreats = false;
	Super::Enter_Implementation(AI);
	bool Fight = false;
	SetFleeSource(Threat(AI,Fight));
}

void UEmberEscape::Execute_Implementation(AAIController* AI)
{
	bool Fight = false;
	auto* Danger = Threat(AI,Fight);
	if (!Danger) return;
	SetFleeSource(Danger);
	Super::Execute_Implementation(AI);
}
