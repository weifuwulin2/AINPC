#pragma once

#include "Controller/UtilityAIController.h"
#include "UtilityAI/EmotionMatrixConfig.h"
#include "Engine/DataTable.h"

namespace Village
{
	inline const FEmotionMatrixRow* MoodRow(const AUtilityAIController* AI)
	{
		if (!AI || !AI->EmotionMatrixTable) return nullptr;
		const FName RowName(*StaticEnum<EEmotionState>()->GetNameStringByValue(static_cast<int64>(AI->CurrentEmotion)));
		return AI->EmotionMatrixTable->FindRow<FEmotionMatrixRow>(RowName, TEXT("VillageEmotion"), false);
	}

	inline float SocialReach(const APawn* Pawn)
	{
		if (!Pawn) return 0.f;
		const auto* AI = Cast<AUtilityAIController>(Pawn->GetController());
		const auto* Row = MoodRow(AI);
		if (!Row) return 1.f;
		return FMath::Clamp(FMath::Sqrt(FMath::Max(Row->Social, 0.f)), 0.f, 1.3f);
	}
}
