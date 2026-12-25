#include "Ember/EmberwatchSubsystem.h"
#include "Controller/UtilityAIController.h"
#include "VillageEmotion.h"
#include "Utilities/FactionHelpers.h"
#include "Characters/NarrativeCompanion.h"
#include "Components/UtilityAIComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/PersonalityComponent.h"
#include "Components/NPCDefinitionComponent.h"
#include "Components/EmotionDisplayComponent.h"
#include "Components/MemoryComponent.h"
#include "Components/FactionReputationComponent.h"
#include "Actions/Action_Patrol.h"
#include "Actions/Action_SmartObject.h"
#include "Actions/Action_Attack.h"
#include "Actions/Action_Flee.h"
#include "Actions/Action_TalkTo.h"
#include "Social/SocialGameplayTags.h"
#include "Subsystems/TimeManager.h"
#include "Subsystems/EventBusSubsystem.h"
#include "NavigationSystem.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/GameViewportClient.h"
#include "Engine/GameInstance.h"
#include "Widgets/SWidget.h"
#include "UtilityAI/UNPCMentalState.h"
#include "Subsystems/NarrativeSquadSubsystem.h"
#include "Ember/VillageArchive.h"

using namespace Village;

bool UEmberwatchSubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
	return Type == EWorldType::PIE || Type == EWorldType::Game;
}

TStatId UEmberwatchSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UEmberwatchSubsystem, STATGROUP_Tickables);
}

void UEmberwatchSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldBeginTearDown.RemoveAll(this);
	if (GetWorld() && IncidentSubscription.IsValid())
		if (auto* Bus = GetWorld()->GetSubsystem<UEventBusSubsystem>()) Bus->Unsubscribe(IncidentSubscription);
	if (Panel && Viewport.IsValid()) Viewport->RemoveViewportWidgetContent(Panel.ToSharedRef());
	Panel.Reset();
	Super::Deinitialize();
}

bool UEmberwatchSubsystem::HasShift(const APawn* Pawn) const
{
	return Pawn && People.ContainsByPredicate([Pawn](const FResident& R){ return R.Pawn.Get() == Pawn; });
}

void UEmberwatchSubsystem::Discover()
{
	People.RemoveAll([](const FResident& R) { return !R.Pawn.IsValid() || !R.Pawn->GetController(); });
	for (auto It = GetWorld()->GetControllerIterator(); It; ++It)
	{
		auto* AI = Cast<AUtilityAIController>(It->Get());
		APawn* Pawn = AI ? AI->GetPawn() : nullptr;
		if (!Pawn || HasShift(Pawn)) continue;
		auto* Def = Pawn->FindComponentByClass<UNPCDefinitionComponent>();
		const FName Job = Def ? Def->ProfessionID : NAME_None;
		FResident R;
		R.Pawn = Pawn;
		R.Name = Def ? Def->GetDisplayName() : FString();
		int32 Suffix;
		if (R.Name.FindChar('(', Suffix)) R.Name = R.Name.Left(Suffix).TrimEnd();
		if (R.Name.IsEmpty()) R.Name = TEXT("信使");
		if (Job == "Slave" || Job == "Miner") R.Person.Role = ERole::Miner;
		else if (Job == "Merchant") R.Person.Role = ERole::Trader;
		else if (Job == "Guard") R.Person.Role = ERole::Guard;
		else if (Job == "Leader") R.Person.Role = ERole::Steward;
		else if (Pawn->IsA<ANarrativeCompanion>()) R.Person.Role = ERole::Courier;
		else continue;
		const auto* Squad = GetWorld()->GetSubsystem<UNarrativeSquadSubsystem>();
		const FString Role = Squad ? Squad->GetMemberRole(Pawn).ToString() : TEXT("None");
		R.Id = Role != TEXT("None") && !Role.IsEmpty() ? Role : Pawn->GetName();
		R.NameKey = Def ? Def->GetNameID().ToString() : FString();
		AI->bEvaluateResidentNeeds = true;
		R.Post = People.Num();
		if (AI->MentalState)
		{
			R.Person.Hunger = AI->MentalState->Hunger;
			R.Person.Fatigue = AI->MentalState->Fatigue;
		}
		// The placed merchants and companion start on the far side of the level.
		// Assign their market spawn once, before work starts. All shifts use real travel.
		if (Elapsed < 1.f && (R.Person.Role == ERole::Trader || R.Person.Role == ERole::Courier))
		{
			const FVector Start = R.Person.Role == ERole::Trader ?
				Depot + FVector(-470, R.Post % 2 == 0 ? -330 : 370, 100) : Hearth + FVector(-560, -150, 100);
			Pawn->TeleportTo(Start, FRotator(0,180,0));
		}
		if (Elapsed < 1.f && R.Person.Role == ERole::Miner)
		{
			const int32 Index = FMath::Clamp(FCString::Atoi(*Role.Right(1)),1,3);
			Pawn->TeleportTo(Seam + FVector(-320, 340 * (Index-2), 100),FRotator::ZeroRotator);
		}
		TInlineComponentArray<UWidgetComponent*> Widgets(Pawn);
		for (auto* Widget : Widgets)
		{
			const FString Label = Widget->GetName() + GetNameSafe(Widget->GetWidgetClass());
			if (Label.Contains(TEXT("LifeBar")) || Label.Contains(TEXT("HealthBar"))) R.Health = Widget;
		}
		RestoreResident(R);
		if (Archive && AI->MentalState && !bReadOnly)
		{
			AI->MentalState->Hunger = R.Person.Hunger;
			AI->MentalState->Fatigue = R.Person.Fatigue;
		}
		R.LastPositionWorld = Pawn->GetActorLocation();
		InstallDuties(R);
		InstallDefense(R);
		UE_LOG(LogTemp, Log, TEXT("[Village] joined %s role=%d"), *R.Name, int32(R.Person.Role));
		People.Add(MoveTemp(R));
	}
}

void UEmberwatchSubsystem::Settle(FResident& R)
{
	APawn* Pawn = R.Pawn.Get();
	if (!Pawn) return;
	const bool Helped = R.bCarryingForPlayer && (R.Job == ETask::Cook || R.Job == ETask::Tend);
	if (Helped)
	{
		R.bCarryingForPlayer = false;
		R.LastAccount = R.Job == ETask::Cook ? TEXT("上回你递来的麦子，煮了三碗粥。") : TEXT("你托我带的煤，已经添进炉里了。");
		Report(R.Name + (R.Job == ETask::Cook ? TEXT("用你托付的麦子煮好了三份粥。") : TEXT("把你托付的煤添进了炉子。")));
		if (R.Job == ETask::Cook) return;
	}
	if (R.Job == ETask::Sell || R.Job == ETask::Smelt || R.Job == ETask::Tend)
	{
		for (auto& Other : People)
		{
			auto* Listener = Other.Pawn.Get();
			if (!Listener || Listener == Pawn || !Listener->GetController() || Listener->ActorHasTag("Dead")
				|| Listener->ActorHasTag("Status.Dead") || FVector::DistSquared(Pawn->GetActorLocation(), Listener->GetActorLocation()) > FMath::Square(550.)) continue;
			const bool Handoff = R.Job == ETask::Sell ? Other.Person.Role == ERole::Trader :
				R.Job == ETask::Smelt ? Other.Person.Role == ERole::Guard || Other.Person.Role == ERole::Courier : true;
			if (!Handoff) continue;
			FHitResult Block;
			FCollisionQueryParams Trace(SCENE_QUERY_STAT(VillageTrade),false,Pawn);
			Trace.AddIgnoredActor(Listener);
			if (GetWorld()->LineTraceSingleByChannel(Block, Pawn->GetPawnViewLocation(), Listener->GetPawnViewLocation(), ECC_Visibility, Trace)) continue;
			const FString Account = R.Name + (R.Job == ETask::Sell ? TEXT("送来了新矿石。") :
				R.Job == ETask::Smelt ? TEXT("给守夜人炼了煤。") : TEXT("刚刚给炉子添了火。"));
			Other.LastAccount = Account;

			if (auto* Memory = Listener->GetController()->FindComponentByClass<UMemoryComponent>())
			{
				FSemanticEvent Event;
				Event.Verb = AINPCTags::Event_Global;
				Event.Instigator = Pawn;
				Event.Target = Listener;
				Event.Content = Account;
				Event.Magnitude = 0.65f;
				Memory->CommitEvent(Event);
			}
		}
	}
	switch (R.Job)
	{
	case ETask::Cook: Report(R.Name + TEXT("煮好了三份麦粥。")); break;
	case ETask::Mine: if (Town.Mined == 1) Report(R.Name + TEXT("挖到了第一筐矿石。")); break;
	case ETask::Sell: if (Town.Sold == 1 || Town.Ore == 1) Report(R.Name + TEXT("把矿石送到了蓝棚。")); break;
	case ETask::Smelt: Report(R.Name + TEXT("炼出一袋煤。")); break;
	case ETask::Tend: if (!Helped) Report(R.Name + TEXT("为村里的炉子添了火。")); break;
	default: break;
	}
}

void UEmberwatchSubsystem::Company(FResident& R, float Step)
{
	auto* Pawn = R.Pawn.Get();
	auto* AI = Pawn ? Cast<AUtilityAIController>(Pawn->GetController()) : nullptr;
	if (!AI || !AI->MentalState) return;
	auto Awake = [](const FResident& Entry)
	{
		auto* P = Entry.Pawn.Get();
		if (!P || !P->GetController() || Entry.Danger.IsValid() ||
			P->ActorHasTag("Dead") || P->ActorHasTag("Status.Dead")) return false;
		auto* U = P->GetController()->FindComponentByClass<UUtilityAIComponent>();
		auto* A = U ? U->CurrentAction : nullptr;
		auto* Smart = Cast<UAction_SmartObject>(A);
		return (!A || (!A->IsA<UAction_Flee>() && !A->IsA<UAction_Attack>())) &&
			!(Smart && Smart->GetInteractionTarget() && Smart->SmartObjectTag == AINPCTags::Interaction_Rest);
	};
	APawn* Partner = nullptr;
	bool bTalking = false;
	if (Awake(R) && Village::SocialReach(Pawn) > 0.f)
	{
		for (const auto& Other : People)
		{
			APawn* O = Other.Pawn.Get();
			if (O == Pawn || !O || O->GetDistanceTo(Pawn) > 300.f || !Awake(Other)) continue;
			if (FactionHelpers::AreActorsHostile(Pawn,O) || !Village::CanSee(Pawn,O)) continue;
			auto* Neighbor = Cast<AUtilityAIController>(O->GetController());
			bTalking = (AI->bInConversation && AI->GetFocusActor() == O) ||
				(Neighbor && Neighbor->bInConversation && Neighbor->GetFocusActor() == Pawn);
			if (bTalking || O == R.CompanyPartner.Get()) { Partner = O; break; }
			if (!Partner) Partner = O;
		}
	}
	if (!Partner) { R.CompanyTime = 0.f; R.CompanyPartner = nullptr; return; }
	if (R.CompanyPartner.Get() != Partner) { R.CompanyPartner = Partner; R.CompanyTime = 0.f; }
	R.CompanyTime += Step;
	if (R.CompanyTime < 2.f) return;
	// Offset the native loneliness rate only during sustained, visible company.
	const float Amount = Step * (bTalking ? .045f : .009f);
	auto& Loneliness = AI->MentalState->Loneliness;
	Loneliness = FMath::Max(0.f, Loneliness - Amount);
}

void UEmberwatchSubsystem::Observe(FResident& R, APawn* Player, float Step, bool bDelivery)
{
	APawn* Pawn = R.Pawn.Get();
	auto* AI = Pawn->GetController();
	auto* Display = AI->FindComponentByClass<UEmotionDisplayComponent>();
	const auto* Utility = AI->FindComponentByClass<UUtilityAIComponent>();
	const auto* Action = Utility ? Cast<UAction_SmartObject>(Utility->CurrentAction) : nullptr;
	const bool Sleeping = Action && Action->GetInteractionTarget() && Action->SmartObjectTag == AINPCTags::Interaction_Rest;
	const bool Visible = !Sleeping && CanSee(Pawn, Player);
	if (R.Health.IsValid())
	{
		R.Health->SetVisibility(Utility && Utility->CurrentAction && Utility->CurrentAction->IsA<UAction_Attack>());
	}
	if (Display) Display->SetNameplateVisible(FVector::DistSquared(Player->GetActorLocation(), Pawn->GetActorLocation()) < FMath::Square(450.));
	if (!Visible)
	{
		R.OutOfSight += Step;
		if (R.OutOfSight > 5.f) R.bWatching = false;
		return;
	}
	R.OutOfSight = 0.f;
	// Recognition is local to each observer. Only visible text shares the HUD delay.
	if (!bDelivery && R.bWatching) return;
	const bool Known = R.Person.Visits > 0;
	if (!R.bWatching) ++R.Person.Visits;
	R.bWatching = true;
	if (bDelivery)
	{
		if (DeliveryId && R.AidId == DeliveryId) return;
		R.AidId = DeliveryId;
		R.bDisavowed = false;
		R.bCanShare = true;
		R.AidSource.Reset();
	}
	if (bDelivery && R.Person.Trust < 10)
	{
		R.Person.Trust = FMath::Min(10, R.Person.Trust + 1);
		if (auto* Reputation = Pawn->FindComponentByClass<UFactionReputationComponent>())
			Reputation->ModifyReputation(Player, 5.f);
	}
	if (auto* Memory = AI->FindComponentByClass<UMemoryComponent>())
	{
		FSemanticEvent Event;
		Event.Verb = AINPCTags::Event_Global;
		Event.Instigator = Player;
		Event.Target = Pawn;
		Event.Magnitude = bDelivery ? 0.9f : 0.45f;
		Event.Content = bDelivery ? TEXT("我亲眼看见旅人为村庄送来了补给。") : TEXT("我值班时见到了旅人。");
		Memory->CommitEvent(Event);
	}
	if (!bDelivery && !Known) return;
	const float Reach = Village::SocialReach(Pawn);
	if (Reach <= 0.f) return;
	const auto* Traits = AI->FindComponentByClass<UPersonalityComponent>();
	const float Social = Traits ? Traits->GetTraitValue(EOCEANTrait::Extraversion) : .5f;
	if (!bDelivery && FVector::Dist2D(Pawn->GetActorLocation(),Player->GetActorLocation()) > (350.f + Social * 650.f) * Reach) return;
	if (SpeechDelay <= 0 && !R.Danger.IsValid())
	{
		FString Line = bDelivery ? TEXT("我看见你来帮忙了。谢谢你。") :
			Known && !R.LastAccount.IsEmpty() ? R.LastAccount : Advice(R.Person.Role,Town.bRation,Town.Heat,Town.Meals,Known,R.Person.Trust);
		if (!bDelivery && KnowsAid(R) && !R.AidSource.IsEmpty())
		{
			Line = R.AidSource + (bDeliveredFood ? TEXT("说你给大家煮了粥。多谢。") : TEXT("说你来添过煤。今晚能暖和些了。"));
		}
		else if (!bDelivery && Known && R.LastDiscussion < Town.Elections && R.Person.Voted >= 0)
		{
			R.LastDiscussion = Town.Elections;
			Line = R.Person.Voted == Town.Leader ?
				FString::Printf(TEXT("我投了%s一票。%s"),Faction(Town.Leader),Town.Leader == 1 ? TEXT("粮仓得有余粮。") :
					Town.Leader == 2 ? TEXT("夜里得多留几袋煤。") : TEXT("下矿的人也得歇脚。")) :
				FString::Printf(TEXT("我支持%s。可今天是%s当值。"),Faction(R.Person.Voted),Faction(Town.Leader));
		}
		LastSpeech = R.Name + TEXT("   ") + Line;
		SpeechDelay = 3.f;
	}
}

void UEmberwatchSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	UWorld* World = GetWorld();
	if (bSkip || !World || !World->HasBegunPlay() || World->GetNetMode() != NM_Standalone || World->IsPaused()) return;
	if (!bStarted)
	{
		bSkip = !FParse::Param(FCommandLine::Get(), TEXT("Emberwatch")) || UGameplayStatics::GetCurrentLevelName(World, true) != TEXT("Lvl_ThirdPerson");
		if (bSkip) return;
		bStarted = true;
		FWorldDelegates::OnWorldBeginTearDown.AddWeakLambda(this,[this](UWorld* Closing)
		{
			if (Closing == GetWorld() && bDirty) Checkpoint();
		});
		Restore();
		SetUpScene();
		AddStations();
		if (auto* Bus = World->GetSubsystem<UEventBusSubsystem>())
		{
			FOnEventReceived Callback;
			Callback.BindUFunction(this,GET_FUNCTION_NAME_CHECKED(UEmberwatchSubsystem,OnResidentHit));
			IncidentSubscription = Bus->Subscribe(this,{},EEventPriority::Deferred,Callback);
		}
	}
	Elapsed += DeltaTime;
	Wait += DeltaTime;
	if (Wait < 0.2f) return;
	const float Step = Wait;
	Wait = 0.f;
	Scan -= Step;
	if (Scan <= 0.f) { Discover(); Scan = 2.f; }
	auto* Time = World->GetGameInstance()->GetSubsystem<UTimeManager>();
	const float Hour = Time ? Time->GetCurrentHour() : 12.f;
	const int32 Day = Time ? Time->GetCurrentDay() : 0;
	if (LastDay < 0) LastDay = Day;
	if (Day > LastDay && Hour >= 6.f && People.Num()) { Council(); LastDay = Day; }
	MoveSun(Hour);
	GrowWheat();
	const bool Night = Hour < 6 || Hour >= 18;
	// Preserve the village's original fuel demand per game hour (8.5 at night, 4.8 by day).
	const float Hours = Time && Time->RealSecondsPerGameHour > 0.f ? Step / Time->RealSecondsPerGameHour : 0.f;
	Town.Heat = FMath::Max(0.f, Town.Heat - Hours * (Night ? 8.5f : 4.8f));
	SpeechDelay -= Step;
	APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0);
	bool Delivery = false;
	if (Player)
	{
		PlayerWork(Player,Step,Delivery);
		UpdateCargo(Player, Visitor, PlayerCargo, PlayerAppearance);
	}
	for (auto& R : People)
	{
		APawn* Pawn = R.Pawn.Get();
		if (!Pawn || !Pawn->GetController() || Pawn->ActorHasTag("Dead") || Pawn->ActorHasTag("Status.Dead")) continue;
		UpdateDanger(R,Step);
		Company(R,Step);
		Work(R);
		UpdateCargo(Pawn,R.Person,R.Cargo,R.Appearance);
		if (Player) Observe(R, Player, Step, Delivery);
	}
	if (DeliveryId && Elapsed < AidExpires) ShareNews();
	UpdateOffer(Player,Step);
	if (Night != bDark) { bDark = Night; Report(Night ? TEXT("夜幕降临，炉火耗煤更快了。") : TEXT("天亮了，夜班结束。")); }
	if (!bCold && Town.Heat < 30) { bCold = true; Report(TEXT("火势微弱，守夜人正在求援。")); }
	if (bCold && Town.Heat >= 50) { bCold = false; Report(TEXT("炉火重新旺了起来。")); }
	if (Town.bRation != (Town.Meals <= 1))
	{
		Town.bRation = Town.Meals <= 1;
		Report(Town.bRation ? TEXT("粮食告急，村民转去收麦。") : TEXT("新粥出锅，口粮危机缓解。"));
	}
	UpdatePanel(Player, Night);
	SaveAge += Step;
	bDirty = true;
	if (SaveAge >= 12.f || Delivery) Checkpoint();
}
