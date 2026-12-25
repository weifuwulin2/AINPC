#pragma once
#include "CoreMinimal.h"

class APawn;
namespace Village
{
	enum class ERole : uint8 { Miner, Trader, Guard, Steward, Courier };
	enum class ETask : uint8 { Mine, Sell, Smelt, Collect, Tend, Patrol, Inspect, Rest, Harvest, Cook, Eat };
	struct FPerson
	{
		ERole Role = ERole::Miner;
		int32 Ore = 0;
		int32 Fuel = 0;
		int32 Work = 0;
		int32 Visits = 0;
		int32 Trust = 0;
		float Hunger = 0.f;
		float Fatigue = 0.f;
		int32 Grain = 0;
		int32 Voted = -1;
	};
	struct FTown
	{
		int32 Ore = 0;
		int32 Fuel = 1;
		float Heat = 65.f;
		int32 Mined = 0;
		int32 Sold = 0;
		int32 Forged = 0;
		int32 Burned = 0;
		int32 Meals = 4;
		int32 Cooked = 0;
		int32 Eaten = 0;
		int32 Harvested = 0;
		int32 Leader = 0;
		int32 PriorLeader = 0;
		int32 Elections = 0;
		bool bRation = false;
	};
	int32 Vote(const FPerson& P, const FTown& T, int32 Post);
	const TCHAR* Faction(int32 Index);
	FString Advice(ERole Role, bool bRation, float Heat, int32 Meals, bool bKnown, int32 Trust);
	bool CanComplete(const FPerson& P, const FTown& T, ETask Job);
	bool Complete(FPerson& P, FTown& T, ETask Job);
	bool CanSee(APawn* Observer, APawn* Visitor);
	void BuildMarker(bool bHearth, bool bMine, TFunctionRef<void(const TCHAR*, FVector, FVector, FRotator)> Piece);
}
