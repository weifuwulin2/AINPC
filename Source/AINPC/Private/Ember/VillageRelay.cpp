#include "Ember/EmberDuty.h"
#include "Ember/EmberwatchSubsystem.h"
#include "Components/UtilityAIComponent.h"
#include "Components/PersonalityComponent.h"
#include "Components/FactionReputationComponent.h"
#include "Actions/Action_Attack.h"
#include "Actions/Action_Flee.h"
#include "UtilityAI/UNPCMentalState.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"

namespace
{
	bool IsCarryingTarget(APawn* Player, APawn* Helper)
	{
		if (!IsValid(Player) || !IsValid(Helper) || Player->GetVelocity().SizeSquared() > 20.*20.) return false;
		const auto Delta = Helper->GetActorLocation() - Player->GetActorLocation();
		return FMath::Abs(Delta.Z) < 110. && Delta.Size2D() < 850. &&
			FVector::DotProduct(Player->GetControlRotation().Vector().GetSafeNormal2D(),Delta.GetSafeNormal2D()) > .76 &&
			Village::CanSee(Helper,Player);
	}

	UAnimInstance* HelperAnim(AAIController* AI)
	{
		auto* C = AI ? Cast<ACharacter>(AI->GetPawn()) : nullptr;
		return C && C->GetMesh() ? C->GetMesh()->GetAnimInstance() : nullptr;
	}
}

bool UEmberwatchSubsystem::MayHelp(const FResident& R, APawn* Player, float* OutWillingness) const
{
	auto* P = R.Pawn.Get();
	if (!P || !P->GetController() || !Player || R.Person.Trust < 1 || R.bDisavowed || R.Danger.IsValid() ||
		P->ActorHasTag("Dead") || P->ActorHasTag("Status.Dead") ||
		Player->ActorHasTag("Dead") || Player->ActorHasTag("Status.Dead") ||
		R.Person.Ore || R.Person.Grain || R.Person.Fuel || R.Person.Hunger >= .5f || R.Person.Fatigue >= .5f ||
		Visitor.Grain + Visitor.Fuel != 1 || (Visitor.Grain ? Town.Meals > 9 : Town.Heat >= 99.f) ||
		FVector::Dist2D(Player->GetActorLocation(),Hearth) < 300.) return false;
	auto* U = P->GetController()->FindComponentByClass<UUtilityAIComponent>();
	auto* Rep = P->FindComponentByClass<UFactionReputationComponent>();
	if (!U || !Rep || Rep->GetAttitudeTowards(Player) < 50.f) return false;
	const float Now = GetWorld()->GetTimeSeconds();
	const auto* Found = U->AvailableActions.FindByPredicate([Now](const auto* A) {
		const auto* Relay = Cast<UEmberRelay>(A);
		return Relay && Relay->Available(Now);
	});
	auto* AI = Cast<AAIController>(P->GetController());
	if (!Found || !AI) return false;
	const float Willing = CastChecked<UEmberRelay>(*Found)->Willingness(AI);
	if (Willing <= 0.f) return false;
	if (OutWillingness) *OutWillingness = Willing;
	const auto* Current = U->CurrentAction;
	if (Current && !Current->IsA<UEmberRelay>() &&
		(Current->Priority >= EActionPriority::Needs || Current->IsA<UAction_Attack>() ||
		 Current->IsA<UAction_Flee>() || Current->IsCommitted(Now))) return false;
	const auto Job = Visitor.Grain ? Village::ETask::Cook : Village::ETask::Tend;
	const bool CanFinish = U->AvailableActions.ContainsByPredicate([Job](const auto* A) {
		const auto* Work = Cast<UEmberDuty>(A);
		return Work && Work->Job == Job;
	});
	return CanFinish && IsCarryingTarget(Player,P);
}

void UEmberwatchSubsystem::UpdateOffer(APawn* Player, float Step)
{
	OfferText.Reset();
	FResident* Best = nullptr;
	float Score = -1.f;
	if (Player && (Visitor.Grain || Visitor.Fuel))
	{
		for (auto& R : People)
		{
			float Willing = 0.f;
			if (!MayHelp(R,Player,&Willing)) continue;
			auto* Pawn = R.Pawn.Get();
			auto* Traits = Pawn->GetController()->FindComponentByClass<UPersonalityComponent>();
			const float Kind = Traits ? Traits->GetTraitValue(EOCEANTrait::Agreeableness) : .5f;
			const float Value = Willing * (2.f + Kind + .15f*R.Person.Trust - Player->GetDistanceTo(Pawn)/850.f);
			if (Pawn == Volunteer.Get()) { Best = &R; break; }
			if (Value > Score) { Best = &R; Score = Value; }
		}
	}
	if (!Best)
	{
		Volunteer.Reset();
		OfferAge = 0.f;
		return;
	}
	if (Volunteer != Best->Pawn) OfferAge = 0.f;
	Volunteer = Best->Pawn;
	OfferAge += Step;
	OfferText = Best->Name + (OfferAge < 2.f ? TEXT("   需要我帮忙吗？看着我停留两秒，转身取消。") :
		TEXT("   这趟我帮你送。转身或走开可取消。"));
}

bool UEmberwatchSubsystem::TakeLoad(APawn* Helper)
{
	auto* Player = UGameplayStatics::GetPlayerPawn(GetWorld(),0);
	auto* R = People.FindByPredicate([Helper](const auto& Entry){ return Entry.Pawn.Get()==Helper; });
	if (!R || !Player || Volunteer.Get()!=Helper || OfferAge < 2.f || !MayHelp(*R,Player) ||
		Helper->GetDistanceTo(Player)>185.f) return false;
	// The item already exists. Transfer ownership without changing production or goodwill.
	Swap(R->Person.Grain,Visitor.Grain);
	Swap(R->Person.Fuel,Visitor.Fuel);
	R->bCarryingForPlayer = true;
	bLeavePickup = true;
	CarryTime = OfferAge = 0.f;
	Volunteer.Reset();
	OfferText.Reset();
	Report(R->Name + (R->Person.Grain ? TEXT("接过你的麦子，准备去煮粥。") : TEXT("接过你的煤袋，准备去添火。")));
	Checkpoint();
	return true;
}

float UEmberRelay::CalculateScore(UNPCMentalState* State, AAIController* AI, bool bLogDebug)
{
	if (!AI || !State || !AI->GetPawn() || State->Hunger >= .5f || State->Fatigue >= .5f ||
		!Available(AI->GetWorld()->GetTimeSeconds())) return 0.f;
	auto* S = AI->GetWorld()->GetSubsystem<UEmberwatchSubsystem>();
	if (!S || S->Volunteer.Get() != AI->GetPawn()) return 0.f;
	return (28.f + CalculateScheduleBonus(AI, bLogDebug)) * Willingness(AI);
}

void UEmberRelay::Enter_Implementation(AAIController* AI)
{
	Super::Enter_Implementation(AI);
	bLifting = false;
	LastMove = -10.f;
	AI->StopMovement();
	if (auto* Player = UGameplayStatics::GetPlayerPawn(AI,0)) AI->SetFocus(Player);
}

void UEmberRelay::Execute_Implementation(AAIController* AI)
{
	APawn* P = AI ? AI->GetPawn() : nullptr;
	auto* Player = UGameplayStatics::GetPlayerPawn(AI,0);
	if (!P || !Player) return;
	auto* S = AI->GetWorld()->GetSubsystem<UEmberwatchSubsystem>();
	if (!S || S->Volunteer.Get()!=P || S->OfferAge < 2.f) return;
	const float Now = AI->GetWorld()->GetTimeSeconds();
	if (Now-ActionStartTime > 8.f)
	{
		RetryAfter = Now + 6.f;
		S->Volunteer.Reset();
		return;
	}
	if (P->GetDistanceTo(Player)>175.f)
	{
		if (Now-LastMove >= 1.f && AI->GetMoveStatus()==EPathFollowingStatus::Idle)
		{
			AI->MoveToActor(Player,45.f,true,true,true,nullptr,false);
			LastMove = Now;
		}
		return;
	}
	auto* Anim = HelperAnim(AI);
	if (!Anim || !Lift) return;
	if (!bLifting)
	{
		AI->StopMovement();
		bLifting = Anim->Montage_Play(Lift) > 0.f;
		return;
	}
	if (!Anim->Montage_IsPlaying(Lift)) { bLifting = false; return; }
	if (Anim->Montage_GetPosition(Lift) >= FMath::Min(.6f,.4f*Lift->GetPlayLength()))
		S->TakeLoad(P);
}

void UEmberRelay::Exit_Implementation(AAIController* AI)
{
	if (auto* Anim = HelperAnim(AI); Anim && bLifting && Anim->Montage_IsPlaying(Lift)) Anim->Montage_Stop(.15f,Lift);
	bLifting = false;
	if (AI)
	{
		AI->StopMovement();
		AI->ClearFocus(EAIFocusPriority::Gameplay);
	}
	Super::Exit_Implementation(AI);
}
