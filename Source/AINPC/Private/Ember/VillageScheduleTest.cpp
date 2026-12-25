#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/AutomationCommon.h"
#include "Misc/AutomationTest.h"
#include "Components/UtilityAIComponent.h"
#include "Components/GoalComponent.h"
#include "Subsystems/TimeManager.h"
#include "Social/SocialGameplayTags.h"
#include "Ember/EmberDuty.h"
#include "Actions/Action_SmartObject.h"
#include "Ember/EmberwatchSubsystem.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "AIController.h"
#include "Controller/UtilityAIController.h"
#include "UtilityAI/UNPCMentalState.h"
#include "Engine/DataTable.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGoalScheduleAtTest, "AINPC.Goal.ScheduleAt",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FGoalScheduleAtTest::RunTest(const FString&)
{
	auto MakeTask = [](float Start, FGameplayTag Directive, FGameplayTag Activity)
	{
		FScheduleTask T;
		T.StartTime = Start;
		T.TaskTag = Directive;
		T.ActivityTag = Activity;
		return T;
	};
	using namespace AINPCTags;
	TArray<FScheduleTask> Tasks{
		MakeTask(22.f, Directive_Rest, Interaction_Rest),
		MakeTask(8.f, Directive_Work, Interaction_Work),
		MakeTask(12.f, Directive_Survival, Interaction_Eat),
		MakeTask(13.5f, Directive_Work, Interaction_Work),
		MakeTask(18.f, Directive_Social, Interaction_Social),
		MakeTask(14.f, FGameplayTag(), Interaction_Eat),
		MakeTask(24.f, Directive_Work, Interaction_Work),
		MakeTask(-1.f, Directive_Work, Interaction_Work),
		MakeTask(18.f, Directive_Rest, Interaction_Rest)
	};
	auto At = [&Tasks](float Hour){return UGoalComponent::ScheduleAt(Tasks,Hour);};
	TestTrue(TEXT("Prior evening continues until breakfast"), At(0.f)==&Tasks[0] && At(7.99f)==&Tasks[0]);
	TestTrue(TEXT("Work on the boundary"), At(8.f)==&Tasks[1]);
	TestTrue(TEXT("Lunch includes fractional times"), At(12.f)==&Tasks[2] && At(13.49f)==&Tasks[2]);
	TestTrue(TEXT("No false afternoon change"), At(13.5f)==&Tasks[3] && At(15.f)==&Tasks[3]);
	TestTrue(TEXT("First duplicate wins"), At(18.f)==&Tasks[4]);
	TestTrue(TEXT("Wrap midnight"), At(24.f)==&Tasks[0] && At(32.f)==&Tasks[1]);
	Tasks.Add(MakeTask(0.f,Directive_Work,Interaction_Work));
	TestTrue(TEXT("Explicit midnight overrides previous night"), At(0.f)==&Tasks.Last());
	Tasks.Reset();
	TestNull(TEXT("Empty schedule"),At(12.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageScheduleTest, "AINPC.Village.Schedule", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FVillageScheduleTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("VillageScheduleQA")) || !FParse::Param(FCommandLine::Get(), TEXT("EmberwatchQA")))
	{
		AddInfo(TEXT("Run separately with -VillageScheduleQA -EmberwatchQA"));
		return true;
	}

	UWorld* W = nullptr;
	for (const auto& C : GEngine->GetWorldContexts())
	{
		if (C.WorldType == EWorldType::Game) W = C.World();
	}
	if (!W) return false;

	auto* S = W->GetSubsystem<UEmberwatchSubsystem>();
	if (!S) return false;

	auto* Clock = W->GetGameInstance()->GetSubsystem<UTimeManager>();
	if (!Clock || !TestEqual(TEXT("Full village"),S->People.Num(),8)) return false;
	AUtilityAIController* Merchant = nullptr;
	for (const auto& R : S->People)
	{
		APawn* P = R.Pawn.Get();
		auto* AI = P ? Cast<AUtilityAIController>(P->GetController()) : nullptr;
		auto* Goal = AI ? AI->FindComponentByClass<UGoalComponent>() : nullptr;
		auto* Util = AI ? AI->FindComponentByClass<UUtilityAIComponent>() : nullptr;
		if (!TestTrue(TEXT("Resident components"),AI && AI->MentalState && Goal && Util)) return false;
		TestEqual(TEXT("Goal and roster agree"), Goal->ProfessionID, Util->CurrentProfessionID);
		if (!Goal->ProfessionID.IsNone())
		{
			TestTrue(TEXT("Authored daily tasks loaded"), !Goal->ProfessionConfig.Schedule.IsEmpty());
			for (const auto& Task : Goal->ProfessionConfig.Schedule)
			{
				TestTrue(TEXT("Exact boundary selects authored activity"),
					UGoalComponent::ScheduleAt(Goal->ProfessionConfig.Schedule,Task.StartTime)==&Task);
			}
		}
		FString Tasks;
		for (const auto& Task : Goal->ProfessionConfig.Schedule)
			Tasks += FString::Printf(TEXT(" %.2f=%s/%s"),Task.StartTime,*Task.TaskTag.ToString(),*Task.ActivityTag.ToString());
		UE_LOG(LogTemp,Display,TEXT("ScheduleQA role=%d goal=%s utility=%s%s"), int32(R.Person.Role),*Goal->ProfessionID.ToString(),*Util->CurrentProfessionID.ToString(),*Tasks);
		if (!Merchant && R.Person.Role==Village::ERole::Trader) Merchant=AI;
	}
	if (!Merchant) return false;
	auto* Goal = Merchant->GoalComp;
	auto* Util = Merchant->UtilityComp;
	auto* MS = Merchant->MentalState;
	Util->StopCurrentAction();
	MS->Hunger = MS->Fatigue = MS->Loneliness = MS->Boredom = .25f;
	MS->CurrentEmotion = Merchant->CurrentEmotion = EEmotionState::Neutral;
	S->Town.Meals=2;
	S->Town.Ore=1;
	S->Town.Fuel=2;
	S->Town.Heat=65.f;
	const int32 Day = Clock->GetCurrentDay();
	const float PrevScale = Clock->RealSecondsPerGameHour;
	TestEqual(TEXT("48 minute village day"), PrevScale, 120.f);
	Clock->ResumeClock(Day,8.f);
	Clock->AdvanceTime(48.f * 60.f);
	TestTrue(TEXT("48 minutes returns to the same hour next day"), Clock->GetCurrentDay()==Day+1 && FMath::IsNearlyEqual(Clock->GetCurrentHour(),8.f));
	Clock->ResumeClock(Day,23.5f);
	Clock->AdvanceTime(PrevScale*49.f);
	TestTrue(TEXT("Multiple days wrap correctly"), Clock->GetCurrentDay()==Day+3 && FMath::IsNearlyEqual(Clock->GetCurrentHour(),.5f));
	const FGameplayTag Trade = FGameplayTag::RequestGameplayTag(TEXT("Interaction.Work.Trade"));
	auto Expected = [Trade](float H) -> FGameplayTag {
		if (H==8 || H==13) return Trade;
		if (H==12) return AINPCTags::Interaction_Eat;
		if (H==18) return AINPCTags::Interaction_Social;
		return AINPCTags::Interaction_Rest;
	};
	float Lunch = 0, OrdinaryMeal = 0;
	for (const float H : {8.f,12.f,13.f,18.f,22.f,0.f})
	{
		Clock->ResumeClock(Day,H);
		Goal->CheckSchedule();
		Goal->UpdateArbitration();
		TestTrue(TEXT("Merchant clock and live table agree"),Goal->GetScheduledActivity()==Expected(H));
		FString Line;
		for (UUtilityActionBase* Act : Util->AvailableActions)
		{
			if (!Act || !Act->ActivityTag.IsValid()) continue;
			const float Score = Act->CalculateScore(MS,Merchant,false);
			// Idle also has the Rest activity, but it does not use a bed.
			const auto* StationAction = Cast<UAction_SmartObject>(Act);
			if (StationAction && ((H == 12 && StationAction->SmartObjectTag == AINPCTags::Interaction_Eat) ||
				(H == 22 && StationAction->SmartObjectTag == AINPCTags::Interaction_Rest)))
			{
				MS->Hunger = MS->Fatigue = .1f;
				TestEqual(TEXT("Satisfied residents skip repeat meals and rest even on schedule"),
					Act->CalculateScore(MS, Merchant, false), 0.f);
				MS->Hunger = MS->Fatigue = .25f;
			}
			if (Act->ActivityTag==AINPCTags::Interaction_Eat)
			{
				if (H==8) OrdinaryMeal = Score;
				if (H==12) Lunch = Score;
			}
			Line += FString::Printf(TEXT(" %s=%.2f"), *Act->ActionName,Score);
		}
		UE_LOG(LogTemp,Display,TEXT("ScheduleQA hour=%.0f %s %s%s"),H,*Goal->GetScheduledActivity().ToString(),*Goal->GetCurrentDirective().ToString(),*Line);
	}
	TestTrue(TEXT("A real lunch bonus"),Lunch>OrdinaryMeal);
	Clock->ResumeClock(Day,7.f);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Clock, W, T0=W->GetTimeSeconds(), PrevScale]() {
		const float Seconds = W->GetTimeSeconds() - T0;
		if (Seconds < 1.f) return false;
		const float Advanced = Clock->GetCurrentHour()-7.f;
		UE_LOG(LogTemp,Display,TEXT("ScheduleClock seconds=%.3f secondsPerHour=%.3f advanced=%.4f"), Seconds,PrevScale,Advanced);
		TestTrue(TEXT("One clock advance per game tick"),FMath::IsNearlyEqual(Advanced, Seconds/PrevScale, .001f));
		return true;
	}));
	for (const float H : { 8.f, 12.f, 13.f, 18.f, 22.f, 0.f })
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(
			[S, Util, MS, Clock, Merchant, H, Day]() mutable -> bool
		{
			Util->StopCurrentAction();
			MS->Hunger = MS->Fatigue = MS->Loneliness = MS->Boredom = 0.25f;
			MS->CurrentEmotion = Merchant->CurrentEmotion = EEmotionState::Neutral;
			MS->Intention.Reset();
			MS->CurrentEmotionScore=1.f;
			Merchant->bExplicitMood=true;
			S->Town.Meals=2;
			S->Town.Ore=1;
			S->Town.Fuel=2;
			S->Town.Heat=65.f;
			Clock->RealSecondsPerGameHour=0.f;
			Clock->ResumeClock(Day, H);

			return true;
		}));
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(
			[this, Util, Goal, Expected, W, H, Start = -1.f]() mutable -> bool
		{
			if (Start < 0.f) Start = W->GetTimeSeconds();
			if (Util->CurrentAction)
			{
				const FGameplayTag Chosen = Util->CurrentAction->ActivityTag;
				const FGameplayTag Scheduled = Goal->GetScheduledActivity();
				UE_LOG(LogTemp, Display, TEXT("ScheduleLatent hour=%.0f scheduled=%s chosen=%s action=%s"),
					H,*Scheduled.ToString(),*Chosen.ToString(),*Util->CurrentAction->ActionName);
				TestTrue(*FString::Printf(TEXT("Actual merchant choice at %.0f"),H),Scheduled==Expected(H) && Chosen==Scheduled);
				return true;
			}
			if (W->GetTimeSeconds() - Start > 2.f)
			{
				AddError(FString::Printf(TEXT("No CurrentAction within 2 game seconds at hour=%.0f"), H));
				return true;
			}
			return false;
		}));
	}

	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Clock, PrevScale]() {
		Clock->RealSecondsPerGameHour=PrevScale;
		return true;
	}));
	return true;
}
#endif
