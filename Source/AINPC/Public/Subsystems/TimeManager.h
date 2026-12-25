#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TimeManager.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnHourChanged, float, NewHour);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnDayChanged, int32, NewDay);

/**
 * Manages the in-game Day/Night cycle and broadcasts time events.
 */
UCLASS()
class AINPC_API UTimeManager : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	// --- Configuration ---

	// How many real-world seconds equal one game hour?
	// Default: 120s = 1 hour (48 minutes = 1 day) — 30x speed
	// Kept as float for reflected Blueprint/editor compatibility; runtime math uses double.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Time")
	float RealSecondsPerGameHour = 120.0f;

	// Starting hour of the day
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Time")
	float StartHour = 8.0f;

	UPROPERTY(BlueprintAssignable, Category = "Time")
	FOnHourChanged OnHourChanged;

	UPROPERTY(BlueprintAssignable, Category = "Time")
	FOnDayChanged OnDayChanged;

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "Time")
	float GetCurrentHour() const { return FMath::Min(float(CurrentHour), 23.999998f); }

	UFUNCTION(BlueprintPure, Category = "Time")
	float GetTimeOfDay01() const { return GetCurrentHour() / 24.0f; }

	UFUNCTION(BlueprintPure, Category = "Time")
	int32 GetCurrentDay() const { return CurrentDay; }

	// Advance time manually (called by GameMode or Level Blueprint usually, or Self-Ticked)
	UFUNCTION(BlueprintCallable, Category = "Time")
	void AdvanceTime(float DeltaSeconds);

	// Resume without replaying the hours already simulated.
	void ResumeClock(int32 Day, float Hour)
	{
		CurrentDay = Day;
		CurrentHour = Hour;
		LastIntegerHour = FMath::FloorToInt(Hour);
	}

protected:
	UPROPERTY(VisibleAnywhere, Category = "Time")
	double CurrentHour = 0.0;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Time")
	int32 CurrentDay = 0;

	// Helper to detect hour change
	int32 LastIntegerHour = -1;
};
