#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/AutomationCommon.h"
#include "Actions/Action_TalkTo.h"
#include "UObject/StrongObjectPtr.h"
#include "Misc/AutomationTest.h"
#include "Ember/EmberwatchSubsystem.h"
#include "AINPCPlayerController.h"
#include "UI/PlayerDialogueWidget.h"
#include "Controller/UtilityAIController.h"
#include "Components/UtilityAIComponent.h"
#include "Components/CognitionComponent.h"
#include "Components/SensoryComponent.h"
#include "UtilityAI/UNPCMentalState.h"
#include "Blueprint/UserWidget.h"
#include "Components/EditableTextBox.h"
#include "Engine/Engine.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVillageChatTest,"AINPC.Village.Chat",EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FVillageChatTest::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(),TEXT("EmberwatchQA")) ||
		!FParse::Param(FCommandLine::Get(),TEXT("VillageChatQA"))) { AddInfo(TEXT("Run separately with -VillageChatQA")); return true; }
	UWorld* W = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) W = Context.World();
	auto* S = W ? W->GetSubsystem<UEmberwatchSubsystem>() : nullptr;
	auto* PC = W ? Cast<AAINPCPlayerController>(W->GetFirstPlayerController()) : nullptr;
	APawn* Player = PC ? PC->GetPawn() : nullptr;
	if (!S || !PC || !Player) return false;
	auto* First = S->People.FindByPredicate([](const auto& E){return E.Person.Role == Village::ERole::Guard;});
	auto* Second = S->People.FindByPredicate([](const auto& E){return E.Person.Role == Village::ERole::Trader;});
	APawn* FirstPawn = First ? First->Pawn.Get() : nullptr;
	APawn* SecondPawn = Second ? Second->Pawn.Get() : nullptr;
	auto AIC = [](APawn* P){ return P ? Cast<AUtilityAIController>(P->GetController()) : nullptr; };
	auto* AI1 = AIC(FirstPawn); auto* AI2 = AIC(SecondPawn);
	auto* Cog1 = AI1 ? AI1->FindComponentByClass<UCognitionComponent>() : nullptr;
	auto* Cog2 = AI2 ? AI2->FindComponentByClass<UCognitionComponent>() : nullptr;
	auto* Sens1 = AI1 ? AI1->FindComponentByClass<USensoryComponent>() : nullptr;
	auto* Sens2 = AI2 ? AI2->FindComponentByClass<USensoryComponent>() : nullptr;
	if (!AI1 || !AI2 || !Cog1 || !Cog2 || !Sens1 || !Sens2 || !AI1->MentalState || !AI2->MentalState) return false;
	for (const auto& Resident : S->People) {
		auto* AI = AIC(Resident.Pawn.Get());
		if (!AI) continue;
		AI->StopMovement();
		if (auto* U = AI->FindComponentByClass<UUtilityAIComponent>()) { U->StopCurrentAction(); U->SetComponentTickEnabled(false); }
	}
	const FVector At(7040,0,95);
	Player->SetActorLocation(At,false,nullptr,ETeleportType::TeleportPhysics);
	PC->SetControlRotation(FRotator::ZeroRotator);
	FirstPawn->SetActorLocationAndRotation(At+FVector(210,0,0),FRotator(0,180,0),false,nullptr,ETeleportType::TeleportPhysics);
	SecondPawn->SetActorLocationAndRotation(At+FVector(340,0,0),FRotator(0,180,0),false,nullptr,ETeleportType::TeleportPhysics);
	AI1->SetControlRotation(FRotator(0,180,0));
	AI2->SetControlRotation(FRotator(0,180,0));
	First->Person.Visits = 0;
	First->bWatching = false;
	S->SpeechDelay = 0.f;
	S->LastSpeech.Reset();
	S->Observe(*First,Player,.2f,false);
	TestTrue(TEXT("First sight registered silently"), First->Person.Visits == 1 && S->LastSpeech.IsEmpty() && S->SpeechDelay==0.f);
	const auto Device = FInputDeviceId::CreateFromInternalId(0);
	PC->InputKey(FInputKeyEventArgs(nullptr,Device,EKeys::T,IE_Pressed,1.f,false,FPlatformTime::Cycles64()));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, PC, Cog1, Cog2, Player, Device, Frames=0]() mutable {
		if (++Frames < 2) return false;
		PC->InputKey(FInputKeyEventArgs(nullptr,Device,EKeys::T,IE_Released,0.f,false,FPlatformTime::Cycles64()));
		UPlayerDialogueWidget* Widget = PC->ChatWidgetInstance;
		UEditableTextBox* Box = Widget ? Cast<UEditableTextBox>(Widget->GetWidgetFromName(TEXT("EditableTextBox_45"))) : nullptr;
		if (!TestTrue(TEXT("Blueprint text entry is visible"), Widget && Widget->IsVisible() && Box)) return true;
		Box->SetText(FText::FromString(TEXT("你好，今天村里有什么新闻？")));
		Box->OnTextCommitted.Broadcast(Box->GetText(), ETextCommit::OnEnter);
		TestFalse(TEXT("Submission closes the chat box"),Widget->IsVisible());
		if (!TestTrue(TEXT("Selected NPC heard player"),Cog1->LastSpeaker.Get()==Player)) return true;
		TestFalse(TEXT("Other NPC did not receive addressed message"),Cog2->LastSpeaker.Get()==Player);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Cog1, Cog2, AI1, AI2, Player, FirstPawn, SecondPawn, Start=FPlatformTime::Seconds(), Started=false, TalkAction=TStrongObjectPtr<UAction_TalkTo>(nullptr)]() mutable -> bool
	{
		if (!IsValid(Cog1) || !IsValid(Cog2) || !IsValid(AI1) || !IsValid(AI2) || !IsValid(Player) || !IsValid(FirstPawn) || !IsValid(SecondPawn))
		{
			UE_LOG(LogTemp, Error, TEXT("SpeechCommand: Invalid object reference (Cog1=%d Cog2=%d AI1=%d AI2=%d Player=%d FirstPawn=%d SecondPawn=%d)"),
				IsValid(Cog1), IsValid(Cog2), IsValid(AI1), IsValid(AI2), IsValid(Player), IsValid(FirstPawn), IsValid(SecondPawn));
			return true;
		}

		if (FPlatformTime::Seconds() - Start > 40.0)
		{
			if (TalkAction.IsValid())
			{
				TalkAction->Exit_Implementation(AI1);
			}
			AddError(Started ? TEXT("Missing NPC reply") : TEXT("Missing player reply"));
			return true;
		}

		if (!Started)
		{
			if (Cog1->CanDeliverSpeechTo(Player) && AI1->MentalState && !AI1->MentalState->Speech.IsEmpty())
			{
				UE_LOG(LogTemp,Display,TEXT("ChatQA player reply received"));
				TalkAction.Reset(NewObject<UAction_TalkTo>(AI1));
				if (!TalkAction.IsValid())
				{
					AddError(TEXT("Failed to create UAction_TalkTo"));
					return true;
				}
				TalkAction->Enter_Implementation(AI1);
				// A closer companion can legitimately take the trader's place.
				SecondPawn = Cast<APawn>(AI1->GetFocusActor());
				AI2 = SecondPawn ? Cast<AUtilityAIController>(SecondPawn->GetController()) : nullptr;
				Cog2 = AI2 ? AI2->FindComponentByClass<UCognitionComponent>() : nullptr;
				if (!Cog2 || SecondPawn == Player || SecondPawn == FirstPawn)
				{
					TalkAction->Exit_Implementation(AI1);
					AddError(TEXT("TalkTo did not select a neighboring NPC"));
					return true;
				}
				Started = true;
			}
			return false;
		}

		if (!TalkAction.IsValid())
		{
			AddError(TEXT("UAction_TalkTo became invalid"));
			return true;
		}

		if (Cog2->LastSpeaker.Get() == FirstPawn && Cog2->CanDeliverSpeechTo(FirstPawn) && AI2->MentalState && !AI2->MentalState->Speech.IsEmpty())
		{
			TalkAction->Exit_Implementation(AI1);
			UE_LOG(LogTemp,Display,TEXT("ChatQA NPC reply received"));
			return true;
		}

		TalkAction->Execute_Implementation(AI1);
		return false;
	}));
	return true;
}
#endif
