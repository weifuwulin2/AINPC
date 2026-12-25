#include "Ember/EmberwatchSubsystem.h"
#include "GameFramework/Pawn.h"

void UEmberwatchSubsystem::Council()
{
	int32 Votes[3] = {};
	int32 Total = 0;
	for (auto& R : People)
	{
		const auto* Pawn = R.Pawn.Get();
		if (!Pawn || Pawn->ActorHasTag("Dead") || Pawn->ActorHasTag("Status.Dead")) continue;
		R.Person.Voted = Village::Vote(R.Person,Town,R.Post);
		++Votes[R.Person.Voted];
		++Total;
	}
	if (Total == 0) return;
	Town.PriorLeader = Town.Leader;
	for (int32 I=0; I<3; ++I)
		if (Votes[I] > Votes[Town.Leader]) Town.Leader = I;
	++Town.Elections;
	const TCHAR* Policy = Town.Leader == 0 ? TEXT("优先运矿") : Town.Leader == 1 ? TEXT("优先备粮") : TEXT("提前补煤");
	Report(FString::Printf(TEXT("%s获 %d/%d 票，今日%s。"), Village::Faction(Town.Leader), Votes[Town.Leader], Total, Policy));
}

void UEmberwatchSubsystem::PlayerWork(APawn* Player, float Step, bool& Delivery)
{
	using namespace Village;
	const FVector At = Player->GetActorLocation();
	const bool Carrying = Visitor.Grain || Visitor.Fuel;
	const bool Wheat = !Carrying && FVector::Dist2D(At,Field) < 245;
	const FVector Station = Carrying ? Hearth : Wheat ? Field : Depot;
	const bool Near = FVector::Dist2D(At,Station) < 245 && FMath::Abs(At.Z-Station.Z) < 170;
	if (bLeavePickup)
	{
		if (!Carrying && Near) return;
		bLeavePickup = false;
	}
	CarryTime = Near ? CarryTime + Step : 0.f;
	const ETask Job = Visitor.Grain ? ETask::Cook : Visitor.Fuel ? ETask::Tend : Wheat ? ETask::Harvest : ETask::Collect;
	if (CarryTime < 1.25f || !Complete(Visitor,Town,Job)) return;
	if (Job == ETask::Harvest) CutWheat(At);
	CarryTime = 0.f;
	Delivery = Carrying;
	if (Delivery)
	{
		++DeliveryId;
		AidExpires = Elapsed + 50.f;
		bDeliveredFood = Job == ETask::Cook;
	}
	Report(Job == ETask::Cook ? TEXT("你为村民煮了三份粥。") : Job == ETask::Tend ? TEXT("你给炉子添了一袋煤。") :
		Wheat ? TEXT("你收了一捆麦子，送到炉边就能煮粥。") : TEXT("你拿了一袋煤，带去炉边吧。"));
}
