#include "Actions/Action_SmartObject.h"
#include "Social/SocialGameplayTags.h"
#include "Controller/UtilityAIController.h"
#include "Components/UtilityAIComponent.h"
#include "UtilityAI/UNPCMentalState.h"
#include "Components/SensoryComponent.h"
#include "Components/SmartObjectComponent.h"
#include "Subsystems/SmartObjectManager.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationSystem.h"
#include "AINPC.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/Character.h"

// Helper: Project a location to the NavMesh
static FVector ProjectToNavMesh(UWorld* World, const FVector& Location, float QueryExtent = 500.0f)
{
	if (!World) return Location;

	UNavigationSystemV1* NavSys = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!NavSys) return Location;

	FNavLocation NavLocation;
	const FVector QueryExtentVec(QueryExtent, QueryExtent, QueryExtent);

	if (NavSys->ProjectPointToNavigation(Location, NavLocation, QueryExtentVec))
	{
		return NavLocation.Location;
	}

	// Fallback: Try with larger extent for very underground objects
	const FVector LargeExtent(1000.0f, 1000.0f, 1000.0f);
	if (NavSys->ProjectPointToNavigation(Location, NavLocation, LargeExtent))
	{
		AINPC_LOG(Warning, "Had to use large query extent to find NavMesh for location %s", *Location.ToString());
		return NavLocation.Location;
	}

	AINPC_LOG(Error, "Failed to project location %s to NavMesh!", *Location.ToString());
	return Location;
}

float UAction_SmartObject::CalculateScore(UNPCMentalState* State, AAIController* Controller, bool bLogDebug)
{
	if (!Controller || !Controller->GetWorld() || Controller->GetWorld()->GetTimeSeconds() < PathRetryAfter) return 0.f;

	if (CanEnterAction.IsBound() && !CanEnterAction.Execute()) return 0.f;

	// A long scheduled window should not keep sending a rested or full resident
	// back to the same station. Existing interactions retain their own exit conditions.
	const AUtilityAIController* UtilityController = Cast<AUtilityAIController>(Controller);
	if (UtilityController
		&& UtilityController->bEvaluateResidentNeeds
		&& State
		&& UtilityController->UtilityComp
		&& UtilityController->UtilityComp->CurrentAction != this
		&& ActivityTag.IsValid())
	{
		const bool bIsRest = ActivityTag.MatchesTag(AINPCTags::Interaction_Rest);
		const bool bIsEat = ActivityTag.MatchesTag(AINPCTags::Interaction_Eat);
		if (bIsRest && State->Fatigue < .15f) return 0.f;
		if (bIsEat && State->Hunger < .2f) return 0.f;
	}

	if (bRequiresResource && !HasResourceClaim() && Phase != ESmartInteractionPhase::Committed &&
		(!CanReserveResource.IsBound() || !CanReserveResource.Execute())) return 0.f;
	return Super::CalculateScore(State, Controller, bLogDebug);
}

static constexpr float SmartObjectSearchRadius = 5000.f;
static constexpr float SmartObjectSearchRadiusResident = 12000.f;

bool UAction_SmartObject::OwnsReservation(AAIController* Controller) const
{
	APawn* Pawn = ReservedPawn.Get();
	if (!Controller || !Pawn || Pawn != Controller->GetPawn() || !IsValid(TargetSmartObject)
		|| Pawn->ActorHasTag("Dead") || Pawn->ActorHasTag("Status.Dead")) return false;
	if (ReservedSlotIndex != INDEX_NONE)
	{
		auto* Smart = TargetSmartObject->FindComponentByClass<USmartObjectComponent>();
		return Smart && Smart->Semantics.SocialTag == SmartObjectTag && Smart->GetSlotReserver(ReservedSlotIndex) == Pawn;
	}
	auto* Manager = Controller->GetWorld()->GetSubsystem<USmartObjectManager>();
	return Manager && Manager->GetReserver(TargetSmartObject) == Pawn;
}

bool UAction_SmartObject::IsAtReservedSlot(AAIController* Controller) const
{
	if (!OwnsReservation(Controller) || Controller->GetMoveStatus() != EPathFollowingStatus::Idle) return false;
	// Validate against the authored slot, not its potentially distant NavMesh projection.
	const auto* Smart = TargetSmartObject->FindComponentByClass<USmartObjectComponent>();
	const FVector Slot = Smart ? Smart->GetInteractionLocation(ReservedSlotIndex) : TargetSmartObject->GetActorLocation();
	const FVector Here = ReservedPawn->GetActorLocation();
	return FVector::DistSquaredXY(Here, Slot) < FMath::Square(200.f) && FMath::Abs(Here.Z - Slot.Z) < 170.f;
}

static UAnimInstance* InteractionAnim(APawn* Pawn)
{
	auto* Character = Cast<ACharacter>(Pawn);
	return Character && Character->GetMesh() ? Character->GetMesh()->GetAnimInstance() : nullptr;
}

bool UAction_SmartObject::BeginReservation(AAIController* Controller)
{
	if (!Controller || !Controller->GetPawn() || !Controller->GetWorld()) return false;
	if (!SmartObjectTag.IsValid()) return false;

	USmartObjectManager* Mgr = Controller->GetWorld()->GetSubsystem<USmartObjectManager>();
	if (!Mgr) return false;

	if (CanEnterAction.IsBound() && !CanEnterAction.Execute()) return false;
	const AUtilityAIController* UC = Cast<AUtilityAIController>(Controller);
	const bool bResident = UC && UC->bEvaluateResidentNeeds;
	TargetSmartObject = Mgr->FindBestSmartObject(
		Controller->GetPawn(), SmartObjectTag,
		bResident ? SmartObjectSearchRadiusResident : SmartObjectSearchRadius);
	if (!TargetSmartObject) return false;

	ReservedPawn = Controller->GetPawn();
	LastMoveLocation = ReservedPawn->GetActorLocation();
	LastMoveRetryTime = Controller->GetWorld()->GetTimeSeconds();

	if (USmartObjectComponent* SmartComp =
			TargetSmartObject->FindComponentByClass<USmartObjectComponent>())
	{
		ReservedSlotIndex = SmartComp->TryReserveSlot(Controller->GetPawn());
		if (ReservedSlotIndex < 0)
		{
			AINPC_LOG(Warning, "[%s] Failed to reserve slot on %s (All occupied?)",
				*ActionName, *TargetSmartObject->GetName());
			TargetSmartObject = nullptr;
			ReservedPawn.Reset();
			return false;
		}


		const FVector TargetLoc = ProjectToNavMesh(
			Controller->GetWorld(), SmartComp->GetInteractionLocation(ReservedSlotIndex));
		Controller->MoveToLocation(TargetLoc, 100.0f, true, true, true);
		AINPC_LOG(Log, "[%s] Reserved Slot %d on %s, moving to %s",
			*ActionName, ReservedSlotIndex, *TargetSmartObject->GetName(), *TargetLoc.ToString());
	}
	else if (Mgr->TryReserveSmartObject(TargetSmartObject, Controller->GetPawn()))
	{
		// Legacy reservation (no SmartObjectComponent)

		Controller->MoveToActor(TargetSmartObject, 150.0f);
		AINPC_LOG(Log, "[%s] (Legacy) Reserved and moving to %s",
			*ActionName, *TargetSmartObject->GetName());
	}
	else
	{
		AINPC_LOG(Warning, "[%s] Failed to reserve resource: %s",
			*ActionName, *TargetSmartObject->GetName());
		TargetSmartObject = nullptr;
		ReservedPawn.Reset();
		return false;
	}

	Phase = ESmartInteractionPhase::Approaching;
	return true;
}

void UAction_SmartObject::Enter_Implementation(AAIController* Controller)
{
	if (TargetSmartObject || ReservedPawn.IsValid()) ReleaseInteraction(Controller);
	Super::Enter_Implementation(Controller);

	if (!Controller || !Controller->GetWorld()) return;

	TargetSmartObject = nullptr;
	ReservedSlotIndex = -1;
	ReservedPawn.Reset();
	Phase = ESmartInteractionPhase::Inactive;
	bReservedResourceUnit = false;
	bResourceReady = false;
	LastMoveRetryTime = -100.0f;
	MoveRetryCount = 0;
	if ((bRequiresResource && (!CanReserveResource.IsBound() || !CanReserveResource.Execute()))
		|| !BeginReservation(Controller))
	{
		FinishInteraction(Controller, false);
		return;
	}
	bReservedResourceUnit = bRequiresResource;
}

bool UAction_SmartObject::TryBeginInteraction(AAIController* Controller)
{
	if (!Controller || !Controller->GetPawn() || !IsValid(TargetSmartObject)) return false;
	if (Phase != ESmartInteractionPhase::Approaching) return false;
	if (!IsAtReservedSlot(Controller)) return false;

	auto* Anim = InteractionAnim(ReservedPawn.Get());
	if (bRequiresResource && (!InteractionMontage || !Anim)) return false;
	Phase = ESmartInteractionPhase::Interacting;
	ActionStartTime = Controller->GetWorld()->GetTimeSeconds();
	CommitmentStartTime = ActionStartTime;
	Controller->SetFocalPoint(TargetSmartObject->GetActorLocation());
	if (Anim && InteractionMontage)
	{
		const bool bPlayed = Anim->Montage_Play(InteractionMontage, 1.f) > 0.f;
		if (!bPlayed && bRequiresResource) return false;
		if (bPlayed && bLoopAnimation && InteractionMontage->GetNumSections() == 1)
		{
			const FName Section = InteractionMontage->GetSectionName(0);
			Anim->Montage_SetNextSection(Section, Section, InteractionMontage);
		}
	}
	SetupRecoveryTimer(Controller);
	return true;
}

void UAction_SmartObject::Execute_Implementation(AAIController* Controller)
{
	if (IsFinished() || Phase == ESmartInteractionPhase::Interrupted) return;
	if (!OwnsReservation(Controller)) { FinishInteraction(Controller, false); return; }
	const float Now = Controller->GetWorld()->GetTimeSeconds();
	if (IsInteracting())
	{
		if (!IsAtReservedSlot(Controller)) { FinishInteraction(Controller, false); return; }
		if (bRequiresResource && !bResourceReady && Now - ActionStartTime > 5.f)
		{
			FinishInteraction(Controller, false);
			return;
		}
		if (InteractionMontage && bLoopAnimation)
		{
			auto* Anim = InteractionAnim(ReservedPawn.Get());
			if (Anim && !Anim->Montage_IsPlaying(InteractionMontage))
			{
				if (bRequiresResource) { FinishInteraction(Controller, false); return; }
				if (ActionDuration <= 0.f || Now - ActionStartTime < ActionDuration)
					Anim->Montage_Play(InteractionMontage, 1.f);
			}
		}
		return;
	}
	if (IsAtReservedSlot(Controller))
	{
		if (!TryBeginInteraction(Controller)) FinishInteraction(Controller, false);
		return;
	}
	if (Now - LastMoveRetryTime <= 3.f) return;
	LastMoveRetryTime = Now;
	const FVector PawnLoc = ReservedPawn->GetActorLocation();
	const bool bProgress = Controller->GetMoveStatus() == EPathFollowingStatus::Moving &&
		FVector::Dist2D(PawnLoc, LastMoveLocation) > 25.f;
	LastMoveLocation = PawnLoc;
	if (bProgress)
	{
		MoveRetryCount = 0;
		return;
	}
	if (++MoveRetryCount >= 5)
	{
		PathRetryAfter = Now + 5.f;
		FinishInteraction(Controller, false);
		return;
	}
	auto* Pawn = ReservedPawn.Get();
	if (MoveRetryCount == 2)
	{
		auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Controller->GetWorld());
		FNavLocation Side;
		const FVector Here = Pawn->GetActorLocation();
		if (Nav && Nav->GetRandomReachablePointInRadius(Here, 375.f, Side) &&
			FVector::Dist2D(Here, Side.Location) > 120.f &&
			Controller->MoveToLocation(Side.Location, 45.f, true, true, true, false, nullptr, false)
				== EPathFollowingRequestResult::RequestSuccessful) return;
	}
	auto* Smart = TargetSmartObject->FindComponentByClass<USmartObjectComponent>();
	if (Smart)
	{
		const FVector Slot = Smart->GetInteractionLocation(ReservedSlotIndex);
		Controller->MoveToLocation(ProjectToNavMesh(Controller->GetWorld(), Slot), 100.f, true, true, true, false, nullptr, false);
	}
	else Controller->MoveToActor(TargetSmartObject, 150.f);
}

void UAction_SmartObject::FinishInteraction(AAIController* Controller, bool bSuccess)
{
	if (IsFinished()) return;
	Phase = bSuccess ? ESmartInteractionPhase::Completed : ESmartInteractionPhase::Failed;
	if (!bSuccess && Controller && Controller->GetWorld())
		PathRetryAfter = FMath::Max(PathRetryAfter, Controller->GetWorld()->GetTimeSeconds() + 1.f);
	ReleaseInteraction(Controller);
}

void UAction_SmartObject::Exit_Implementation(AAIController* Controller)
{
	if (!IsFinished()) Phase = ESmartInteractionPhase::Interrupted;
	ReleaseInteraction(Controller);
	Super::Exit_Implementation(Controller);
}

void UAction_SmartObject::ReleaseInteraction(AAIController* Controller)
{
	++TimerEpoch;
	bReservedResourceUnit = false;
	bResourceReady = false;
	UWorld* World = Controller ? Controller->GetWorld() : nullptr;
	if (World) World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
	APawn* Pawn = ReservedPawn.Get();
	if (Pawn && IsValid(TargetSmartObject))
	{
		if (auto* Smart = TargetSmartObject->FindComponentByClass<USmartObjectComponent>())
		{
			if (ReservedSlotIndex != INDEX_NONE) Smart->ReleaseSlot(ReservedSlotIndex, Pawn);
		}
		else if (auto* Manager = World ? World->GetSubsystem<USmartObjectManager>() : nullptr)
			Manager->ReleaseReservation(TargetSmartObject, Pawn);
	}
	if (Pawn && Controller && Pawn == Controller->GetPawn())
	{
		Controller->StopMovement();
		Controller->ClearFocus(EAIFocusPriority::Gameplay);
	}
	ReservedPawn.Reset();
	TargetSmartObject = nullptr;
	ReservedSlotIndex = INDEX_NONE;
	if (auto* Anim = InteractionAnim(Pawn); Anim && InteractionMontage && Anim->Montage_IsPlaying(InteractionMontage))
		Anim->Montage_Stop(.2f, InteractionMontage);
}

void UAction_SmartObject::SetupRecoveryTimer(AAIController* Controller)
{
	auto* World = Controller->GetWorld();
	World->GetTimerManager().ClearTimer(RecoveryTimerHandle);
	TWeakObjectPtr<UAction_SmartObject> WeakSelf(this);
	TWeakObjectPtr<AAIController> WeakController(Controller);
	const uint32 Epoch = ++TimerEpoch;
	World->GetTimerManager().SetTimer(RecoveryTimerHandle,
		[WeakSelf, WeakController, Epoch]()
		{
			UAction_SmartObject* Self = WeakSelf.Get();
			AAIController* Ctl = WeakController.Get();
			if (!Self || !Ctl || Self->TimerEpoch != Epoch) return;
			if (Self->Phase != ESmartInteractionPhase::Interacting && Self->Phase != ESmartInteractionPhase::Committed) return;
			if (!Self->IsAtReservedSlot(Ctl)) { Self->FinishInteraction(Ctl, false); return; }
			Self->RestoreStats(Ctl);
		}, 1.0f, true);
}

void UAction_SmartObject::RestoreStats(AAIController* Controller)
{
	AUtilityAIController* UtilController = Cast<AUtilityAIController>(Controller);
	if (!UtilController) return;

	UNPCMentalState* State = UtilController->MentalState;
	if (!State) return;

	if (!IsInteracting() || !IsAtReservedSlot(Controller)) return;
	// ✅ Read RestoreValue from SmartObject
	float RestoreRate = 0.2f; // Default fallback
	if (TargetSmartObject)
	{
		if (USmartObjectComponent* SmartComp = TargetSmartObject->FindComponentByClass<USmartObjectComponent>())
		{
			RestoreRate = SmartComp->RestoreValue;
		}
	}

	// ✅ Directly apply RestoreRate (no DeltaTime multiplication needed - timer runs every 1 second)
	if (SmartObjectTag.MatchesTag(AINPCTags::Interaction_Eat))
	{
		if (bRequiresResource)
		{
			auto* Anim = InteractionAnim(ReservedPawn.Get());
			if (!Anim || !InteractionMontage || !Anim->Montage_IsPlaying(InteractionMontage) ||
				!FMath::IsFinite(RestoreRate) || RestoreRate <= 0.f)
			{
				FinishInteraction(Controller, false);
				return;
			}
			if (State->Hunger <= .1f) { FinishInteraction(Controller, true); return; }
			if (Phase != ESmartInteractionPhase::Committed)
			{
				if (!bResourceReady) return;
				// Spend the reserved serving before applying the first recovery tick.
				if (!HasResourceClaim() || !CommitResource.IsBound() || !CommitResource.Execute(ReservedPawn.Get(), this))
				{
					FinishInteraction(Controller, false);
					return;
				}
			}
		}
		float OldHunger = State->Hunger;
		State->Hunger = FMath::Clamp(State->Hunger - RestoreRate, 0.0f, 1.0f);
		float Delta = OldHunger - State->Hunger;
		if (bRequiresResource && State->Hunger <= .1f) FinishInteraction(Controller, true);
		UTILITY_LOG(Warning, "[%s] Eating... Hunger: %.2f (-%.2f this tick, Rate: %.2f/s)",
		       *ActionName, State->Hunger, Delta, RestoreRate);
	}
	else if (SmartObjectTag.MatchesTag(AINPCTags::Interaction_Rest))
	{
		float OldFatigue = State->Fatigue;
		State->Fatigue = FMath::Clamp(State->Fatigue - RestoreRate, 0.0f, 1.0f);
		float Delta = OldFatigue - State->Fatigue;
		UTILITY_LOG(Warning, "[%s] Sleeping... Fatigue: %.2f (-%.2f this tick, Rate: %.2f/s)",
		       *ActionName, State->Fatigue, Delta, RestoreRate);
	}
	// ✅ Work actions reduce Boredom (work provides purpose and fulfillment)
	else if (SmartObjectTag.MatchesTag(FGameplayTag::RequestGameplayTag("Interaction.Work")))
	{
		float OldBoredom = State->Boredom;
		State->Boredom = FMath::Clamp(State->Boredom - RestoreRate, 0.0f, 1.0f);
		float Delta = OldBoredom - State->Boredom;
		UTILITY_LOG(Warning, "[%s] Working... Boredom: %.2f -> %.2f (Δ=%.2f, Rate: %.2f/s)",
		       *ActionName, OldBoredom, State->Boredom, Delta, RestoreRate);
	}
	else
	{
		// ⚠️ DEBUG: Log when tag doesn't match any known category
		UTILITY_LOG(Warning, "[%s] ⚠️ RestoreStats called but tag '%s' didn't match Eat/Rest/Work!",
		       *ActionName, *SmartObjectTag.ToString());
	}
    // Add more cases here as needed (e.g. Socializing -> Reduce Loneliness)
}
