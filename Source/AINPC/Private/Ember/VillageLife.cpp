#include "Ember/VillageLife.h"

namespace Village
{
const TCHAR* Faction(int32 Index)
{
	return Index == 0 ? TEXT("矿工会") : Index == 1 ? TEXT("商会") : TEXT("守夜人");
}

int32 Vote(const FPerson& P, const FTown& T, int32 Post)
{
	// Choose between shorter shifts, a full pantry and a reserve of fuel.
	int32 Weights[] = { P.Role == ERole::Miner ? 4 : 1, P.Role == ERole::Trader ? 4 : 1,
		P.Role == ERole::Guard || P.Role == ERole::Courier ? 4 : 1 };
	Weights[0] += FMath::RoundToInt(P.Fatigue * 6) + (T.Ore >= 5 ? 2 : 0);
	Weights[1] += FMath::RoundToInt(P.Hunger * 5) + (T.Meals <= 2 ? 5 : 0);
	Weights[2] += (T.Heat < 42 ? 5 : 0) + (T.Fuel <= 1 ? 2 : 0);
	Weights[Post % 3] += 1;
	if (T.Heat >= 55 && T.Meals >= 4) ++Weights[T.Leader];
	int32 Best = T.Leader;
	for (int32 I=0; I<3; ++I) if (Weights[I] > Weights[Best]) Best = I;
	return Best;
}

bool CanComplete(const FPerson& P, const FTown& T, ETask Job)
{
	switch (Job)
	{
	case ETask::Mine: return !(P.Ore || P.Fuel || P.Grain || T.Ore >= 6);
	case ETask::Sell: return P.Ore > 0 && T.Ore < 6;
	case ETask::Smelt: return T.Ore > 0 && T.Fuel < 4;
	case ETask::Collect: return T.Fuel > 0 && !P.Ore && !P.Fuel && !P.Grain;
	case ETask::Tend: return P.Fuel > 0 && T.Heat < 100.f;
	case ETask::Harvest: return !(P.Ore || P.Fuel || P.Grain || T.Meals > 9);
	case ETask::Cook: return P.Grain > 0 && T.Meals <= 9;
	case ETask::Eat: return T.Meals > 0;
	case ETask::Inspect: case ETask::Patrol: return true;
	default: return false;
	}
}

// A job is a proposal until arrival. Another worker may have taken the last sack.
bool Complete(FPerson& P, FTown& T, ETask Job)
{
	if (!CanComplete(P,T,Job)) return false;
	switch (Job)
	{
	case ETask::Mine:
		++P.Ore; ++T.Mined;
		break;
	case ETask::Sell:
		--P.Ore; ++T.Ore; ++T.Sold;
		break;
	case ETask::Smelt:
		--T.Ore; ++T.Fuel; ++T.Forged;
		break;
	case ETask::Collect:
		--T.Fuel; ++P.Fuel;
		break;
	case ETask::Tend:
		--P.Fuel; ++T.Burned;
		T.Heat = FMath::Min(T.Heat + 32.f, 100.f);
		break;
	case ETask::Harvest:
		++P.Grain; ++T.Harvested;
		break;
	case ETask::Cook:
		--P.Grain; ++T.Cooked; T.Meals += 3;
		break;
	case ETask::Eat:
		--T.Meals; ++T.Eaten;
		break;
	case ETask::Inspect: case ETask::Patrol: break;
	default: return false;
	}
	++P.Work;
	return true;
}
}
