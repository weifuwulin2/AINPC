#if WITH_DEV_AUTOMATION_TESTS
#include "Ember/VillageLife.h"
#include "Misc/AutomationTest.h"

namespace Village
{
static constexpr auto Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageTradeTest,"AINPC.Village.Production",Flags)
bool FVillageTradeTest::RunTest(const FString&)
{
	FTown T;
	FPerson Miner{ERole::Miner}, Trader{ERole::Trader}, Guard{ERole::Guard};
	for (int32 I=0; I<12; ++I)
	{
		T.Heat = 50;
		TestTrue(TEXT("Mine once"), Complete(Miner,T,ETask::Mine));
		TestFalse(TEXT("Cannot fill a bag twice"), Complete(Miner,T,ETask::Mine));
		TestTrue(TEXT("Deposit once"), Complete(Miner,T,ETask::Sell));
		TestFalse(TEXT("Cannot deliver twice"), Complete(Miner,T,ETask::Sell));
		TestTrue(TEXT("Smelt ore"),Complete(Trader,T,ETask::Smelt));
		TestTrue(TEXT("Carry fuel"),Complete(Guard,T,ETask::Collect));
		TestTrue(TEXT("Deliver fuel"),Complete(Guard,T,ETask::Tend));
		TestEqual(TEXT("Ore accounted for"), T.Mined, Miner.Ore + T.Ore + T.Forged);
		TestEqual(TEXT("Fuel accounted for"), 1 + T.Forged, Guard.Fuel + T.Fuel + T.Burned);
	}
	TestTrue(TEXT("Production and burning"), T.Mined > 1 && T.Sold > 1 && T.Forged > 1 && T.Burned > 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageScarcityTest,"AINPC.Village.Scarcity",Flags)
bool FVillageScarcityTest::RunTest(const FString&)
{
	FTown T;
	FPerson Guard{ERole::Guard}, Runner{ERole::Courier}, Trader{ERole::Trader};
	T.Heat = 0;
	TestTrue(TEXT("Guard takes last sack"), Complete(Guard,T,ETask::Collect));
	TestFalse(TEXT("Simultaneous claim rejected"), Complete(Runner,T,ETask::Collect));
	TestFalse(TEXT("No free fuel"), Complete(Trader,T,ETask::Smelt));
	TestTrue(TEXT("Rekindle from cold"), Complete(Guard,T,ETask::Tend) && T.Heat == 32 && T.Fuel == 0);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageMealTest,"AINPC.Village.FoodAndCouncil",Flags)
bool FVillageMealTest::RunTest(const FString&)
{
	FTown T;
	FPerson Worker{ERole::Miner};
	T.Meals = 0;
	Worker.Hunger = .95f;
	TestTrue(TEXT("Cut wheat"),Complete(Worker,T,ETask::Harvest));
	TestFalse(TEXT("Hands full"),Complete(Worker,T,ETask::Collect));
	TestTrue(TEXT("Food accounting cannot change native hunger"),Complete(Worker,T,ETask::Cook) && Complete(Worker,T,ETask::Eat) && T.Meals == 2 && Worker.Hunger == .95f);
	T.Meals = 1;
	T.Fuel = 4;
	Worker.Hunger = .88f;
	TestEqual(TEXT("Empty pantry favours the guild"),Vote(Worker,T,1),1);
	Worker.Hunger = 0;
	T.Meals = 8;
	T.Heat = 5;
	T.Fuel = 0;
	TestEqual(TEXT("Cold favours the watch"),Vote(Worker,T,0),2);
	T.Heat = 85;
	Worker.Fatigue = .97f;
	TestEqual(TEXT("Overwork favours the miners"),Vote(Worker,T,0),0);
	return true;
}
}
#endif
