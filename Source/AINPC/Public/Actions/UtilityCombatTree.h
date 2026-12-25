#pragma once

#include "CoreMinimal.h"
#include "StateTreeSchema.h"
#include "StateTreeTaskBase.h"
#include "UtilityCombatTree.generated.h"

/** No context data — tasks read everything through the owning UAction_Attack. */
UCLASS()
class AINPC_API UUtilityCombatSchema : public UStateTreeSchema
{
	GENERATED_BODY()

public:
	virtual bool IsStructAllowed(const UScriptStruct* Type) const override;
};

/** Shared per-task state. Tasks are friends of UAction_Attack. */
USTRUCT()
struct AINPC_API FCombatTaskData
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	float Elapsed = 0.0f;
};

/** Approach: move pawn toward PreparedTarget until in StrikeRange with LoS. */
USTRUCT(meta = (DisplayName = "Combat Approach"))
struct AINPC_API FCombatApproachTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FCombatTaskData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }

	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context,
		const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context,
		const FStateTreeTransitionResult& Transition) const override;
};

/** Strike: launches the attack and awaits OnAttackCompleted (or AttackTimeout). */
USTRUCT(meta = (DisplayName = "Combat Strike"))
struct AINPC_API FCombatStrikeTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FCombatTaskData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }

	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context,
		const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context,
		const FStateTreeTransitionResult& Transition) const override;
};

/** Reposition: strafe/fallback around the target, complete on arrival or timeout. */
USTRUCT(meta = (DisplayName = "Combat Reposition"))
struct AINPC_API FCombatRepositionTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
	using FInstanceDataType = FCombatTaskData;
	virtual const UStruct* GetInstanceDataType() const override { return FInstanceDataType::StaticStruct(); }

	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context,
		const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context,
		const FStateTreeTransitionResult& Transition) const override;
};
