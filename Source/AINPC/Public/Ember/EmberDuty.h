#pragma once

#include "CoreMinimal.h"
#include "Actions/Action_SmartObject.h"
#include "Ember/VillageLife.h"
#include "EmberDuty.generated.h"

// Extra jobs participate in the same decision, reservation, movement, animation
// and exit path as authored smart-object actions.
UCLASS()
class UEmberDuty : public UAction_SmartObject
{
	GENERATED_BODY()
public:
	Village::ETask Job = Village::ETask::Rest;
	float BackoffUntil = 0.f;
	virtual float CalculateScore(UNPCMentalState* State, AAIController* Controller, bool bDebug = false) override;
};

// A resident can volunteer to take a load. The normal cooking/fire actions
// still have to reserve a station and complete work before it is consumed.
UCLASS()
class UEmberRelay : public UUtilityActionBase
{
	GENERATED_BODY()
public:
	UPROPERTY(Transient)
	TObjectPtr<UAnimMontage> Lift;
	float Willingness(AAIController* AI) const { return ApplyEmotionMatrix(1.f,AI,false); }
	bool Available(float Now) const { return Now >= RetryAfter; }
	virtual float CalculateScore(UNPCMentalState* State, AAIController* AI, bool bDebug = false) override;
	virtual void Enter_Implementation(AAIController* AI) override;
	virtual void Execute_Implementation(AAIController* AI) override;
	virtual void Exit_Implementation(AAIController* AI) override;
private:
	float RetryAfter = 0.f;
	float LastMove = -10.f;
	bool bLifting = false;
};
