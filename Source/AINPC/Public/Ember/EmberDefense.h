#pragma once

#include "Actions/Action_Attack.h"
#include "Actions/Action_Flee.h"
#include "EmberDefense.generated.h"

UCLASS()
class UEmberDefense : public UAction_Attack
{
	GENERATED_BODY()
public:
	virtual float CalculateScore(UNPCMentalState* State, AAIController* AI, bool bDebug = false) override;
};

UCLASS()
class UEmberEscape : public UAction_Flee
{
	GENERATED_BODY()
public:
	virtual float CalculateScore(UNPCMentalState* State, AAIController* AI, bool bDebug = false) override;
	virtual void Enter_Implementation(AAIController* AI) override;
	virtual void Execute_Implementation(AAIController* AI) override;
};
