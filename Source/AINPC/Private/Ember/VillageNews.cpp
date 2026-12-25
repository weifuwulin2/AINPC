#include "Ember/EmberwatchSubsystem.h"
#include "Actions/Action_Attack.h"
#include "VillageEmotion.h"
#include "Actions/Action_Flee.h"
#include "Actions/Action_SmartObject.h"
#include "Components/MemoryComponent.h"
#include "Components/PersonalityComponent.h"
#include "Components/UtilityAIComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/Controller.h"
#include "Social/SocialGameplayTags.h"

bool UEmberwatchSubsystem::KnowsAid(const FResident& R) const
{
	return DeliveryId && R.AidId == DeliveryId && !R.bDisavowed && Elapsed < AidExpires;
}

void UEmberwatchSubsystem::ShareNews()
{
	// All eyewitnesses have already been recorded this tick. Do not tell a
	// witness their own news or propagate a story through a chain in one frame.
	auto Ready = [](const FResident& R)
	{
		auto* P = R.Pawn.Get();
		if (!P || !P->GetController() || R.Danger.IsValid() ||
			P->ActorHasTag("Dead") || P->ActorHasTag("Status.Dead")) return false;
		const auto* U = P->GetController()->FindComponentByClass<UUtilityAIComponent>();
		const auto* Act = U ? U->CurrentAction : nullptr;
		if (!Act) return true;
		const auto* Smart = Cast<UAction_SmartObject>(Act);
		return !Act->IsA<UAction_Attack>() && !Act->IsA<UAction_Flee>() &&
			!(Smart && Smart->GetInteractionTarget() && Smart->SmartObjectTag == AINPCTags::Interaction_Rest);
	};
	for (auto& Speaker : People)
	{
		if (!Speaker.bCanShare || !KnowsAid(Speaker) || !Ready(Speaker)) continue;
		auto* From = Speaker.Pawn.Get();
		const auto* Traits = From->GetController()->FindComponentByClass<UPersonalityComponent>();
		const float Social = Traits ? Traits->GetTraitValue(EOCEANTrait::Extraversion) : .5f;
		const float Reach = Village::SocialReach(From);
		if (Reach <= 0.f) continue;
		double Best = (240. + 180.*Social) * Reach;
		FResident* Listener = nullptr;
		for (auto& Other : People)
		{
			if (Other.AidId == DeliveryId || !Ready(Other)) continue;
			auto* To = Other.Pawn.Get();
			const double Range = From->GetDistanceTo(To);
			if (Range >= Best || !Village::CanSee(From,To)) continue;
			Best = Range;
			Listener = &Other;
		}
		if (!Listener) continue;
		Listener->AidId = DeliveryId;
		Listener->AidSource = Speaker.Name;
		Listener->bDisavowed = false;
		Listener->bCanShare = false;
		Speaker.bCanShare = false;
		const FString Line = bDeliveredFood ? TEXT("旅人给大家煮了粥。") : TEXT("旅人给炉子添了煤。");
		// Hearsay has a named source and no reputation award.
		auto* To = Listener->Pawn.Get();
		if (auto* Memory = To->GetController()->FindComponentByClass<UMemoryComponent>())
		{
			FSemanticEvent Event;
			Event.Verb = AINPCTags::Event_Global;
			Event.Instigator = From;
			Event.Target = To;
			Event.Magnitude = .35f;
			Event.Content = Speaker.Name + TEXT("告诉我，") + Line;
			Memory->CommitEvent(Event);
		}
		if (SpeechDelay <= 0.f && Speaker.OutOfSight <= 0.f)
		{
			LastSpeech = Speaker.Name + TEXT("  对") + Listener->Name + TEXT("说，") + Line;
			SpeechDelay = 3.f;
		}
		UE_LOG(LogTemp,Display,TEXT("[Village] Eyewitness %s told %s about %s"),
			*Speaker.Name,*Listener->Name,bDeliveredFood ? TEXT("food") : TEXT("fuel"));
	}
}
