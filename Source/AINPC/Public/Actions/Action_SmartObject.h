#pragma once

#include "CoreMinimal.h"
#include "Base/UtilityActionBase.h"
#include "Action_SmartObject.generated.h"

UENUM(BlueprintType)
enum class ESmartInteractionPhase : uint8 { Inactive, Approaching, Interacting, Committed, Completed, Failed, Interrupted };

/**
 * Universal Action for interacting with Smart Objects based on Tags.
 * Handles Eating, Sleeping, Socializing, etc.
 */
UCLASS()
class AINPC_API UAction_SmartObject : public UUtilityActionBase
{
	GENERATED_BODY()
	
public:
	virtual float CalculateScore(UNPCMentalState* State, AAIController* Controller, bool bLogDebug = false) override;
	virtual void Enter_Implementation(AAIController* Controller) override;
	virtual void Execute_Implementation(AAIController* Controller) override;
	virtual void Exit_Implementation(AAIController* Controller) override;

	// ✅ ShouldExit removed - now handled by Transition System (Priority + CommitmentTime + ExitConditions)

	// 动画配置 / Animation Configuration
	// 可在 DataTable 中配置，或者在派生 Blueprint 中设置
	// Can be configured in DataTable or set in derived Blueprint
	
	// 交互动画 Montage (例如：吃饭、睡觉动画)
	// Interaction animation montage (e.g., eating, sleeping animation)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	UAnimMontage* InteractionMontage = nullptr;

	// 是否循环播放动画 / Whether to loop the animation
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Animation")
	bool bLoopAnimation = true;

	// NOTE: ActionDuration is inherited from UUtilityActionBase — do NOT redeclare here

	// Read-only observation for systems that consume completed physical interactions.
	AActor* GetInteractionTarget() const { return IsInteracting() ? TargetSmartObject : nullptr; }
	int32 GetInteractionSlot() const { return IsInteracting() ? ReservedSlotIndex : INDEX_NONE; }


	ESmartInteractionPhase GetInteractionPhase() const { return Phase; }
	bool IsInteracting() const { return Phase == ESmartInteractionPhase::Interacting || Phase == ESmartInteractionPhase::Committed; }
	bool IsFinished() const { return Phase == ESmartInteractionPhase::Completed || Phase == ESmartInteractionPhase::Failed; }
	AActor* GetReservedActor() const { return TargetSmartObject; }
	int32 GetReservedSlot() const { return ReservedSlotIndex; }
	bool IsAtReservedSlot(AAIController* Controller) const;
	bool HasResourceClaim() const { return bReservedResourceUnit && ReservedPawn.IsValid() && IsValid(TargetSmartObject); }

protected:
	float PathRetryAfter = 0.f;

private:
	friend class UEmberwatchSubsystem;
	// Resource policy is optional. A reservation holds stock, a commit spends it.
	TDelegate<bool()> CanEnterAction;
	TDelegate<bool()> CanReserveResource;
	TDelegate<bool(APawn*, UAction_SmartObject*)> CommitResource;
	bool bRequiresResource = false;
	bool bReservedResourceUnit = false;
	bool bResourceReady = false;
	void MarkCommitted()
	{
		if (Phase != ESmartInteractionPhase::Interacting) return;
		Phase = ESmartInteractionPhase::Committed;
		bReservedResourceUnit = false;
	}

	ESmartInteractionPhase Phase = ESmartInteractionPhase::Inactive;
	TWeakObjectPtr<APawn> ReservedPawn;
	uint32 TimerEpoch = 0;
	bool BeginReservation(AAIController* Controller);
	bool TryBeginInteraction(AAIController* Controller);
	bool OwnsReservation(AAIController* Controller) const;
	void FinishInteraction(AAIController* Controller, bool bSuccess);
	void ReleaseInteraction(AAIController* Controller);
	UPROPERTY(Transient)
	AActor* TargetSmartObject = nullptr;

	// ✅ Move To Retry Throttling
	FVector LastMoveLocation = FVector::ZeroVector;
	float LastMoveRetryTime = 0.0f;
	int32 MoveRetryCount = 0;

	// ✅ NEW: Slot-based reservation
	int32 ReservedSlotIndex = -1;

	// ✅ 恢复定时器 / Recovery Timer
	FTimerHandle RecoveryTimerHandle;

	// Helper to setup recovery timer (1 second interval)
	void SetupRecoveryTimer(AAIController* Controller);
	
	// Helper to restore stats based on the tag (called by timer)
	void RestoreStats(AAIController* Controller);
};
