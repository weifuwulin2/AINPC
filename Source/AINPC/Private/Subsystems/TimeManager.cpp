#include "Subsystems/TimeManager.h"
#include "Engine/World.h"

void UTimeManager::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	CurrentHour = StartHour;
	LastIntegerHour = FMath::FloorToInt(CurrentHour);
}

void UTimeManager::Deinitialize()
{
	Super::Deinitialize();
}

void UTimeManager::AdvanceTime(float DeltaSeconds)
{
	if (!FMath::IsFinite(RealSecondsPerGameHour) || RealSecondsPerGameHour <= 0.f ||
		!FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f) return;

	const double TotalHours = CurrentHour + double(DeltaSeconds) / RealSecondsPerGameHour;
	if (!FMath::IsFinite(TotalHours) || TotalHours < 0. || TotalHours / 24. >= double(MAX_int32) - CurrentDay + 1.) return;
	const int32 DaysAdvanced = FMath::FloorToInt(TotalHours / 24.);
	CurrentHour = FMath::Fmod(TotalHours, 24.);
	if (DaysAdvanced > 0)
	{
		CurrentDay += DaysAdvanced;
		LastIntegerHour = -1;
		OnDayChanged.Broadcast(CurrentDay);
		UE_LOG(LogTemp, Log, TEXT("[TimeManager] Day Changed: Day %d"), CurrentDay);
	}

	// Check for hour change
	int32 CurrentIntegerHour = FMath::FloorToInt(CurrentHour);
	if (CurrentIntegerHour != LastIntegerHour)
	{
		LastIntegerHour = CurrentIntegerHour;
		OnHourChanged.Broadcast((float)CurrentIntegerHour);
		
		// Optional: Log time change
		UE_LOG(LogTemp, Log, TEXT("[TimeManager] 🕰️ Hour Changed: %d:00"), CurrentIntegerHour);
	}
}
