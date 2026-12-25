#include "Components/MetabolismComponent.h"
#include "Controller/UtilityAIController.h"
#include "UtilityAI/UNPCMentalState.h"
#include "Components/MemoryComponent.h"
#include "Components/CognitionComponent.h"
#include "Components/PersonalityComponent.h"
#include "Components/EmotionDisplayComponent.h"
#include "Components/UtilityAIComponent.h"
#include "Base/UtilityActionBase.h"
#include "UtilityAI/EmotionEvaluator.h"
#include "UtilityAI/MentalStateInterpolation.h"
#include "GameplayTagContainer.h"
#include "AINPC.h"

UMetabolismComponent::UMetabolismComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
    // 确保在 CognitionComponent 之后运行，这样我们是在修改"已插值"后的值
    PrimaryComponentTick.TickGroup = TG_PrePhysics; 
}

void UMetabolismComponent::BeginPlay()
{
	Super::BeginPlay();

    //尝试获取 Controller
    if (AActor* Owner = GetOwner())
    {
        if (AUtilityAIController* Controller = Cast<AUtilityAIController>(Owner))
        {
            CachedController = Controller;
        }
        else if (APawn* Pawn = Cast<APawn>(Owner))
        {
            CachedController = Cast<AUtilityAIController>(Pawn->GetController());
        }
    }

    if (CachedController)
    {
        AINPC_LOG(Log, "Component initialized for %s", *CachedController->GetName());
    }
    else
    {
        AINPC_LOG_WARNING("⚠️ Could not find UtilityAIController! Metabolism will not work.");
    }
}

UNPCMentalState* UMetabolismComponent::GetMentalState() const
{
    if (CachedController)
    {
        return CachedController->MentalState;
    }
    return nullptr;
}

void UMetabolismComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    UNPCMentalState* State = GetMentalState();
    if (!State) return;

    // 获取 Interpolator (我们需要检查是否有来自 LLM 的活跃目标)
    UMentalStateInterpolator* Interpolator = nullptr;
    if (CachedController && CachedController->CognitionComp)
    {
        Interpolator = CachedController->CognitionComp->Interpolator;
    }

    // === 1. 生理需求 (时间流逝导致需求增加) ===
    // Physiological needs (Time passing increases needs)
    // ✅ NEW: Skip increasing a need if the NPC is currently satisfying it
    
    // A village day lasts 48 minutes. Scale passive needs only, preserving authored
    // differences between NPCs and the real-time pace of actions, mood and threat.
    const bool bResident = CachedController && CachedController->bEvaluateResidentNeeds;
    const float HungerSeconds = DeltaTime * (bResident ? .25f : 1.f);
    const float FatigueSeconds = DeltaTime * (bResident ? .15f : 1.f);
    const float SocialSeconds = DeltaTime * (bResident ? .2f : 1.f);

    // Get current ActivityTag from UtilityAIComponent
    FGameplayTag CurrentActivityTag;
    if (CachedController && CachedController->UtilityComp && CachedController->UtilityComp->CurrentAction)
    {
        CurrentActivityTag = CachedController->UtilityComp->CurrentAction->ActivityTag;
    }

    // 饥饿 (Hunger = 饥饿度，时间流逝增加饥饿度)
    // Skip if currently eating
    if (!CurrentActivityTag.MatchesTag(FGameplayTag::RequestGameplayTag("Interaction.Eat")))
    {
        State->Hunger = FMath::Clamp(State->Hunger + (HungerRate * HungerSeconds), 0.0f, 1.0f);
    }
    
    // 疲劳 (Fatigue = 疲劳度，时间流逝增加疲劳度)
    // Skip if currently resting/sleeping
    if (!CurrentActivityTag.MatchesTag(FGameplayTag::RequestGameplayTag("Interaction.Rest")))
    {
        State->Fatigue = FMath::Clamp(State->Fatigue + (EnergyRate * FatigueSeconds), 0.0f, 1.0f);
    }
    
    // 无聊 (Boredom = 缺乏刺激，时间流逝增加无聊感)
    // Skip if currently working (any Work.* activity)
    if (!CurrentActivityTag.MatchesTag(FGameplayTag::RequestGameplayTag("Interaction.Work")))
    {
        State->Boredom = FMath::Clamp(State->Boredom + (BoredomRate * SocialSeconds), 0.0f, 1.0f);
    }
    
    // 孤独 (Loneliness = 缺乏社交，时间流逝增加孤独感)
    // Skip if currently socializing (Talk/Social)
    if (!CurrentActivityTag.MatchesTag(FGameplayTag::RequestGameplayTag("Interaction.Social")))
    {
        State->Loneliness = FMath::Clamp(State->Loneliness + (LonelinessRate * SocialSeconds), 0.0f, 1.0f);
    }

    // 🔍 调试日志：每 5 秒打印一次状态
    // Debug logging: Print status every 5 seconds
    float CurrentTime = GetWorld()->GetTimeSeconds();
    if (CurrentTime - LastDebugLogTime > 5.0f)
    {
        AINPC_LOG(Warning, "%s - Hg:%.2f Ft:%.2f Bd:%.2f Ln:%.2f", 
               *CachedController->GetName(), State->Hunger, State->Fatigue, State->Boredom, State->Loneliness);
#if WITH_DEV_AUTOMATION_TESTS
        if (CachedController->bEvaluateResidentNeeds && FParse::Param(FCommandLine::Get(),TEXT("EmberwatchQA")))
        {
            const auto* U = CachedController->UtilityComp;
            UE_LOG(LogTemp,Log,TEXT("NeedsQA %s %s mood=%s hunger=%.2f loneliness=%.2f action=%s"),
                *CachedController->GetName(), *GetNameSafe(CachedController->GetPawn()),
                *UEnum::GetValueAsString(CachedController->CurrentEmotion), State->Hunger, State->Loneliness,
                U && U->CurrentAction ? *U->CurrentAction->ActionName : TEXT("None"));
        }
#endif
        LastDebugLogTime = CurrentTime;
        
    }


    // === 2. 情绪冷却与平滑过渡 (Cool Down & Smooth Transition) ===
    // 负责将当前状态平滑过渡到 LLM 设定的目标值（向上增长或向下衰减）
    // Responsible for smoothly transitioning current state to LLM's target value (growth or decay)

    auto ApplyStateTransition = [&](float& CurrentValue, const FString& VariableName, float DecayRate)
    {
        float TargetValue = 0.0f;
        if (Interpolator)
        {
            TargetValue = Interpolator->GetTargetValue(VariableName);
        }

        // 修正后的逻辑：
        // 1. 只有当目标值 > 当前值时（新的刺激），才去追赶目标。
        // 2. 否则（没有刺激，或者刺激比当前状态弱），就自然向 0 衰减。
        // This fixes the "stuck at high value" or "decay too fast" issue.
        
        if (TargetValue > CurrentValue)
        {
            // 上升期：极速追赶目标 (Reaction)
            // Rising: Rush to target instantly
            CurrentValue = FMath::FInterpTo(CurrentValue, TargetValue, DeltaTime, 10.0f);
        }
        else
        {
            // 下降期：忽略那个可能还卡在高位的 Target，直接向 0 衰减 (Recovery)
            // Falling: Ignore stale target, decay naturally to 0.0
            CurrentValue = FMath::FInterpTo(CurrentValue, 0.0f, DeltaTime, DecayRate);
        }
    };

    // 屈辱 (Indignity) -> 愤怒
    ApplyStateTransition(State->Indignity, TEXT("Indignity"), EmotionalDecayRate);

    // 威胁感 (Perceived_Threat) - 消失得比较快，因为如果没有持续威胁，你就安全了
    ApplyStateTransition(State->Perceived_Threat, TEXT("Perceived_Threat"), ThreatDecayRate);

    // ✅ CHECK SAFETY RESTORATION
    // 检查安全恢复：如果威胁从高降到低，清理敌对记忆
    // Check Safety Restoration: If threat drops from high to low, clean up hostile memories
    if (State->Perceived_Threat > 0.4f)
    {
        bWasThreatened = true;
    }
    else if (bWasThreatened && State->Perceived_Threat < 0.1f)
    {
        // Safe again! Resolve hostile memories on the Controller's MemoryComponent
        // ✅ FIX: MemoryComponent is on Controller, not Pawn
        if (CachedController)
        {
             if (UMemoryComponent* MemComp = CachedController->FindComponentByClass<UMemoryComponent>())
             {
                 MemComp->MarkAllHostileMemoriesResolved();
                 AINPC_LOG(Log, "🕊️ Safety restored - hostile memories marked as resolved");
             }
        }
        bWasThreatened = false;
    }

    // Explicit replies retain the existing decay. Re-evaluate local needs on that same cadence.
    const float EmotionDecayTime = GetWorld()->GetTimeSeconds();
    if (EmotionDecayTime - LastEmotionDecayTime > 5.0f)
    {
        LastEmotionDecayTime = EmotionDecayTime;

        if (CachedController && CachedController->bEvaluateResidentNeeds && !CachedController->bExplicitMood)
        {
            CachedController->RefreshResidentEmotion();
        }
        else if (State->CurrentEmotionScore > 0.0f)
        {
            // 衰减情绪分数
            float OldScore = State->CurrentEmotionScore;
            State->CurrentEmotionScore -= 0.2f;
            State->CurrentEmotionScore = FMath::Max(State->CurrentEmotionScore, 0.0f);

            AINPC_LOG(Warning, "🎭 Emotion Score Decay: %.2f -> %.2f", OldScore, State->CurrentEmotionScore);

            // 当分数降到阈值以下，变回 Neutral
            if (State->CurrentEmotionScore < 0.3f && State->CurrentEmotion != EEmotionState::Neutral)
            {
                if (CachedController && CachedController->bEvaluateResidentNeeds)
                {
                    CachedController->bExplicitMood = false;
                    CachedController->RefreshResidentEmotion();
                }
                else
                {
                    AINPC_LOG(Warning, "🎭 Emotion Score %.2f < 0.3, resetting to Neutral",
                           State->CurrentEmotionScore);

                    State->CurrentEmotion = EEmotionState::Neutral;
                    if (CachedController)
                    {
                        CachedController->CurrentEmotion = EEmotionState::Neutral;
                        if (CachedController->EmotionDisplayComp)
                        {
                            CachedController->EmotionDisplayComp->ShowEmotion("Neutral");
                        }
                    }
                }
            }
        }
    }

    // === 4. 长期状态 (Long-term States) ===
    // Trust, Social_Status, Loneliness, Duty_Urgency
    // 这些属性通常具有高惯性，完全由 LLM 控制。
}
