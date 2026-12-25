#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/AutomationCommon.h"
#include "Misc/AutomationTest.h"
#include "Components/UtilityAIComponent.h"
#include "Components/FactionReputationComponent.h"
#include "Components/PersonalityComponent.h"
#include "Components/CombatStatsComponent.h"
#include "Components/SmartObjectComponent.h"
#include "Actions/Action_SmartObject.h"
#include "Subsystems/SmartObjectManager.h"
#include "Social/SocialGameplayTags.h"
#include "Ember/EmberDefense.h"
#include "Ember/EmberDuty.h"
#include "Ember/EmberwatchSubsystem.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "CombatEnemy.h"
#include "Components/DamageDetectionComponent.h"
#include "AIController.h"
#include "Controller/UtilityAIController.h"
#include "UtilityAI/EmotionMatrixConfig.h"
#include "UtilityAI/UNPCMentalState.h"
#include "Engine/DataTable.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageEmotionTest, "AINPC.Village.Emotion", EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FVillageEmotionTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("VillageEmotionQA")) || !FParse::Param(FCommandLine::Get(), TEXT("EmberwatchQA")))
	{
		AddInfo(TEXT("Run separately with -VillageEmotionQA -EmberwatchQA"));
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

	auto* PC = W->GetFirstPlayerController();
	if (!PC) return false;

	TArray<AUtilityAIController*> Traders;
	TestEqual(TEXT("All residents"),S->People.Num(),8);

	for (auto& R : S->People)
	{
		APawn* P = R.Pawn.Get();
		if (!P) continue;

		AUtilityAIController* AI = Cast<AUtilityAIController>(P->GetController());
		if (!TestTrue(TEXT("Resident has AUtilityAIController"), AI != nullptr)) return false;

		UDataTable* MatrixTable = AI->EmotionMatrixTable;
		if (!TestTrue(TEXT("EmotionMatrixTable present"), MatrixTable != nullptr)) return false;

		UNPCMentalState* MS = AI->MentalState;
		if (!TestTrue(TEXT("MentalState present"), MS != nullptr)) return false;

		TestEqual(TEXT("MentalState->CurrentEmotion == AI->CurrentEmotion"), MS->CurrentEmotion, AI->CurrentEmotion);

		if (R.Person.Role == Village::ERole::Trader)
		{
			Traders.Add(AI);
		}
	}

	if (Traders.Num() != 2)
	{
		AddError(TEXT("No valid trader"));
		return true;
	}

	AUtilityAIController* Trader0AI = Traders[0];
	AUtilityAIController* Trader1AI = Traders[1];
	APawn* Trader0Pawn = Trader0AI->GetPawn();
	APawn* Trader1Pawn = Trader1AI->GetPawn();
	auto* Sub = S;
	const FVector SavedPos0 = Trader0Pawn->GetActorLocation();
	const FVector SavedPos1 = Trader1Pawn->GetActorLocation();
	const FRotator SavedRot0 = Trader0Pawn->GetActorRotation();
	const FRotator SavedRot1 = Trader1Pawn->GetActorRotation();
	const float SavedLoneliness = Trader0AI->MentalState->Loneliness;
	auto* Resident = Sub->People.FindByPredicate([Trader0Pawn](const auto& E) { return E.Pawn.Get() == Trader0Pawn; });
	auto* PartnerResident = Sub->People.FindByPredicate([Trader1Pawn](const auto& E) { return E.Pawn.Get() == Trader1Pawn; });
	if (TestTrue(TEXT("Trader residents found"), Resident != nullptr && PartnerResident != nullptr) )
	{
		Trader0AI->UtilityComp->StopCurrentAction();
		Trader1AI->UtilityComp->StopCurrentAction();
		Trader0AI->StopMovement();
		Trader1AI->StopMovement();
		Trader0Pawn->SetActorLocation(FVector(7050, 0, 95));
		Trader1Pawn->SetActorLocation(FVector(7050, 200, 95));
		Trader0Pawn->SetActorRotation((Trader1Pawn->GetActorLocation() - Trader0Pawn->GetActorLocation()).Rotation());
		Trader1Pawn->SetActorRotation((Trader0Pawn->GetActorLocation() - Trader1Pawn->GetActorLocation()).Rotation());
		Trader0AI->MentalState->Loneliness = .6f;
		Resident->CompanyTime = 0.f;
		Resident->CompanyPartner = nullptr;
		Sub->Company(*Resident, .25f);
		TestEqual(TEXT("Company after .25 should not reduce loneliness"), Trader0AI->MentalState->Loneliness, .6f);
		TestTrue(TEXT("Company partner set"), Resident->CompanyPartner.Get() == Trader1Pawn);
		for (int32 I=0; I<10; ++I) Sub->Company(*Resident,.25f);
		Sub->Company(*Resident, .25f);
		TestTrue(TEXT("Company after 3s should reduce loneliness"), Trader0AI->MentalState->Loneliness < .6f);
		Trader1Pawn->SetActorLocation(FVector(7050, 900, 95));
		Sub->Company(*Resident, .25f);
		TestTrue(TEXT("Company partner cleared out of range"), Resident->CompanyPartner.Get() == nullptr);
		Trader0Pawn->SetActorLocation(SavedPos0);
		Trader1Pawn->SetActorLocation(SavedPos1);
		Trader0Pawn->SetActorRotation(SavedRot0);
		Trader1Pawn->SetActorRotation(SavedRot1);
		Trader0AI->MentalState->Loneliness = SavedLoneliness;
		Resident->CompanyTime = 0.f;
		Resident->CompanyPartner = nullptr;
	}

	bool CheckedNeeds = false;
	for (auto* AI : Traders)
	{
		if (!AI->PersonalityComp || AI->PersonalityComp->PersonalityID != FName("Cautious")) continue;
		TestTrue(TEXT("Native mood evaluation enabled"),AI->bEvaluateResidentNeeds);
		auto* MentalState = AI->MentalState;
		const float PrevScore = MentalState->CurrentEmotionScore;
		const float PrevPerceivedThreat = MentalState->Perceived_Threat;
		const EEmotionState PrevCurrentEmotion = AI->CurrentEmotion;
		const EEmotionState PrevMentalEmotion = MentalState->CurrentEmotion;

		AI->bExplicitMood = false;
		MentalState->Perceived_Threat = 1.0f;

		AI->RefreshResidentEmotion();

		TestEqual(TEXT("Implicit refresh with Safety>1.2 and threat=1 should yield Scared"),
			AI->CurrentEmotion, EEmotionState::Scared);
		TestEqual(TEXT("MentalState.CurrentEmotion should mirror Scared"),
			MentalState->CurrentEmotion, EEmotionState::Scared);

		AI->bExplicitMood = true;
		AI->CurrentEmotion = EEmotionState::Happy;
		MentalState->CurrentEmotion = EEmotionState::Happy;

		// Even with threatening state, explicit mood should be preserved.
		AI->RefreshResidentEmotion();

		TestEqual(TEXT("Explicit Happy must survive RefreshResidentEmotion"),
			AI->CurrentEmotion, EEmotionState::Happy);
		TestEqual(TEXT("MentalState.CurrentEmotion must remain Happy under explicit mood"),
			MentalState->CurrentEmotion, EEmotionState::Happy);

		MentalState->Perceived_Threat = PrevPerceivedThreat;
		AI->CurrentEmotion = PrevCurrentEmotion;
		MentalState->CurrentEmotion = PrevMentalEmotion;

		AI->bExplicitMood = false;
		MentalState->CurrentEmotionScore = PrevScore;
		CheckedNeeds = true;
	}
	TestTrue(TEXT("Cautious resident evaluated"),CheckedNeeds);

	AUtilityAIController* TraderAI = Traders[0];
	UDataTable* TraderTable = TraderAI->EmotionMatrixTable;

	if (TestTrue(TEXT("First trader EmotionMatrixTable present"), TraderTable != nullptr))
	{
		const TArray<FName> RowNames = TraderTable->GetRowNames();
		for (const FName& RowName : RowNames)
		{
			const FEmotionMatrixRow* Row = TraderTable->FindRow<FEmotionMatrixRow>(RowName, TEXT("VillageEmotionTest"), false);
			if (!TestTrue(TEXT("EmotionMatrixRow found"), Row != nullptr)) continue;

			UE_LOG(LogTemp, Display,
				TEXT("EmotionQA Row=%s Social=%.2f Combat=%.2f Flee=%.2f Work=%.2f Investigate=%.2f Rest=%.2f Avoid=%.2f Eat=%.2f"),
				*RowName.ToString(), Row->Social, Row->Combat, Row->Flee, Row->Work,
				Row->Investigate, Row->Rest, Row->Avoid, Row->Eat);
		}
	}

	UUtilityAIComponent* UtilityAI = TraderAI->FindComponentByClass<UUtilityAIComponent>();

	if (!TestTrue(TEXT("Trader has UtilityAI"), UtilityAI != nullptr)) return false;
	APawn* Player = PC->GetPawn();
	if (!Player) return false;
	UtilityAI->StopCurrentAction();
	S->Town.Meals = 1;
	S->Town.Ore = 0;
	UEmberDuty* HarvestDuty = nullptr;
	for (UUtilityActionBase* Action : UtilityAI->AvailableActions)
	{
		UEmberDuty* D = Cast<UEmberDuty>(Action);
		if (D && D->Job == Village::ETask::Harvest) { HarvestDuty = D; break; }
	}
	if (!TestNotNull(TEXT("Trader has harvest duty"), HarvestDuty)) return false;
	auto* MS = TraderAI->MentalState;
	MS->Boredom = MS->Loneliness = .3f;
	MS->Fatigue = MS->Hunger = 0.f;
	TraderAI->bExplicitMood = true;
	MS->CurrentEmotionScore = 1.f;
	float Neutral = 0.f;
	TArray<FString> Lines;
	for (auto Mood : { EEmotionState::Neutral, EEmotionState::Happy, EEmotionState::Sad, EEmotionState::Angry,
		EEmotionState::Scared, EEmotionState::Disgust, EEmotionState::Curious })
	{
		MS->CurrentEmotion = TraderAI->CurrentEmotion = Mood;
		const FName Name(*StaticEnum<EEmotionState>()->GetNameStringByValue(static_cast<int64>(Mood)));
		const auto* Row = TraderTable->FindRow<FEmotionMatrixRow>(Name,TEXT("HarvestTest"),false);
		if (!TestNotNull(TEXT("Authored emotion row"), Row)) return false;
		const float Score = HarvestDuty->CalculateScore(MS, TraderAI, false);
		if (Mood == EEmotionState::Neutral) Neutral = Score;
		TestTrue(TEXT("Harvest matches authored multiplier"),FMath::IsNearlyEqual(Score,Neutral*Row->Work,.001f));
		Lines.Add(FString::Printf(TEXT("%s=%.2f"), *Name.ToString(), Score));
	}
	TestTrue(TEXT("Shortage actually motivates harvest"), Neutral>0.f);
	UE_LOG(LogTemp,Display,TEXT("EmotionQA Harvest %s"), *FString::Join(Lines, TEXT(", ")));
	MS->CurrentEmotion = TraderAI->CurrentEmotion = EEmotionState::Neutral;
	S->Town.Meals = 9;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, TraderAI, UtilityAI, Start=W->GetTimeSeconds(), Changed=false]() mutable {
		if (TraderAI->GetWorld()->GetTimeSeconds()-Start > 3.f)
		{
			AddError(TEXT("Trader did not choose work then rest"));
			return true;
		}
		auto* Action = UtilityAI->CurrentAction;
		if (!Action) return false;
		if (!Changed && Action->ActivityTag.MatchesTag(AINPCTags::Interaction_Work))
		{
			UE_LOG(LogTemp, Display, TEXT("EmotionQA Neutral choice=%s"), *Action->ActionName);
			UtilityAI->StopCurrentAction();
			TraderAI->MentalState->CurrentEmotion = TraderAI->CurrentEmotion = EEmotionState::Sad;
			Changed = true;
		}
		else if (Changed && Action->ActivityTag.MatchesTag(AINPCTags::Interaction_Rest))
		{
			UE_LOG(LogTemp, Display, TEXT("EmotionQA Sad choice=%s"), *Action->ActionName);
			return true;
		}
		return false;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, TraderAI, UtilityAI, Start=-1.f]() mutable {
		auto* MState = TraderAI->MentalState;
		const float Now = TraderAI->GetWorld()->GetTimeSeconds();
		if (Start < 0.f)
		{
			MState->Hunger = .97f;
			Start = Now;
			return false;
		}
		auto* Current = UtilityAI->CurrentAction;
		const bool Eating = Current && Current->ActivityTag.MatchesTag(AINPCTags::Interaction_Eat);
		if (!Eating && Now-Start < 8.f) return false;
		TestTrue(TEXT("Critical hunger overrides optional rest"), Eating);
		UE_LOG(LogTemp, Display, TEXT("EmotionQA Hungry choice=%s"), Current ? *Current->ActionName : TEXT("None"));
		MState->Hunger = 0.f;
		UtilityAI->StopCurrentAction();
		return true;
	}));

	auto SelectBraveTrader = [&]() -> APawn*
	{
		for (auto& R : S->People)
		{
			APawn* P = R.Pawn.Get();
			if (!P || !P->IsA<ACombatEnemy>() || R.Person.Role != Village::ERole::Trader) continue;
			auto* PC2 = P->GetController();
			auto* Traits = PC2 ? PC2->FindComponentByClass<UPersonalityComponent>() : nullptr;
			if (Traits && Traits->PersonalityID == FName("Brave")) return P;
		}
		return nullptr;
	};

	APawn* BraveTrader = SelectBraveTrader();
	if (!TestTrue(TEXT("Brave trader selected"), BraveTrader != nullptr)) return false;

	auto* BraveAI = Cast<AUtilityAIController>(BraveTrader->GetController());
	auto* BraveStats = BraveTrader->FindComponentByClass<UCombatStatsComponent>();
	auto* BraveRep = BraveTrader->FindComponentByClass<UFactionReputationComponent>();
	auto* BraveTraits = BraveAI ? BraveAI->FindComponentByClass<UPersonalityComponent>() : nullptr;
	if (!TestTrue(TEXT("Brave trader components present"), BraveAI && BraveTraits && BraveRep && BraveStats)) return false;

	const FVector At(7020,0,94);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([BraveAI,BraveTrader,BraveRep,BraveStats,Player,At]() {
		Player->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);

		BraveAI->bExplicitMood = true;
		BraveAI->MentalState->CurrentEmotion = BraveAI->CurrentEmotion = EEmotionState::Neutral;
		BraveAI->MentalState->CurrentEmotionScore = 1.f;
		BraveAI->StopMovement();
		const FVector BravePlace = At + FVector(460, -130, 0);
		const FRotator BraveFace = (At - BravePlace).Rotation();
		BraveTrader->SetActorLocationAndRotation(BravePlace, BraveFace, false, nullptr, ETeleportType::TeleportPhysics);
		BraveAI->SetControlRotation(BraveFace);

		BraveRep->PersonalReputations.Add(Player, 10.f);
		BraveStats->ReceiveDamage(1.f, Player);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, S, BraveTrader, Player, At, Start=-1.f, Engaged=false, Scared=false, Moved=false, CheckedExit=false, Defense=TWeakObjectPtr<UEmberDefense>()]() mutable {
		if (!IsValid(BraveTrader) || !BraveTrader->GetController()) { AddError(TEXT("Lost brave trader")); return true; }
		auto* U = BraveTrader->GetController()->FindComponentByClass<UUtilityAIComponent>();
		auto* AI2 = Cast<AUtilityAIController>(BraveTrader->GetController());
		if (!U || !AI2 || !AI2->MentalState) { AddError(TEXT("Lost trader controller")); return true; }
		if (Start<0.f) Start = S->GetWorld()->GetTimeSeconds();

		auto* Fighter = CastChecked<ACombatEnemy>(BraveTrader);
		auto* Damage = Fighter->FindComponentByClass<UDamageDetectionComponent>();
		if (U->CurrentAction)
		{
			auto* Action = Cast<UEmberDefense>(U->CurrentAction);
			if (Action && Action->GetCombatStates().Contains(TEXT("Strike")) && AI2->GetFocusActor() == Player &&
				Fighter->IsAttacking())
			{
				Defense = Action;
				Engaged = true;
			}

			if (Engaged && !Scared)
			{
				TestTrue(TEXT("Damage window open during Strike"), Damage && Damage->IsDetecting());
				AI2->bExplicitMood = true;
				AI2->CurrentEmotion = EEmotionState::Scared;
				AI2->MentalState->CurrentEmotion = AI2->CurrentEmotion;
				AI2->MentalState->CurrentEmotionScore = 1.f;
				Scared = true;
			}
		}

		if (Scared && U->CurrentAction && U->CurrentAction->IsA<UEmberEscape>())
		{
			if (!CheckedExit)
			{
				CheckedExit = true;
				TestTrue(TEXT("Escape immediately releases combat"), Defense.IsValid() && !Defense->IsCombatRunning()
					&& !Fighter->IsAttacking() && Damage && !Damage->IsDetecting() && !Fighter->OnAttackCompleted.IsBound());
				UE_LOG(LogTemp, Display, TEXT("CombatQA Escape tree=%d swing=%d damage=%d callback=%d"),
					Defense.IsValid() && Defense->IsCombatRunning(), Fighter->IsAttacking(), Damage && Damage->IsDetecting(), Fighter->OnAttackCompleted.IsBound());
			}
			Moved = FVector::Dist2D(BraveTrader->GetActorLocation(), At) > 585.f;
		}

		if (S->GetWorld()->GetTimeSeconds() - Start < 8.f && !(Engaged && Scared && Moved)) return false;

		UE_LOG(LogTemp,Display,TEXT("EmotionQA Brave engaged=%d switchedToEscape=%d distance=%.1f"),Engaged,Moved,FVector::Dist2D(BraveTrader->GetActorLocation(),At));
		TestTrue(TEXT("Brave trader engages actual attacker"), Engaged);
		TestTrue(TEXT("Scared emotion applied"), Scared);
		TestTrue(TEXT("Escape stops StateTree"), Defense.IsValid() && !Defense->IsCombatRunning());
		TestTrue(TEXT("Escape cancels swing and damage"), !Fighter->IsAttacking() && Damage && !Damage->IsDetecting());
		TestFalse(TEXT("No callback after escape"), Fighter->OnAttackCompleted.IsBound());
		TestTrue(TEXT("Brave trader escapes and moves after Scared"), Moved);
		return true;
	}));
	return true;
}
#endif
