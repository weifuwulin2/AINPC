// Copyright Epic Games, Inc. All Rights Reserved.

#include "AINPCGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "Subsystems/TimeManager.h"

AAINPCGameMode::AAINPCGameMode()
{
	// Enable ticking
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

void AAINPCGameMode::Tick(float DeltaSeconds)
{
	UGameInstance* GI = GetGameInstance();
	UTimeManager* Clock = GI ? GI->GetSubsystem<UTimeManager>() : nullptr;
	const float BeforeHour = Clock ? Clock->GetCurrentHour() : 0.f;
	const int32 BeforeDay = Clock ? Clock->GetCurrentDay() : 0;

	// ReceiveTick in the original game-mode Blueprint may already advance the clock.
	Super::Tick(DeltaSeconds);
	if (IsValid(Clock) && Clock->GetCurrentDay() == BeforeDay && Clock->GetCurrentHour() == BeforeHour)
		Clock->AdvanceTime(DeltaSeconds);
}
