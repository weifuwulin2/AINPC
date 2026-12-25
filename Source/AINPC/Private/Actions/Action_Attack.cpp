#include "Actions/Action_Attack.h"
#include "AIController.h"
#include "GameFramework/Character.h"
#include "AINPC.h"
#include "Actions/UtilityCombatTree.h"
#include "StateTree.h"
#include "StateTreeExecutionContext.h"

#include "CombatEnemy.h"
#include "Subsystems/TargetSelectionSubsystem.h"
#include "Navigation/PathFollowingComponent.h"

UAction_Attack::UAction_Attack()
{
	ActionName = "Attack";
	CombatTreeAsset = FSoftObjectPath(TEXT("/Game/AI/ST_UtilityCombat.ST_UtilityCombat"));

	bNeedsTarget = true;
	TargetContext = ETargetSelectionContext::Combat;

	// Only attack enemies (reputation < 45), not neutrals (50)
	TargetConfigOverride.FriendlyReputationThreshold = 45.0f;
}

bool UAction_Attack::PrepareTarget(AAIController* Controller)
{
	APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	auto* System = Pawn && Pawn->GetWorld() ? Pawn->GetWorld()->GetSubsystem<UTargetSelectionSubsystem>() : nullptr;
	AActor* Next = System && Pawn->IsA<ACombatEnemy>()
		? System->SelectTarget(Controller, ETargetSelectionContext::Combat, TargetConfigOverride)
		: nullptr;
	// UE editor builds compile StateTrees on load, after the editor modules are initialized.
	if (Next && !CombatTree) CombatTree = CombatTreeAsset.LoadSynchronous();
	if (Next && (!CombatTree || !CombatTree->IsReadyToRun() || !Cast<UUtilityCombatSchema>(CombatTree->GetSchema())))
		Next = nullptr;
	// Scoring a candidate must never interrupt another action's movement or animation.
	if (bTreeRunning && (PreparedTarget.Get() != Next || Fighter.Get() != Pawn || !Next))
		StopCombat();
	PreparedTarget = Next;
	return PreparedTarget.IsValid();
}

bool UAction_Attack::StartCombat()
{
	if (!OwningController || !PreparedTarget.IsValid() || !CombatTree || !CombatTree->IsReadyToRun()
		|| !Cast<UUtilityCombatSchema>(CombatTree->GetSchema())) return false;

	Fighter = Cast<ACombatEnemy>(OwningController->GetPawn());
	if (!Fighter.IsValid()) return false;
	LastTreeTick = OwningController->GetWorld()->GetTimeSeconds();
	OwningController->SetFocus(PreparedTarget.Get());
	FStateTreeExecutionContext Context(*this, *CombatTree, TreeData);
	bTreeRunning = Context.IsValid() && Context.Start() == EStateTreeRunStatus::Running;
	return bTreeRunning;
}

FString UAction_Attack::GetCombatStates()
{
	if (!bTreeRunning) return {};
	FStateTreeReadOnlyExecutionContext Context(this, CombatTree.Get(), TreeData);
	return Context.GetActiveStateName();
}

void UAction_Attack::StopCombat()
{
	if (bTreeRunning)
	{
		bTreeRunning = false;
		FStateTreeExecutionContext Context(*this, *CombatTree, TreeData);
		Context.Stop();
	}
	CancelStrike();
	if (OwningController && Fighter.IsValid() && OwningController->GetPawn() == Fighter.Get())
	{
		OwningController->StopMovement();
		if (OwningController->GetFocusActor() == PreparedTarget.Get())
			OwningController->ClearFocus(EAIFocusPriority::Gameplay);
	}
	Fighter.Reset();
}

void UAction_Attack::Enter_Implementation(AAIController* Controller)
{
	Super::Enter_Implementation(Controller);
	OwningController = Controller;
	if (!PrepareTarget(Controller) || !StartCombat())
	{
		AINPC_LOG_WARNING("Attack: unable to start combat StateTree");
		StopCombat();
		PreparedTarget.Reset();
		return;
	}
	auto* System = Controller->GetWorld()->GetSubsystem<UTargetSelectionSubsystem>();
	System->OnTargetInvalidated.AddUniqueDynamic(this, &UAction_Attack::OnTargetInvalidated);
}

void UAction_Attack::Execute_Implementation(AAIController* Controller)
{
	Super::Execute_Implementation(Controller);
	if (!Controller || Controller != OwningController || !PreparedTarget.IsValid()) return;
	// A new authorized target starts in Approach only if combat won arbitration again.
	if (!bTreeRunning && !StartCombat())
	{
		PreparedTarget.Reset();
		return;
	}
	if (Controller->GetFocusActor() != PreparedTarget.Get()) Controller->SetFocus(PreparedTarget.Get());

	// Decision intervals depend on LOD. Use elapsed world time, not frame delta.
	const double Now = Controller->GetWorld()->GetTimeSeconds();
	const float Delta = FMath::Max(0.0, Now - LastTreeTick);
	LastTreeTick = Now;
	FStateTreeExecutionContext Context(*this, *CombatTree, TreeData);
	if (Context.Tick(Delta) != EStateTreeRunStatus::Running)
	{
		bTreeRunning = false;
		StopCombat();
	}
}

void UAction_Attack::Exit_Implementation(AAIController* Controller)
{
	StopCombat();
	if (OwningController && OwningController->GetWorld())
	{
		if (auto* TS = OwningController->GetWorld()->GetSubsystem<UTargetSelectionSubsystem>())
			TS->OnTargetInvalidated.RemoveDynamic(this, &UAction_Attack::OnTargetInvalidated);
	}
	PreparedTarget.Reset();
	OwningController = nullptr;
	Super::Exit_Implementation(Controller);
}

bool UAction_Attack::CanStrike() const
{
	const ACombatEnemy* Pawn = Fighter.Get();
	AActor* Target = PreparedTarget.Get();
	if (!Pawn || !Target || !OwningController) return false;
	const float Range = Pawn->GetMeleeReach() + Target->GetSimpleCollisionRadius();
	return Pawn->GetSquaredDistanceTo(Target) <= FMath::Square(Range) && OwningController->LineOfSightTo(Target);
}

bool UAction_Attack::LaunchAttack(AAIController* Controller)
{
	ACombatEnemy* Enemy = Fighter.Get();
	if (!Enemy || Enemy->IsAttacking() || Enemy->OnAttackCompleted.IsBound()) return false;

	Enemy->OnAttackCompleted.BindUObject(this, &UAction_Attack::HandleAttackCompleted);

	const bool bCharged = FMath::FRand() < FMath::Clamp(ChargedAttackChance, 0.f, 1.f);
	if (bCharged) Enemy->DoAIChargedAttack();
	else          Enemy->DoAIComboAttack();
	return true;
}

void UAction_Attack::HandleAttackCompleted()
{
	bAttackCallbackReceived = true;
}

void UAction_Attack::CancelStrike()
{
	if (ACombatEnemy* Enemy = Fighter.Get(); Enemy && Enemy->OnAttackCompleted.IsBoundToObject(this))
	{
		Enemy->OnAttackCompleted.Unbind();
		Enemy->CancelAIInteractionAttack();
	}
	bAttackCallbackReceived = false;
}

void UAction_Attack::BeginRepositioning(AAIController* Controller)
{
	APawn*  Pawn   = Controller ? Controller->GetPawn()        : nullptr;
	AActor* Target = PreparedTarget.Get();

	if (!IsValid(Pawn) || !IsValid(Target))
	{
		RepositionTarget = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
		return;
	}

	// Radial direction from target to pawn, flattened
	FVector RadialDir = (Pawn->GetActorLocation() - Target->GetActorLocation());
	RadialDir.Z = 0.0f;
	if (RadialDir.IsNearlyZero()) RadialDir = Pawn->GetActorForwardVector();
	RadialDir = RadialDir.GetSafeNormal();

	// Pick a random arc offset and side
	const float SideSign  = FMath::RandBool() ? 1.0f : -1.0f;
	const float ArcAngle  = FMath::RandRange(15.0f, FMath::Max(15.0f, StrafeArcHalfAngleDeg));
	const FVector Dir     = RadialDir.RotateAngleAxis(ArcAngle * SideSign, FVector::UpVector).GetSafeNormal();
	const float   Radius  = FMath::RandRange(
		FMath::Min(StrafeRadiusMin, StrafeRadiusMax),
		FMath::Max(StrafeRadiusMin, StrafeRadiusMax));

	RepositionTarget = Target->GetActorLocation() + Dir * Radius;

	const EPathFollowingRequestResult::Type Result = Controller->MoveToLocation(
		RepositionTarget, StrafeAcceptanceRadius,
		/*bStopOnOverlap*/true, /*bUsePathfinding*/true,
		/*bProjectDestToNavigation*/true, /*bCanStrafe*/true);

	if (Result == EPathFollowingRequestResult::Failed)
	{
		AINPC_LOG_WARNING("Action_Attack: MoveToLocation failed — will timeout");
	}
	else
	{
		AINPC_LOG(Log, "Action_Attack: Repositioning to (%.0f, %.0f, %.0f)",
			RepositionTarget.X, RepositionTarget.Y, RepositionTarget.Z);
	}
}

// ============================================================
// HasReachedReposition
// ============================================================

bool UAction_Attack::HasReachedReposition(AAIController* Controller) const
{
	const APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
	if (!IsValid(Pawn)) return true;

	if (FVector::DistSquared2D(Pawn->GetActorLocation(), RepositionTarget) <= FMath::Square(StrafeAcceptanceRadius))
		return true;

	if (Controller->GetMoveStatus() == EPathFollowingStatus::Idle)
		return true;

	return false;
}

void UAction_Attack::OnTargetInvalidated(AAIController* Controller, AActor* OldTarget)
{
	if (Controller && Controller == OwningController && PreparedTarget.Get() == OldTarget)
	{
		StopCombat();
		PreparedTarget.Reset();
	}
}
