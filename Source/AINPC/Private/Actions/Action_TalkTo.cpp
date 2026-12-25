#include "Actions/Action_TalkTo.h"
#include "AIController.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Utilities/FactionHelpers.h"
#include "Components/SensoryComponent.h"
#include "Controller/UtilityAIController.h"
#include "Components/CognitionComponent.h"
#include "Components/MemoryComponent.h"
#include "Components/NPCDefinitionComponent.h"
#include "UtilityAI/MentalStateInterpolation.h"
#include "UtilityAI/UNPCMentalState.h"
#include "Utilities/AINPCHelpers.h"

UAction_TalkTo::UAction_TalkTo()
{
	ActionName = "TalkTo";
	ExecutionTime = 0.0f;
	LastChatTime = -999.0f;
	CurrentTarget = nullptr;
}

void UAction_TalkTo::Enter_Implementation(AAIController* Controller)
{
	Super::Enter_Implementation(Controller);

	// ✅ Mark conversation started - suppress vision events
	if (AUtilityAIController* UAICon = Cast<AUtilityAIController>(Controller))
	{
		UAICon->bInConversation = true;
	}

	if (UWorld* World = Controller ? Controller->GetWorld() : nullptr)
	{
		ExecutionTime = World->GetTimeSeconds();
		LastChatTime = ExecutionTime;
	}

	// Reset conversation state
	bConversationSatisfied = false;
	ConversationTimer = 0.f;
	NoTargetTimer = 0.f;

	CurrentTarget = FindBestTalkTarget(Controller);

	UE_LOG(LogTemp, Display, TEXT("───────────────────────────────────────"));
	UE_LOG(LogTemp, Display, TEXT("[ACTION] TalkTo Started"));
	
	if (CurrentTarget)
	{
		UE_LOG(LogTemp, Display, TEXT("[TalkTo] Target found: %s"), *CurrentTarget->GetName());
		Controller->SetFocus(CurrentTarget);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[TalkTo] No friendly target found immediately."));
	}
	UE_LOG(LogTemp, Display, TEXT("───────────────────────────────────────"));
}

void UAction_TalkTo::Execute_Implementation(AAIController* Controller)
{
	Super::Execute_Implementation(Controller);

	if (!Controller) return;
	UWorld* World = Controller->GetWorld();
	if (!World) return;
	APawn* ControlledPawn = Controller->GetPawn();
	if (!ControlledPawn) return;

	// 1. Validate Target
	const float Elapsed = FMath::Max(0.f, World->GetTimeSeconds() - LastChatTime);
	LastChatTime = World->GetTimeSeconds();
	const bool bTargetInvalid = !IsValidTalkTarget(Controller, CurrentTarget);
	
	if (bTargetInvalid)
	{
		CurrentTarget = FindBestTalkTarget(Controller);
		if (CurrentTarget)
		{
			Controller->SetFocus(CurrentTarget);
			NoTargetTimer = 0.f;
			UE_LOG(LogTemp, Log, TEXT("[TalkTo] Found new target: %s"), *CurrentTarget->GetName());
		}
		else
		{
			// No valid target - track how long we've been without one
			Controller->ClearFocus(EAIFocusPriority::Gameplay);
			NoTargetTimer += Elapsed;
			if (NoTargetTimer > 5.0f)
			{
				// Stuck with no target for too long - satisfy needs to allow exit
				MarkConversationSatisfied(Controller);
			}
			Controller->StopMovement();
			return;
		}
	}

	// 2. Movement Logic
	float Dist = FVector::Dist(ControlledPawn->GetActorLocation(), CurrentTarget->GetActorLocation());
	float ChatRange = 300.0f;

	if (Dist > ChatRange)
	{
		Controller->MoveToActor(CurrentTarget, ChatRange - 50.0f);
	}
	else
	{
		Controller->StopMovement();
		Controller->SetFocus(CurrentTarget);

		// ✅ Check max conversation duration - satisfy social needs after talking long enough
		float ElapsedTime = World->GetTimeSeconds() - ExecutionTime;
		if (!bConversationSatisfied && ElapsedTime > MaxConversationDuration)
		{
			MarkConversationSatisfied(Controller);
		}

		// ✅ Auto-speech timer: only generate new speech if conversation not yet satisfied
		if (!bConversationSatisfied)
		{
			ConversationTimer += Elapsed;

			if (ConversationTimer >= AutoSpeakInterval)
			{
				ConversationTimer = 0.f;

				if (AUtilityAIController* UAICon = Cast<AUtilityAIController>(Controller))
				{
					if (UAICon->CognitionComp)
					{
						FString Stimulus = BuildConversationStimulus(Controller, CurrentTarget);
						UAICon->CognitionComp->StartConversation(CurrentTarget, Stimulus);
						UE_LOG(LogTemp, Log, TEXT("[Action_TalkTo] Auto-speak triggered after %.1fs"), AutoSpeakInterval);
					}
				}
			}
		}

		// The validated model callback delivers to its captured listener, even
		// when work has resumed before the reply arrives.
	}
}

void UAction_TalkTo::Exit_Implementation(AAIController* Controller)
{
	Super::Exit_Implementation(Controller);
	
	// ✅ Mark conversation ended - resume vision events
	if (AUtilityAIController* UAICon = Cast<AUtilityAIController>(Controller))
	{
		UAICon->bInConversation = false;
	}
	
	if (Controller)
	{
		Controller->ClearFocus(EAIFocusPriority::Gameplay);
		Controller->StopMovement();
	}
	
	UE_LOG(LogTemp, Display, TEXT("───────────────────────────────────────"));
	UE_LOG(LogTemp, Display, TEXT("[ACTION] TalkTo Exited"));
	UE_LOG(LogTemp, Display, TEXT("───────────────────────────────────────"));
}

void UAction_TalkTo::MarkConversationSatisfied(AAIController* Controller)
{
	if (bConversationSatisfied) return;
	bConversationSatisfied = true;

	// Set low Loneliness target via Interpolator.
	// The Interpolator (InterpSpeed=2.0) will smoothly reduce values over ~1-2s,
	// causing TalkTo's score to drop naturally, allowing other actions to take over.
	// NOTE: Talk only affects Loneliness. Boredom is reduced through Work activities.
	if (AUtilityAIController* UAICon = Cast<AUtilityAIController>(Controller))
	{
		if (UAICon->CognitionComp && UAICon->CognitionComp->Interpolator && UAICon->MentalState)
		{
			UAICon->CognitionComp->Interpolator->SetTargetValue(TEXT("Loneliness"), 0.1f);
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[Action_TalkTo] Conversation satisfied - Loneliness reduced, yielding soon"));
}

bool UAction_TalkTo::IsValidTalkTarget(AAIController* Controller, AActor* Target) const
{
	if (!Controller || !IsValid(Target) || Target->IsPendingKillPending())
	{
		return false;
	}
	APawn* MyPawn = Controller->GetPawn();
	ACharacter* Candidate = Cast<ACharacter>(Target);
	if (!MyPawn || !Candidate || Candidate == MyPawn)
	{
		return false;
	}
	// A nearby player can type to us. Sight alone does not initiate a conversation.
	if (Candidate->IsPlayerControlled()) return false;
	if (Candidate->ActorHasTag("Dead") || Candidate->ActorHasTag("Enemy") || Candidate->ActorHasTag("Status.Dead"))
	{
		return false;
	}
	if (FactionHelpers::AreActorsHostile(MyPawn, Candidate))
	{
		return false;
	}
	if (Candidate->GetMesh() && Candidate->GetMesh()->IsSimulatingPhysics())
	{
		return false;
	}
	return true;
}

AActor* UAction_TalkTo::FindBestTalkTarget(AAIController* Controller)
{
	if (!Controller || !Controller->GetWorld()) return nullptr;
	APawn* MyPawn = Controller->GetPawn();
	if (!MyPawn) return nullptr;

	AActor* BestCandidate = nullptr;
	float ClosestDistSq = FLT_MAX;

	TArray<AActor*> Nearby;
	UKismetSystemLibrary::SphereOverlapActors(MyPawn, MyPawn->GetActorLocation(), 1500.f,
		{UEngineTypes::ConvertToObjectType(ECC_Pawn)}, ACharacter::StaticClass(), {MyPawn}, Nearby);
	for (AActor* Actor : Nearby)
	{
		ACharacter* Candidate = Cast<ACharacter>(Actor);
		
		if (!IsValidTalkTarget(Controller, Candidate)) continue;

		float DistSq = FVector::DistSquared(MyPawn->GetActorLocation(), Candidate->GetActorLocation());
		if (DistSq < ClosestDistSq)
		{
			ClosestDistSq = DistSq;
			BestCandidate = Candidate;
		}
	}

	return BestCandidate;
}

FString UAction_TalkTo::BuildConversationStimulus(AAIController* Controller, AActor* Target)
{
	AUtilityAIController* UAICon = Cast<AUtilityAIController>(Controller);
	if (!UAICon) return TEXT("You are chatting with someone nearby.");

	FString TargetName = Target ? AINPCHelpers::GetSmartActorName(Target) : TEXT("someone");

	FString Result = FString::Printf(TEXT("You are chatting with %s.\n\n"), *TargetName);

	// --- Current Needs (what's on the NPC's mind) ---
	if (UNPCMentalState* State = UAICon->MentalState)
	{
		TArray<FString> Concerns;
		if (State->Hunger > 0.4f)
			Concerns.Add(FString::Printf(TEXT("You're feeling hungry (%.0f%%)"), State->Hunger * 100.f));
		if (State->Fatigue > 0.4f)
			Concerns.Add(FString::Printf(TEXT("You're feeling tired (%.0f%%)"), State->Fatigue * 100.f));
		if (State->Boredom > 0.4f)
			Concerns.Add(TEXT("You're bored and restless"));
		if (State->Perceived_Threat > 0.3f)
			Concerns.Add(TEXT("You feel uneasy, sensing danger nearby"));
		if (State->Indignity > 0.3f)
			Concerns.Add(TEXT("Something has offended or upset you recently"));

		if (Concerns.Num() > 0)
		{
			Result += TEXT("[YOUR CURRENT CONCERNS]\n");
			for (const FString& C : Concerns)
				Result += TEXT("- ") + C + TEXT("\n");
			Result += TEXT("\n");
		}
	}

	// --- Core Values & Motivation (from NPCDefinition -> SocialProfile) ---
	APawn* Pawn = Controller->GetPawn();
	UNPCDefinitionComponent* DefComp = Pawn ? Pawn->FindComponentByClass<UNPCDefinitionComponent>() : nullptr;
	if (DefComp)
	{
		FSocialProfileDef SocialProfile;
		if (DefComp->GetSocialProfileDef(SocialProfile))
		{
			if (!SocialProfile.Motivation.IsEmpty())
				Result += FString::Printf(TEXT("[YOUR MOTIVATION] %s\n"), *SocialProfile.Motivation);
			if (SocialProfile.KeyValues.Num() > 0)
				Result += TEXT("[YOUR VALUES] ") + FString::Join(SocialProfile.KeyValues, TEXT(", ")) + TEXT("\n");
		}
	}
	Result += TEXT("\n");

	// --- Recent Memories (top 3 as topic seeds) ---
	if (UAICon->CognitionComp && UAICon->MemoryComp)
	{
		FString Memories = UAICon->MemoryComp->GetTopMemoriesAsString(3);
		if (!Memories.IsEmpty())
		{
			Result += TEXT("[RECENT EXPERIENCES]\n") + Memories + TEXT("\n");
		}
	}

	// --- Conversation Instruction ---
	Result += TEXT("[INSTRUCTION] Talk about what matters to YOU right now. ");
	Result += TEXT("Share your thoughts, worries, opinions, or recent experiences. ");
	Result += TEXT("Don't make generic small talk - speak from your personality and current situation.");

	return Result;
}
