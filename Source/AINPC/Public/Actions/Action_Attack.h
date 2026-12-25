
#pragma once

#include "CoreMinimal.h"
#include "Base/UtilityActionBase.h"
#include "StateTreeInstanceData.h"
#include "Action_Attack.generated.h"

class ACombatEnemy;

class UStateTree;

/** Utility AI owns the lifetime. Each selected action runs its own StateTree instance. */
UCLASS()
class AINPC_API UAction_Attack : public UUtilityActionBase
{
	GENERATED_BODY()

public:
	UAction_Attack();

	// Capture an authorized target before selection. Never inherit a dialogue focus.
	bool PrepareTarget(AAIController* Controller);
	bool HasPreparedTarget() const { return PreparedTarget.IsValid(); }
	bool IsCombatRunning() const { return bTreeRunning; }
	FString GetCombatStates();

	UPROPERTY(EditDefaultsOnly, Category="Combat")
	TSoftObjectPtr<UStateTree> CombatTreeAsset;

private:
	UPROPERTY(Transient)
	TObjectPtr<UStateTree> CombatTree;
	TWeakObjectPtr<AActor> PreparedTarget;

public:

	// -------------------------------------------------------
	// Combat Loop Configuration
	// -------------------------------------------------------

	/** Probability [0,1] of using charged attack instead of combo. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat",
		meta = (ClampMin = 0, ClampMax = 1))
	float ChargedAttackChance = 0.35f;

	/** Minimum radius around target when picking a strafe destination. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat",
		meta = (ClampMin = 0, Units = "cm"))
	float StrafeRadiusMin = 200.0f;

	/** Maximum radius around target when picking a strafe destination. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat",
		meta = (ClampMin = 0, Units = "cm"))
	float StrafeRadiusMax = 350.0f;

	/** Half-angle of the arc used to randomise the strafe direction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat",
		meta = (ClampMin = 0, ClampMax = 180, Units = "deg"))
	float StrafeArcHalfAngleDeg = 60.0f;

	/** Arrival acceptance radius for the repositioning move. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat",
		meta = (ClampMin = 0, Units = "cm"))
	float StrafeAcceptanceRadius = 50.0f;

	/** Max time allowed for repositioning before giving up and attacking again. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat",
		meta = (ClampMin = 0, Units = "s"))
	float StrafeTimeout = 2.5f;

	/** Safety timeout: if the attack callback never fires, move on after this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat",
		meta = (ClampMin = 0, Units = "s"))
	float AttackTimeout = 5.0f;

	// -------------------------------------------------------
	// Lifecycle Overrides
	// -------------------------------------------------------
	virtual void Enter_Implementation(AAIController* Controller) override;
	virtual void Execute_Implementation(AAIController* Controller) override;
	virtual void Exit_Implementation(AAIController* Controller) override;

private:
	friend struct FCombatApproachTask;
	friend struct FCombatStrikeTask;
	friend struct FCombatRepositionTask;

	UPROPERTY(Transient)
	TObjectPtr<AAIController> OwningController;

	UPROPERTY(Transient)
	FStateTreeInstanceData TreeData;

	TWeakObjectPtr<ACombatEnemy> Fighter;

	// --- Runtime combat state ---
	bool bTreeRunning = false;
	bool bAttackCallbackReceived = false;
	double LastTreeTick = 0.0;
	FVector RepositionTarget = FVector::ZeroVector;

	// --- Helpers ---
	bool CanStrike() const;
	bool LaunchAttack(AAIController* Controller);
	void HandleAttackCompleted();
	void CancelStrike();
	bool StartCombat();
	void StopCombat();
	void BeginRepositioning(AAIController* Controller);
	bool HasReachedReposition(AAIController* Controller) const;

	/** Callback when TargetSelectionSubsystem reports the current target is invalid. */
	UFUNCTION()
	void OnTargetInvalidated(AAIController* Controller, AActor* OldTarget);
};
