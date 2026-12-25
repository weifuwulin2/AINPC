#include "Components/UtilityAIComponent.h"
#include "Components/GoalComponent.h"
#include "Controller/UtilityAIController.h"
#include "UtilityAI/UNPCMentalState.h"
#include "Components/PersonalityComponent.h"
#include "Components/CognitionComponent.h"
#include "LLM/LLMCommunicator.h"
#include "Actions/Action_SmartObject.h"
#include "Actions/Action_Attack.h"
#include "Social/SocialGameplayTags.h"
#include "AINPC.h"

UUtilityAIComponent::UUtilityAIComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    // 这里的 Tick 间隔决定了 AI 反应速度，设为 0.1f (每秒10次) 可以优化性能
    PrimaryComponentTick.TickInterval = 0.2f; 
}

void UUtilityAIComponent::BeginPlay()
{
    Super::BeginPlay();

    OwnerController = Cast<AUtilityAIController>(GetOwner());
    if (!OwnerController)
    {
        UTILITY_LOG(Error, "UtilityComp must be attached to UtilityAIController!");
        return;
    }

    LoadActionsFromTable();

    // ✅ Startup Delay: Wait 1.0s before starting AI Logic to prevent initialization race conditions
    // (e.g. Leader spawning before SmartObjects are ready, or before Slaves spawn)
    SetComponentTickEnabled(false);
    
    FTimerHandle WarmupTimerHandle;
    TWeakObjectPtr<UUtilityAIComponent> WeakThis(this);
    
    if (UWorld* World = GetWorld())
    {
        World->GetTimerManager().SetTimer(WarmupTimerHandle, [WeakThis]()
        {
            if (WeakThis.IsValid())
            {
                WeakThis->SetComponentTickEnabled(true);
                // Log via the static logger macro if possible, or simple UE_LOG
                UE_LOG(LogTemp, Log, TEXT("[%s] 🧠 AI Warmup Complete (1.0s). Logic Started."), *WeakThis->GetName());
            }
        }, 1.0f, false);
    }
}

// ✅ Explicit Setter for Initialization Flow
void UUtilityAIComponent::SetProfession(FName NewProfessionID)
{
    if (CurrentProfessionID == NewProfessionID && AvailableActions.Num() > 0)
    {
        return; // Already set and loaded
    }

    CurrentProfessionID = NewProfessionID;
    UTILITY_LOG(Log, "SetProfession called: %s. Reloading actions...", *CurrentProfessionID.ToString());
    
    // Reload actions with new profession filter
    LoadActionsFromTable();
    
    // Force debug log for next tick to see why actions are scored/rejected
    bPendingDebugLog = true;
}

void UUtilityAIComponent::LoadActionsFromTable()
{
    if (!ActionDataTable) return;

    // Clear existing actions (important for re-initialization)
    StopCurrentAction();
    AvailableActions.Empty();

    static const FString ContextString(TEXT("UtilityAI Actions Load"));
    TArray<FUtilityActionConfig*> Rows;
    ActionDataTable->GetAllRows(ContextString, Rows);

    // Note: CurrentProfessionID is now set via SetProfession() by NPCDefinitionComponent
    // Fallback: If None (e.g. old blueprint setup), try to assume from Personality (Legacy)
    if (CurrentProfessionID.IsNone() && OwnerController && OwnerController->PersonalityComp)
    {
        // Warn about legacy fallback
        // UE_LOG(LogTemp, Warning, TEXT("[UtilityComp] ProfessionID not set! Falling back to PersonalityID. Please update initialization flow."));
        // CurrentProfessionID = OwnerController->PersonalityComp->PersonalityID;
    }

    UTILITY_LOG(Log, "Loading Actions for Profession: %s", *CurrentProfessionID.ToString());

    for (FUtilityActionConfig* Row : Rows)
    {
        if (Row && Row->ActionClass)
        {
            // --- 职业过滤逻辑 (Profession Filtering) ---
            // Check if NPC's profession is in the allowed list
            if (Row->RequiredProfessionIDs.Num() > 0)
            {
                if (!Row->RequiredProfessionIDs.Contains(CurrentProfessionID))
                {
                    // Build allowed list string for logging
                    FString AllowedList;
                    for (const FName& ProfID : Row->RequiredProfessionIDs)
                    {
                        if (!AllowedList.IsEmpty()) AllowedList += ", ";
                        AllowedList += ProfID.ToString();
                    }
                    
                    UTILITY_LOG(Verbose, "🚫 Skipped Action %s (Requires: [%s], Current: %s)",
                           *Row->ActionName, *AllowedList, *CurrentProfessionID.ToString());
                    continue;
                }
            }
            
            // 注意：Action 的 Outer 设为 this (Component)，方便管理生命周期
            UUtilityActionBase* NewAction = NewObject<UUtilityActionBase>(this, Row->ActionClass);
            NewAction->InitFromConfig(*Row);

            // ✅ 如果是 Action_SmartObject，传递动画配置
            // If it's Action_SmartObject, pass animation configuration
            if (UAction_SmartObject* SmartObjectAction = Cast<UAction_SmartObject>(NewAction))
            {
                SmartObjectAction->InteractionMontage = Row->InteractionMontage;
                SmartObjectAction->bLoopAnimation = Row->bLoopAnimation;
                // NOTE: ActionDuration is now loaded via InitFromConfig() for all actions
            }

            AvailableActions.Add(NewAction);
            UTILITY_LOG(Verbose, "+ Loaded Action: %s", *Row->ActionName);
        }
    }
}

bool UUtilityAIComponent::IsDecisionDue(double DistanceSq, double Now)
{
    constexpr double NearDistance = 2000.0;
    constexpr double MidDistance = 5000.0;
    constexpr double NearSq = NearDistance * NearDistance;
    constexpr double MidSq = MidDistance * MidDistance;
    constexpr double MidDelay = 0.4;
    constexpr double Tolerance = 0.001;

    if (DistanceSq <= NearSq)
    {
        NextDecisionTime = 0.0;
        return true;
    }

    // Residents can wander beyond 50 m over a full day. Keep their usual
    // mid-distance decision interval so needs and daily routines still run.
    if (DistanceSq <= MidSq || (OwnerController && OwnerController->bEvaluateResidentNeeds))
    {
        if (NextDecisionTime == 0.0)
        {
            NextDecisionTime = Now + MidDelay;
            return true;
        }

        if (Now + Tolerance >= NextDecisionTime)
        {
            NextDecisionTime = Now + MidDelay;
            return true;
        }

        return false;
    }

    NextDecisionTime = 0.0;
    return false;
}

void UUtilityAIComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    if (!OwnerController || !OwnerController->MentalState) return;
    APawn* Pawn = OwnerController->GetPawn();
    if (!IsValid(Pawn) || Pawn->ActorHasTag("Dead") || Pawn->ActorHasTag("Status.Dead"))
    {
        StopCurrentAction();
        return;
    }

    const double Now = GetWorld()->GetTimeSeconds();
    APlayerController* Player = GetWorld()->GetFirstPlayerController();
    if (Player && Player->GetPawn())
    {
        const double DistanceSq = FVector::DistSquared(Pawn->GetActorLocation(), Player->GetPawn()->GetActorLocation());
        // Never leave an active swing and its damage window frozen by distance LOD.
        if (!IsDecisionDue(DistanceSq, Now) && !Cast<UAction_Attack>(CurrentAction)) return;
    }

    // An entire short shift can fit between two staggered schedule timer callbacks.
    if (OwnerController->GoalComp) OwnerController->GoalComp->CheckSchedule();
    EvaluateAndDecide();

    // 2. 驱动当前动作 (Execute)
    if (CurrentAction)
    {
        CurrentAction->Execute(OwnerController);
    }

    // 🔍 定期打印当前动作状态（每 5 秒）
    // Periodic debug logging (every 5 seconds, per-instance)
    float CurrentTime = GetWorld()->GetTimeSeconds();
    if (CurrentTime - LastStatusLogTime > 5.0f)
    {
        if (CurrentAction)
        {
            UTILITY_LOG(Verbose, "%s - Current Action: %s",
                   *OwnerController->GetName(), *CurrentAction->ActionName);
        }
        else
        {
            UTILITY_LOG(Verbose, "%s - No Action",
                   *OwnerController->GetName());
        }
        LastStatusLogTime = CurrentTime;
        
    }
}

void UUtilityAIComponent::StopCurrentAction()
{
    if (!CurrentAction || !OwnerController) return;
    UUtilityActionBase* Previous = CurrentAction;
    CurrentAction = nullptr;
    Previous->Exit(OwnerController);
    if (GetWorld()) Previous->MarkExecutionTime(GetWorld()->GetTimeSeconds());
}

void UUtilityAIComponent::EvaluateAndDecide()
{
    // End completed or failed interactions even if the same action would win again.
    if (auto* Smart = Cast<UAction_SmartObject>(CurrentAction); Smart && Smart->IsFinished())
        StopCurrentAction();
    if (AvailableActions.IsEmpty()) { StopCurrentAction(); return; }
    if (auto* Attack = Cast<UAction_Attack>(CurrentAction); Attack && !Attack->PrepareTarget(OwnerController))
        StopCurrentAction();

    UUtilityActionBase* BestAction = nullptr;
    float BestScore = 0.0f;
    
    UUtilityActionBase* RunnerUpAction = nullptr;
    float RunnerUpScore = 0.0f;

    UNPCMentalState* State = OwnerController->MentalState;
    
    // 获取 PersonalityID 用于日志
    FString PersonalityID = "Unknown";
    if (OwnerController && OwnerController->PersonalityComp)
    {
        PersonalityID = OwnerController->PersonalityComp->PersonalityID.ToString();
    }

    // 🔍 调试：打印当前 MentalState
    // 只有在收到刺激请求时才打印，或者你也可以保留定时的 Summary
    // Only log when requested (by stimulus), or maintain periodic summary if preferred.
    // User requested "Only log calculation after stimulus", so we prioritize bPendingDebugLog.
    const bool bShouldLog = bPendingDebugLog && UE_LOG_ACTIVE(LogAINPCUtility, Verbose);
    
    // 如果想要保留偶尔的心跳日志，可以取消下面这行的注释，但 CalculateScore 的详细日志只会由 bPendingDebugLog 控制
    // if (!bShouldLog) { static float LastLog = 0; if (GetWorld()->GetTimeSeconds() - LastLog > 5.0f) { bShouldLog = true; LastLog = GetWorld()->GetTimeSeconds(); } }

    if (bShouldLog)
    {
        UTILITY_LOG(Verbose, "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
        UTILITY_LOG(Verbose, "[%s] Evaluating Actions (Count: %d) [Triggered]", *PersonalityID, AvailableActions.Num());
        
        // 显示当前正在执行的 Action
        if (CurrentAction)
        {
            UTILITY_LOG(Log, "[%s] Currently Running: %s", *PersonalityID, *CurrentAction->ActionName);
        }
        else
        {
            UTILITY_LOG(Log, "[%s] Currently Running: None", *PersonalityID);
        }
    }

    // --- 遍历打分 ---
    // Only compare native, eligible meals when a resident is critically hungry.
    const bool bHungryResident = OwnerController->bEvaluateResidentNeeds && State &&
        State->Hunger >= .85f && State->Perceived_Threat < .4f;
    UUtilityActionBase* BestEatingCandidate = nullptr;
    float BestEatingScore = 0.f;
    bool bHasThreat = false;
    float CurrentActionScore = 0.0f; // Track UNMODIFIED score of the currently active action

    for (UUtilityActionBase* Action : AvailableActions)
    {
        // 调用 Action 自身的算分逻辑
        // Pass bShouldLog (which is true if bPendingDebugLog is true) to enable detailed calculation logs
        const float Score = Action->CalculateScore(State, OwnerController, bShouldLog);
        if (!FMath::IsFinite(Score) || Score <= 0.f) continue;
        if (auto* Attack = Cast<UAction_Attack>(Action))
        {
            if (Attack != CurrentAction && !Attack->PrepareTarget(OwnerController)) continue;
        }
        else if (Action->bNeedsTarget)
        {
            auto* System = GetWorld()->GetSubsystem<UTargetSelectionSubsystem>();
            if (!System || !System->SelectTarget(OwnerController, Action->TargetContext, Action->TargetConfigOverride)) continue;
        }


        if (bHungryResident)
        {
            bHasThreat |= Action->Priority >= EActionPriority::Threat || Action->IsA<UAction_Attack>();
            if (Action->ActivityTag.MatchesTag(AINPCTags::Interaction_Eat) && Score > BestEatingScore)
            {
                BestEatingCandidate = Action;
                BestEatingScore = Score;
            }
        }

        // Capture Current Action Score (UNMODIFIED for transition logic)
        if (Action == CurrentAction)
        {
            CurrentActionScore = Score;
        }

        // 🔍 调试：只在触发时打印分数
        // Only log action scores when triggered
        if (bShouldLog)
        {
            UTILITY_LOG(Log, "  [%s|%s] Score: %.3f (BaseReward: %.2f, Considerations: %d)",
                   *PersonalityID, *Action->ActionName, Score, Action->BaseReward, Action->Considerations.Num());
        }

        // 惯性奖励 (Momentum) - REMOVED double application
        // Fix Bug #7: Inertia should only be handled in Transition logic, not here.
        // Applying it here breaks Priority selection (Low priority + Inertia > High Priority).

        // 🧠 LLM Intention is now handled inside CalculateScore() via IntentionTag (multiplicative).
        // The old additive +0.3 here was a duplicate and has been removed.

        if (Score > BestScore)
        {
            // Demote current Best to RunnerUp
            RunnerUpScore = BestScore;
            RunnerUpAction = BestAction;

            BestScore = Score;
            BestAction = Action;
        }
        else if (Score > RunnerUpScore)
        {
            // New RunnerUp found
            RunnerUpScore = Score;
            RunnerUpAction = Action;
        }
    }

    // 🧠 Report Decision Context (Conflict) to Cognition
    bool bEmergencyHungerOverride = false;
    if (BestEatingCandidate && !bHasThreat && BestAction &&
        (BestAction->Priority < EActionPriority::Needs || BestAction->ActivityTag.MatchesTag(AINPCTags::Interaction_Rest)))
    {
        RunnerUpAction = BestAction;
        RunnerUpScore = BestScore;
        BestAction = BestEatingCandidate;
        BestScore = BestEatingScore;
        bEmergencyHungerOverride = true;
    }
    if (OwnerController && BestAction && RunnerUpAction && BestScore > 0.0f)
    {
        if (UCognitionComponent* CognitionComp = OwnerController->FindComponentByClass<UCognitionComponent>())
        {
            const float ConflictMetric = bEmergencyHungerOverride ? 1.f : (BestScore - RunnerUpScore) / BestScore;
            CognitionComp->ReportDecisionContext(BestAction->ActionName, RunnerUpAction->ActionName, ConflictMetric);
        }
    }

    if (bShouldLog)
    {
        if (BestAction)
        {
            AINPC_LOG(Verbose, "[%s] 🏆 Best Action: %s (Score: %.3f)",
                   *PersonalityID, *BestAction->ActionName, BestScore);
        }
        else
        {
            UTILITY_LOG(Verbose, "[%s] No eligible action", *PersonalityID);
        }
        UE_LOG(LogTemp, Verbose, TEXT("━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"));
        // Reset the request flag
        bPendingDebugLog = false;
    }

    // --- 状态切换 ---
    // 只有当最佳动作不同于当前动作时才考虑切换
    if (!BestAction)
    {
        if (CurrentAction && CurrentActionScore <= 0.f) StopCurrentAction();
        return;
    }
    if (BestAction != CurrentAction)
    {
        // ✅ Use centralized Transition System
        // Pass CurrentActionScore
        if (!CanTransition(CurrentAction, BestAction, BestScore, CurrentActionScore))
        {
            // Transition denied - stay on current action
            return;
        }
        
        // Store old action for observation system
        UUtilityActionBase* OldAction = CurrentAction;

        // 退出旧的
        StopCurrentAction();
        CurrentAction = BestAction;
        CurrentAction->Enter(OwnerController);
        if (auto* Smart = Cast<UAction_SmartObject>(CurrentAction); Smart && Smart->IsFinished())
        {
            StopCurrentAction();
            return;
        }
        if (auto* Attack = Cast<UAction_Attack>(CurrentAction); Attack && !Attack->HasPreparedTarget())
        {
            StopCurrentAction();
            return;
        }

        // Store score for inertia comparison
        CurrentAction->LastScore = BestScore;


        // 打印切换日志
        AINPC_LOG(Log, "[%s] ✅ Switch Action: %s (Score: %.2f, Priority: %d)",
                  *PersonalityID, *CurrentAction->ActionName, BestScore, (int32)CurrentAction->Priority);

        // ✅ Broadcast Action Change (Observation System)
        // Allow other NPCs to observe this action change
        if (APawn* MyPawn = OwnerController->GetPawn())
        {
            OnActionChanged.Broadcast(MyPawn, OldAction, CurrentAction);
        }
    }
}

// =========================================================
// Transition System: CanTransition ("The Constitution")
// =========================================================
bool UUtilityAIComponent::CanTransition(UUtilityActionBase* Current, UUtilityActionBase* Candidate, float CandidateScore, float CurrentScore)
{
    if (!Candidate) return false;
    if (!Current) return true; // No current action = always allow

    UWorld* World = GetWorld();
    if (!World) return true; // Safe fallback during shutdown

    float CurrentTime = World->GetTimeSeconds();

    // Rule 0: Current Action Invalid (Score 0)
    // If current action computes to ~0 score, it implies it cannot run.
    // BUT: If current action is within its ActionDuration, don't yield —
    // the score is low because need is being satisfied, not because the action is invalid.
    if (Current->CheckExitConditions(OwnerController->MentalState, OwnerController)) return true;
    if (CurrentScore <= 0.1f && !Current->IsWithinDuration(CurrentTime))
    {
        UE_LOG(LogTemp, Log, TEXT("[Transition] Current Action %s Score is low (%.3f) - Forcing Yield to %s"),
            *Current->ActionName, CurrentScore, *Candidate->ActionName);
        return true;
    }

    // Rule 1: Commitment Lock
    // If current action is committed, only Threat+ can break it
    if (Current->IsCommitted(CurrentTime))
    {
        if (Candidate->Priority < EActionPriority::Threat)
        {
            UE_LOG(LogTemp, Log, TEXT("[Transition] Denied: %s blocked by %s Commitment (%.1fs left)"),
                   *Candidate->ActionName, *Current->ActionName,
                   Current->CommitmentTime - (CurrentTime - Current->CommitmentStartTime));
            return false;
        }
        else
        {
            UE_LOG(LogTemp, Verbose, TEXT("[Transition] ⚡ Emergency: %s(Threat+) breaks %s Commitment!"),
                   *Candidate->ActionName, *Current->ActionName);
            return true;
        }
    }

    // A valid meal can displace optional activity once the commitment has ended.
    if (OwnerController->bEvaluateResidentNeeds && (Current->Priority < EActionPriority::Needs ||
        Current->ActivityTag.MatchesTag(AINPCTags::Interaction_Rest)) &&
        Candidate->ActivityTag.MatchesTag(AINPCTags::Interaction_Eat) && OwnerController->MentalState &&
        OwnerController->MentalState->Hunger >= .85f && OwnerController->MentalState->Perceived_Threat < .4f)
        return true;

    // Rule 2: Priority-Scaled Inertia
    // Priority difference modulates the inertia threshold:
    //   - Higher priority candidate → lower threshold (easier to switch)
    //   - Same priority            → standard threshold
    //   - Lower priority candidate → higher threshold (harder to switch)
    //
    // Formula:
    //   PriorityDiff  = Candidate.Priority - Current.Priority  (positive = candidate is higher)
    //   PriorityScale = Clamp(1.0 - PriorityDiff / 20.0, 0.0, 2.0)
    //   Threshold     = CurrentScore * (1 + InertiaBonus * PriorityScale)
    //
    // Examples (InertiaBonus=1.0):
    //   Threat(50) → Work(30):  diff=+20, scale=0.0, threshold = Score * 1.0 (zero inertia)
    //   Talk(35)   → Work(30):  diff=+5,  scale=0.75, threshold = Score * 1.75
    //   Same priority:          diff=0,   scale=1.0, threshold = Score * 2.0
    //   Work(30)   → Talk(35):  diff=-5,  scale=1.25, threshold = Score * 2.25
    {
        float PriorityDiff = (float)((int32)Candidate->Priority - (int32)Current->Priority);
        float PriorityScale = FMath::Clamp(1.0f - PriorityDiff / 20.0f, 0.0f, 2.0f);
        float InertiaThreshold = CurrentScore * (1.0f + Current->InertiaBonus * PriorityScale);

        if (CandidateScore <= InertiaThreshold)
        {
            UE_LOG(LogTemp, Verbose, TEXT("[Transition] Denied: %s(P:%d, %.2f) <= %s(P:%d, %.2f * (1+%.1f*%.2f)=%.2f)"),
                   *Candidate->ActionName, (int32)Candidate->Priority, CandidateScore,
                   *Current->ActionName, (int32)Current->Priority, CurrentScore,
                   Current->InertiaBonus, PriorityScale, InertiaThreshold);
            return false;
        }

        UE_LOG(LogTemp, Log, TEXT("[Transition] Allowed: %s(P:%d, %.2f) > %s(P:%d, threshold=%.2f, scale=%.2f)"),
               *Candidate->ActionName, (int32)Candidate->Priority, CandidateScore,
               *Current->ActionName, (int32)Current->Priority, InertiaThreshold, PriorityScale);
    }

    // Rule 3: Data-Driven Exit Conditions
    return true;
}
