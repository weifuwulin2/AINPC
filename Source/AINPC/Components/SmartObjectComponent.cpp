#include "Components/SmartObjectComponent.h"
#include "Interface/SmartObjectInterface.h"
#include "Subsystems/SmartObjectManager.h"
#include "Engine/World.h"
#include "Components/ArrowComponent.h"
#include "AINPC.h"

USmartObjectComponent::USmartObjectComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	
	// Default: Single slot at actor origin
	SlotOffsets.Add(FVector::ZeroVector);
}

void USmartObjectComponent::OnRegister()
{
	Super::OnRegister();
#if WITH_EDITOR
	RefreshEditorArrows();
#endif
}

void USmartObjectComponent::BeginPlay()
{
	Super::BeginPlay();

	// ✅ Initialize Slots from configured offsets
	InitializeSlots();
	if (auto* Root = GetOwner()->GetRootComponent())
	{
		Root->TransformUpdated.AddWeakLambda(this, [this](USceneComponent*, EUpdateTransformFlags, ETeleportType)
		{
			RefreshSlotTransforms();
		});
	}

	// ✅ Auto-Register with SmartObjectManager
	if (UWorld* World = GetWorld())
	{
		if (USmartObjectManager* Manager = World->GetSubsystem<USmartObjectManager>())
		{
			if (Semantics.SocialTag.IsValid())
			{
				Manager->RegisterSmartObject(GetOwner(), Semantics.SocialTag);
				AINPC_LOG(Log, "%s registered as %s (Slots: %d)", 
					   *GetOwner()->GetName(), *Semantics.SocialTag.ToString(), Slots.Num());
			}
		}
	}
}

void USmartObjectComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (auto* Root = GetOwner() ? GetOwner()->GetRootComponent() : nullptr)
		Root->TransformUpdated.RemoveAll(this);
	// ✅ Auto-Unregister
	if (UWorld* World = GetWorld())
	{
		if (USmartObjectManager* Manager = World->GetSubsystem<USmartObjectManager>())
		{
			if (Semantics.SocialTag.IsValid())
			{
				Manager->UnregisterSmartObject(GetOwner(), Semantics.SocialTag);
			}
		}
	}

	Super::EndPlay(EndPlayReason);
}

void USmartObjectComponent::InitializeSlots()
{
	Slots.Empty();

	AActor* Owner = GetOwner();
	if (!Owner) return;

	Slots.SetNum(FMath::Max(1, SlotOffsets.Num()));
	RefreshSlotTransforms();
}

void USmartObjectComponent::RefreshSlotTransforms()
{
	const AActor* Owner = GetOwner();
	if (!Owner) return;
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		const FVector Local = SlotOffsets.IsValidIndex(Index) ? SlotOffsets[Index] : FVector::ZeroVector;
		Slots[Index].Location = Owner->GetActorTransform().TransformPosition(Local);
		Slots[Index].Rotation = Owner->GetActorRotation();
	}
}

#if WITH_EDITOR
void USmartObjectComponent::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	RefreshEditorArrows();
}

void USmartObjectComponent::RefreshEditorArrows()
{
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->GetRootComponent()) return;

	// Clear existing arrows
	for (UArrowComponent* Arrow : DebugArrows)
	{
		if (Arrow) Arrow->DestroyComponent();
	}
	DebugArrows.Empty();

	// Create arrow per SlotOffset (local space)
	for (int32 i = 0; i < SlotOffsets.Num(); ++i)
	{
		UArrowComponent* Arrow = NewObject<UArrowComponent>(Owner);
		if (Arrow)
		{
			Arrow->SetupAttachment(Owner->GetRootComponent());
			Arrow->SetRelativeLocation(SlotOffsets[i]);
			Arrow->SetArrowColor(FLinearColor::Green);
			Arrow->ArrowSize = 0.75f;
			Arrow->ArrowLength = 60.0f;
			Arrow->bIsEditorOnly = true;
			Arrow->SetHiddenInGame(true);
			Arrow->RegisterComponent();
			DebugArrows.Add(Arrow);
		}
	}
}
#endif

FVector USmartObjectComponent::GetInteractionLocation(int32 SlotIndex) const
{
	if (Slots.IsValidIndex(SlotIndex))
	{
		return Slots[SlotIndex].Location;
	}

	// Fallback to actor location
	if (const AActor* Owner = GetOwner())
	{
		return Owner->GetActorLocation();
	}
	return FVector::ZeroVector;
}

int32 USmartObjectComponent::TryReserveSlot(AActor* Reserver)
{
	if (!IsValid(Reserver)) return INDEX_NONE;
	int32 Nearest = INDEX_NONE;
	double BestDistance = TNumericLimits<double>::Max();
	for (int32 i = 0; i < Slots.Num(); ++i)
	{
		if (Slots[i].bIsReserved && Slots[i].Reserver == Reserver) return i;
		if (IsValid(GetSlotReserver(i))) continue;
		const double D = FVector::DistSquared(Reserver->GetActorLocation(), Slots[i].Location);
		if (D < BestDistance)
		{
			BestDistance = D;
			Nearest = i;
		}
	}
	if (Nearest != INDEX_NONE)
	{
		Slots[Nearest].bIsReserved = true;
		Slots[Nearest].Reserver = Reserver;
	}
	return Nearest;
}

void USmartObjectComponent::ReleaseSlot(int32 SlotIndex, AActor* Reserver)
{
	if (!Slots.IsValidIndex(SlotIndex)) return;

	// Only the reserver (or nullptr for force-release) can release
	if (Reserver == nullptr || Slots[SlotIndex].Reserver == Reserver)
	{
		AINPC_LOG(Log, "%s: Slot %d released by %s", 
			   *GetOwner()->GetName(), SlotIndex, 
			   Slots[SlotIndex].Reserver ? *Slots[SlotIndex].Reserver->GetName() : TEXT("Force"));

		Slots[SlotIndex].bIsReserved = false;
		Slots[SlotIndex].Reserver = nullptr;
	}
}

bool USmartObjectComponent::HasAvailableSlot() const
{
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
		if (!GetSlotReserver(Index)) return true;
	return false;
}

AActor* USmartObjectComponent::GetSlotReserver(int32 SlotIndex) const
{
	if (!Slots.IsValidIndex(SlotIndex) || !Slots[SlotIndex].bIsReserved) return nullptr;
	AActor* Actor = Slots[SlotIndex].Reserver;
	return IsValid(Actor) && !Actor->ActorHasTag("Dead") && !Actor->ActorHasTag("Status.Dead") ? Actor : nullptr;
}

void USmartObjectComponent::GetAffordances_Implementation(TMap<FString, float>& OutAffordances)
{
	const FString Key = Semantics.SocialTag.IsValid() ? Semantics.SocialTag.ToString() : TEXT("None");
	OutAffordances.Add(Key, Semantics.Intensity);
}

bool USmartObjectComponent::Interact_Implementation(AActor* User)
{
	return true;
}
