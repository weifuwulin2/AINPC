#include "Actions/UtilityCombatTree.h"
#include "Actions/Action_Attack.h"
#include "AIController.h"
#include "Navigation/PathFollowingComponent.h"
#include "StateTreeExecutionContext.h"

bool UUtilityCombatSchema::IsStructAllowed(const UScriptStruct* Type) const
{
	return Type == FCombatApproachTask::StaticStruct() || Type == FCombatStrikeTask::StaticStruct()
		|| Type == FCombatRepositionTask::StaticStruct();
}

EStateTreeRunStatus FCombatApproachTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	UAction_Attack& Action = *CastChecked<UAction_Attack>(Context.GetOwner());
	auto& Data = Context.GetInstanceData(*this);
	Data.Elapsed = 0.0f;
	AAIController* AI = Action.OwningController;
	AActor* Target = Action.PreparedTarget.Get();
	if (!AI || !IsValid(Target)) return EStateTreeRunStatus::Failed;
	AI->SetFocus(Target);
	// Wait for a tick even at melee distance. A busy montage can reject Strike.
	if (!Action.CanStrike()) AI->MoveToActor(Target, 90.f, false, true, true);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FCombatApproachTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	UAction_Attack& Action = *CastChecked<UAction_Attack>(Context.GetOwner());
	auto& Data = Context.GetInstanceData(*this);
	Data.Elapsed += DeltaTime;
	AAIController* AI = Action.OwningController;
	AActor* Target = Action.PreparedTarget.Get();
	if (!AI || !IsValid(Target)) return EStateTreeRunStatus::Failed;
	if (Action.CanStrike()) return EStateTreeRunStatus::Succeeded;
	if (AI->GetMoveStatus() == EPathFollowingStatus::Idle && Data.Elapsed >= .6f)
	{
		AI->MoveToActor(Target, 90.f, false, true, true);
		Data.Elapsed = 0.0f;
	}
	return EStateTreeRunStatus::Running;
}

void FCombatApproachTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	UAction_Attack& Action = *CastChecked<UAction_Attack>(Context.GetOwner());
	if (AAIController* AI = Action.OwningController) AI->StopMovement();
}

EStateTreeRunStatus FCombatStrikeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	UAction_Attack& Action = *CastChecked<UAction_Attack>(Context.GetOwner());
	auto& Data = Context.GetInstanceData(*this);
	Data.Elapsed = 0.0f;
	AAIController* AI = Action.OwningController;
	if (!AI || !Action.PreparedTarget.IsValid() || !Action.CanStrike()) return EStateTreeRunStatus::Failed;
	Action.bAttackCallbackReceived = false;
	if (!Action.LaunchAttack(AI)) return EStateTreeRunStatus::Failed;
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FCombatStrikeTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	UAction_Attack& Action = *CastChecked<UAction_Attack>(Context.GetOwner());
	auto& Data = Context.GetInstanceData(*this);
	Data.Elapsed += DeltaTime;
	if (Action.bAttackCallbackReceived) return EStateTreeRunStatus::Succeeded;
	if (Action.AttackTimeout > 0.0f && Data.Elapsed >= Action.AttackTimeout) return EStateTreeRunStatus::Succeeded;
	return EStateTreeRunStatus::Running;
}

void FCombatStrikeTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	UAction_Attack& Action = *CastChecked<UAction_Attack>(Context.GetOwner());
	Action.CancelStrike();
}

EStateTreeRunStatus FCombatRepositionTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	UAction_Attack& Action = *CastChecked<UAction_Attack>(Context.GetOwner());
	auto& Data = Context.GetInstanceData(*this);
	Data.Elapsed = 0.0f;
	AAIController* AI = Action.OwningController;
	if (!AI || !Action.PreparedTarget.IsValid()) return EStateTreeRunStatus::Failed;
	Action.BeginRepositioning(AI);
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FCombatRepositionTask::Tick(FStateTreeExecutionContext& Context, float DeltaTime) const
{
	UAction_Attack& Action = *CastChecked<UAction_Attack>(Context.GetOwner());
	auto& Data = Context.GetInstanceData(*this);
	Data.Elapsed += DeltaTime;
	AAIController* AI = Action.OwningController;
	if (!AI) return EStateTreeRunStatus::Failed;
	if (Action.HasReachedReposition(AI)) return EStateTreeRunStatus::Succeeded;
	if (Action.StrafeTimeout > 0.0f && Data.Elapsed >= Action.StrafeTimeout) return EStateTreeRunStatus::Succeeded;
	return EStateTreeRunStatus::Running;
}

void FCombatRepositionTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult&) const
{
	UAction_Attack& Action = *CastChecked<UAction_Attack>(Context.GetOwner());
	if (AAIController* AI = Action.OwningController) AI->StopMovement();
}
