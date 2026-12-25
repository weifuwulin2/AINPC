#if WITH_DEV_AUTOMATION_TESTS
#include "Ember/EmberwatchSubsystem.h"
#include "Tests/AutomationCommon.h"
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Subsystems/TimeManager.h"
#include "GameFramework/Pawn.h"
#include "UnrealClient.h"
#include "Ember/VillageArchive.h"
#include "Components/BoxComponent.h"
#include "Components/FactionReputationComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Components/UtilityAIComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "Actions/Action_SmartObject.h"
#include "GameFramework/Character.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Social/SocialGameplayTags.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageLiveTest,"AINPC.Village.Shift",EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FVillageLiveTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(),TEXT("EmberwatchQA"))) { AddInfo(TEXT("Live shift requires -EmberwatchQA.")); return true; }
	UEmberwatchSubsystem* S = nullptr;
	for (const auto& C : GEngine->GetWorldContexts())
		if (C.WorldType == EWorldType::Game && C.World()) S = C.World()->GetSubsystem<UEmberwatchSubsystem>();
	if (!TestTrue(TEXT("Village running"),S && S->bStarted)) return false;
	if (FParse::Param(FCommandLine::Get(), TEXT("VillageResumeTest")))
	{
		TestTrue(TEXT("Another session resumed the previous shift"), S->Generation == 1 && S->Town.Sold > 0 && S->People.Num() == 8 && !S->bReadOnly);
		for (auto End : {TEXT("_A"),TEXT("_B")}) UGameplayStatics::DeleteGameInSlot(S->SavePrefix()+End,0);
		return true;
	}
	struct FPoseProbe
	{
		float Started = -1.f;
		FVector Hand, Head;
	};
	struct FMovement
	{
		TMap<TWeakObjectPtr<APawn>,FPoseProbe> Probes;
		double Peak[3] = {};
	};
	const auto* Clock = S->GetWorld()->GetGameInstance()->GetSubsystem<UTimeManager>();
	if (!TestNotNull(TEXT("Village clock"), Clock)) return false;
	const bool Soak = FParse::Param(FCommandLine::Get(),TEXT("VillageSoak"));
	const float Window = Soak ? 2.f * 24.f * Clock->RealSecondsPerGameHour : 675.f;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,S,Clock,Soak,Window,FirstDay=Clock->GetCurrentDay(),Start=S->Elapsed, Taken=false,
		DayOneMeals=-1, DayOneCooks=-1, Movement=FMovement(), Photos=0, ShotAt=-1.f, Pending=FString(), Camera=TWeakObjectPtr<ACameraActor>()]() mutable {
		// Sample component-space bones while the same reserved interaction is active.
		// Refresh the pose even in the isolated headless test world.
		for (const auto& R : S->People)
		{
			using namespace Village;
			const auto* C = Cast<ACharacter>(R.Pawn.Get());
			auto* Mesh = C ? C->GetMesh() : nullptr;
			if (!Mesh) continue;
			Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			const int I = R.Job == ETask::Mine ? 0 : R.Job == ETask::Harvest ? 1 : R.Job == ETask::Eat ? 2 : -1;
			if (I<0 || !R.Active.IsValid() || !R.Active->GetInteractionTarget() || R.Played < .15f ||
				!Mesh->GetAnimInstance() || !R.Active->InteractionMontage ||
				!Mesh->GetAnimInstance()->Montage_IsPlaying(R.Active->InteractionMontage) ||
				Mesh->GetBoneIndex(TEXT("hand_r")) == INDEX_NONE || Mesh->GetBoneIndex(TEXT("head")) == INDEX_NONE) continue;
			const FVector Hand = Mesh->GetSocketTransform(TEXT("hand_r"),RTS_Component).GetLocation();
			const FVector Head = Mesh->GetSocketTransform(TEXT("head"),RTS_Component).GetLocation();
			auto& Probe = Movement.Probes.FindOrAdd(R.Pawn);
			if (Probe.Started != R.Started) Probe = { R.Started, Hand, Head };
			else Movement.Peak[I] = FMath::Max(Movement.Peak[I],FMath::Max(FVector::Dist(Hand,Probe.Hand),FVector::Dist(Head,Probe.Head)));
		}
		if (!Pending.IsEmpty() && S->Elapsed > ShotAt)
		{
			FScreenshotRequest::RequestScreenshot(Pending,false,false);
			Pending.Reset();
		}
		if (FParse::Param(FCommandLine::Get(),TEXT("VillagePhotos")) && S->Elapsed-ShotAt > .5f)
		{
			auto* W = S->GetWorld();
			auto* PC = W->GetFirstPlayerController();
			if (Camera.IsValid())
			{
				PC->SetViewTarget(PC->GetPawn());
				Camera->Destroy();
				Camera.Reset();
			}
			for (const auto& R : S->People)
			{
				using namespace Village;
				const int Bit = R.Job == ETask::Mine ? 1 : R.Job == ETask::Harvest ? 2 :
					R.Job == ETask::Eat ? 4 : R.Job == ETask::Rest ? 8 : 0;
				auto* C = Cast<ACharacter>(R.Pawn.Get());
				if (!Bit || (Photos & Bit) || !C || !R.Active.IsValid() || R.Played < .35f) continue;
				const auto* Anim = C->GetMesh()->GetAnimInstance();
				auto* Clip = R.Active->InteractionMontage;
				if (!Anim || !Clip || !Anim->Montage_IsPlaying(Clip)) continue;
				const FVector Focus = C->GetActorLocation() + FVector(0,0,10);
				const FVector Eye = Focus + C->GetActorRightVector()*340 - C->GetActorForwardVector()*125 + FVector(0,0,105);
				auto* Cam = W->SpawnActor<ACameraActor>(Eye,(Focus-Eye).Rotation());
				if (!Cam) break;
				Cam->GetCameraComponent()->SetFieldOfView(72.f);
				PC->SetViewTarget(Cam);
				Camera = Cam;
				Photos |= Bit;
				ShotAt = S->Elapsed;
				const TCHAR* Label = Bit==1 ? TEXT("Mine") : Bit==2 ? TEXT("Harvest") : Bit==4 ? TEXT("Eat") : TEXT("Sleep");
				UE_LOG(LogTemp,Display,TEXT("Village photo %s %s at %.2f"),Label,*R.Name,Anim->Montage_GetPosition(Clip));
				Pending = FPaths::ProjectSavedDir() / (FString(TEXT("Village"))+Label+TEXT(".png"));
				break;
			}
		}
		if (!Taken && S->Elapsed - Start > 14.f && FParse::Param(FCommandLine::Get(),TEXT("EmberwatchScreenshot")))
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("VillageDay.png"),true,false);
			Taken = true;
		}
		if (Soak && DayOneMeals == INDEX_NONE && S->Elapsed - Start >= Window * .5f)
		{
			DayOneMeals = S->Town.Eaten;
			DayOneCooks = S->Town.Cooked;
		}
		if (S->Elapsed - Start < Window) return false;
		UE_LOG(LogTemp,Display,TEXT("Shift clock seconds=%.2f days=%d hour=%.3f"),S->Elapsed-Start,Clock->GetCurrentDay()-FirstDay,Clock->GetCurrentHour());
		if (Soak) TestEqual(TEXT("Two village days in real gameplay"), Clock->GetCurrentDay()-FirstDay, 2);
		UE_LOG(LogTemp,Display,TEXT("Village pose cm Mine=%.1f Harvest=%.1f Eat=%.1f"),Movement.Peak[0],Movement.Peak[1],Movement.Peak[2]);
		if (Soak)
			TestTrue(TEXT("Moving bones during work and meals"),Movement.Peak[0]>5. && Movement.Peak[1]>5. && Movement.Peak[2]>5.);
		auto& T = S->Town;
		UE_LOG(LogTemp,Display,TEXT("Native evidence Mine=%d Farm=%d Eat=%d Sleep=%d"),S->MinePlays,S->HarvestPlays,S->MealPlays,S->SleepPlays);
		TestTrue(TEXT("Actual mining and gathering animation progress"), S->MinePlays > 0 && S->HarvestPlays > 0);
		UE_LOG(LogTemp,Display,TEXT("Shift ore %d sold %d forged %d burned %d heat %.1f"),T.Mined,T.Sold,T.Forged,T.Burned,T.Heat);
		TestEqual(TEXT("All residents"),S->People.Num(),8);
		for (const auto& R : S->People)
		{
			UE_LOG(LogTemp,Display,TEXT("Shift role=%d work=%d visits=%d pos=%s last=%s task=%d"),int32(R.Person.Role),R.Person.Work,R.Person.Visits,
				*R.Pawn->GetActorLocation().ToCompactString(),*R.LastPositionWorld.ToCompactString(),int32(R.Job));
			TestTrue(TEXT("Resident has acted or travelled"), R.Person.Work > 0 || R.bMoving);
			if (R.Person.Role == Village::ERole::Miner)
				UE_LOG(LogTemp,Display,TEXT("Native miner completed %d"),R.Completed);
		}
		TestTrue(TEXT("A resident witnessed another doing work"), S->People.ContainsByPredicate([](const auto& R){ return R.Person.Role != Village::ERole::Courier && !R.LastAccount.IsEmpty(); }));
		TestTrue(TEXT("A resident spotted the player"), S->People.ContainsByPredicate([](const auto& R){ return R.Person.Visits > 0; }));
		TestTrue(TEXT("An unassisted supply chain"), T.Mined && T.Sold && T.Forged && T.Burned >= 2);
		UE_LOG(LogTemp,Display,TEXT("Village result grain %d cooked %d eaten %d elections %d"), T.Harvested,T.Cooked,T.Eaten,T.Elections);
		if (Soak)
		{
			UE_LOG(LogTemp,Display,TEXT("Pantry day1 eaten=%d cooked=%d day2 eaten=%d cooked=%d remaining=%d"),
				DayOneMeals,DayOneCooks,T.Eaten-DayOneMeals,T.Cooked-DayOneCooks,T.Meals);
			TestTrue(TEXT("Residents still cook and eat in the second day"), DayOneMeals >= 0 && T.Eaten > DayOneMeals && T.Cooked > DayOneCooks);
			TestEqual(TEXT("Consumed meals balance actual stock"),T.Meals+T.Eaten,Village::FTown{}.Meals+3*T.Cooked);
			TestEqual(TEXT("Each portion matches an interaction"),T.Eaten,S->MealPlays);
			TestTrue(TEXT("Native recovery with real meal and sleep animation"), S->MealPlays > 0 && S->SleepPlays > 0);
			TestTrue(TEXT("Food production, eating and morning elections"),T.Cooked > 0 && T.Eaten > 0 && T.Elections >= 2);
			TestTrue(TEXT("Hearth active across shifts"), T.Burned > 4);
		}
		auto* Witness = S->People.Num() ? S->People[0].Pawn.Get() : nullptr;
		auto* Reputation = Witness ? Witness->FindComponentByClass<UFactionReputationComponent>() : nullptr;
		auto* Player = UGameplayStatics::GetPlayerPawn(S->GetWorld(),0);
		if (Reputation && Player) Reputation->PersonalReputations.Add(Player,37.f);
		S->bTestSave = true;
		S->Checkpoint();
		TestTrue(TEXT("Live save accepted"), S->Generation == 1 && !S->bSaveProblem);
		const auto SavedTown = S->Town;
		const auto Slot = S->SavePrefix();
		S->Checkpoint();
		auto* Newer = Cast<UVillageArchive>(UGameplayStatics::LoadGameFromSlot(Slot + TEXT("_B"),0));
		if (TestTrue(TEXT("Second backup exists"),Newer && Newer->Valid()))
		{
			Newer->Heat = -3.f;
			UGameplayStatics::SaveGameToSlot(Newer,Slot + TEXT("_B"),0);
			S->Town.Ore = 777;
			if (Reputation && Player) Reputation->PersonalReputations.Add(Player,75.f);
			S->Restore();
			TestTrue(TEXT("Invalid newest save rolls back"), S->Generation == 1 && S->Town.Ore == SavedTown.Ore);
			for (auto& R : S->People)
			{
				const FString Was = R.Name;
				const int32 Work = R.Person.Work;
				R.Name.Empty();
				R.Person.Work = 0;
				S->RestoreResident(R);
				TestTrue(TEXT("Identity and work restored"), R.Name == Was && R.Person.Work == Work);
			}
		}
		TestTrue(TEXT("Negative reputation restored exactly"), Reputation && Player && Reputation->PersonalReputations.FindRef(Player)==37.f);
		S->bTestSave = false;
		if (!FParse::Param(FCommandLine::Get(),TEXT("VillageKeepTest")))
			for (auto End : {TEXT("_A"), TEXT("_B")}) UGameplayStatics::DeleteGameInSlot(Slot+End,0);
		if (FParse::Param(FCommandLine::Get(), TEXT("EmberwatchScreenshot")))
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Village.png"),true,false);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Frames=0]() mutable { return ++Frames >= 8; }));
	// Only the isolated test world is staged after the unattended run.
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,S] {
		APawn* Player = UGameplayStatics::GetPlayerPawn(S->GetWorld(),0);
		if (!Player || S->People.IsEmpty()) { AddError(TEXT("Missing actors")); return true; }
		auto* Speaker = S->People.FindByPredicate([](const auto& Entry){return Entry.Person.Role == Village::ERole::Miner;});
		auto* Neighbor = S->People.FindByPredicate([](const auto& Entry){return Entry.Person.Role == Village::ERole::Trader;});
		if (!Speaker || !Neighbor || !Neighbor->Pawn.IsValid()) { AddError(TEXT("Missing neighbors")); return true; }
		auto& R = *Speaker;
		auto* Observer = R.Pawn.Get();
		if (!Observer) { AddError(TEXT("Missing witness")); return true; }
		auto Place = [](APawn* Pawn, FVector Location, float Yaw) {
			Pawn->SetActorLocationAndRotation(Location,FRotator(0,Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
		};
		Place(Player, FVector(7040,0,95),0);
		Place(Observer, FVector(7440,0,95),0);
		++S->DeliveryId;
		S->AidExpires = S->Elapsed + 50.f;
		S->bDeliveredFood = true;
		S->Observe(R, Player, 6.f, true);
		TestFalse(TEXT("Facing away misses delivery"),R.Person.Trust > 0);
		Observer->SetActorRotation(FRotator(0,180,0));
		auto* Obstacle = S->GetWorld()->SpawnActor<AActor>();
		auto* Wall = NewObject<UBoxComponent>(Obstacle);
		Wall->SetBoxExtent(FVector(15,200,220));
		Wall->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Wall->SetCollisionResponseToAllChannels(ECR_Ignore);
		Wall->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
		Wall->SetWorldLocation(FVector(7240,0,120));
		Wall->RegisterComponent();
		TestFalse(TEXT("Wall blocks sight"),Village::CanSee(Observer,Player));
		Wall->DestroyComponent();
		Obstacle->Destroy();
		TestTrue(TEXT("Clear line of sight"),Village::CanSee(Observer,Player));
		// Moving a pawn in the QA scene does not end its previous sleep action.
		// Verify the sleeping case when present, then stage an awake eyewitness.
		auto* Listener = Neighbor->Pawn.Get();
		if (const auto* U = Observer->GetController()->FindComponentByClass<UUtilityAIComponent>())
		{
			const auto* Action = Cast<UAction_SmartObject>(U->CurrentAction);
			if (Action && Action->GetInteractionTarget() && Action->SmartObjectTag == AINPCTags::Interaction_Rest)
			{
				S->Observe(R,Player,.2f,true);
				TestFalse(TEXT("Sleeping villager misses delivery"),S->KnowsAid(R));
				UE_LOG(LogTemp,Display,TEXT("Village checked sleeping eyewitness"));
			}
		}
		for (auto* P : {Listener,Observer})
			if (auto* U = P->GetController()->FindComponentByClass<UUtilityAIComponent>()) U->StopCurrentAction();
		S->Observe(R, Player, 0.2f, true);
		auto* Rep = Observer->FindComponentByClass<UFactionReputationComponent>();
		TestTrue(TEXT("Witness credits player"),R.Person.Trust > 0 && Rep && Rep->PersonalReputations.Contains(Player));
		const int32 Trust = R.Person.Trust;
		S->Observe(R,Player,.2f,true);
		TestEqual(TEXT("One delivery only credited once"),R.Person.Trust,Trust);
		for (auto& Other : S->People)
			if (&Other != Speaker && &Other != Neighbor) Other.AidId = S->DeliveryId;
		Place(Listener,FVector(7270,0,95),0);
		S->Observe(*Neighbor,Player,.2f,true);
		TestFalse(TEXT("Listener did not witness delivery"),S->KnowsAid(*Neighbor));
		const auto PriorMeals = S->Town.Meals;
		const auto Before = Neighbor->Person;
		Neighbor->Person.Ore = Neighbor->Person.Fuel = Neighbor->Person.Grain = 0;
		S->Town.Meals = 5;
		auto Harvest = [&] {return S->DutyScore(Listener,Village::ETask::Harvest);};
		TestTrue(TEXT("Trader waits before news"),Harvest()==0.f);
		Observer->SetActorRotation(FRotator::ZeroRotator);
		S->ShareNews();
		TestFalse(TEXT("No sharing behind speaker"),S->KnowsAid(*Neighbor));
		Observer->SetActorRotation(FRotator(0,180,0));
		S->ShareNews();
		TestTrue(TEXT("Named source motivates early harvest"),Neighbor->AidSource==R.Name && Harvest()>0.f);
		TestTrue(TEXT("No relay or hearsay credit"),!Neighbor->bCanShare && !R.bCanShare && Neighbor->Person.Trust==Before.Trust);
		S->AidExpires = S->Elapsed;
		TestTrue(TEXT("News expires"),Harvest()==0.f);
		Neighbor->Person = Before;
		S->Town.Meals = PriorMeals;
		Place(Player,S->Field+FVector(0,0,95),0);
		for (auto& Section : S->WheatPatches) Section.CutAt = S->Elapsed-91.f;
		S->GrowWheat();
		S->Town.Meals = 5;
		bool Delivered = false;
		S->PlayerWork(Player,1.3f,Delivered);
		auto& Patch = S->WheatPatches[4];
		TestTrue(TEXT("A real bundle leaves visible short stalks"),!Delivered && S->Visitor.Grain && Patch.Ears.IsValid() &&
			Patch.Stalks.IsValid() && !Patch.Ears->IsVisible() && Patch.Stalks->GetRelativeScale3D().Z < .3);
		Patch.CutAt = S->Elapsed-91.f;
		S->GrowWheat();
		TestTrue(TEXT("Wheat ears return"),Patch.Ears.IsValid() && Patch.Ears->IsVisible());
		Place(Player,S->Hearth+FVector(-190,0,95),0);
		S->PlayerWork(Player,1.3f,Delivered);
		TestTrue(TEXT("Delivered grain makes three portions"),Delivered && S->bDeliveredFood && S->Town.Meals==8 && !S->Visitor.Grain);
		S->Town.Fuel = 4;
		Place(Player,S->Depot + FVector(-195,0,95),0);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,S,Start=-1.f]() mutable {
		if (Start < 0.f) Start = S->Elapsed;
		if (S->Elapsed - Start < 2.f) return false;
		TestEqual(TEXT("Stand at depot to collect coal"),S->Visitor.Fuel,1);
		S->Town.Heat = 25.f;
		if (auto* Player = UGameplayStatics::GetPlayerPawn(S->GetWorld(),0))
			Player->SetActorLocation(S->Hearth + FVector(-185,0,95),false,nullptr,ETeleportType::TeleportPhysics);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this,S,Start=-1.f]() mutable {
		if (Start < 0.f) Start = S->Elapsed;
		if (S->Elapsed - Start < 2.f) return false;
		TestTrue(TEXT("Player delivers coal by walking to hearth"),S->Visitor.Fuel == 0 && S->Town.Heat > 40.f);
		return true;
	}));
	return true;
}
#endif
