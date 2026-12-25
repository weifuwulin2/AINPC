#include "CoreMinimal.h"
#include "Ember/VillageLife.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Engine/EngineTypes.h"
#include "CollisionQueryParams.h"

namespace Village
{
	bool CanSee(APawn* Observer, APawn* Visitor)
	{
		if (!Observer || !Visitor || Observer == Visitor)
		{
			return false;
		}

		UWorld* World = Observer->GetWorld();
		if (!World || Visitor->GetWorld() != World)
		{
			return false;
		}

		const FVector ObserverEye = Observer->GetPawnViewLocation();
		const FVector VisitorEye = Visitor->GetPawnViewLocation();

		FVector ToVisitor = VisitorEye - ObserverEye;
		const float DistanceSq = ToVisitor.SizeSquared();
		const float MaxRange = 1000.f; // 10m
		if (DistanceSq > FMath::Square(MaxRange) || DistanceSq <= KINDA_SMALL_NUMBER)
		{
			return false;
		}

		const FVector Forward = Observer->GetActorForwardVector().GetSafeNormal2D();
		const FVector FlatToVisitor = FVector(ToVisitor.X, ToVisitor.Y, 0.f).GetSafeNormal();
		if (!Forward.IsNearlyZero() && !FlatToVisitor.IsNearlyZero())
		{
			// Horizontal 120-degree cone => half angle 60 degrees => cos = 0.5
			const double Dot = FVector::DotProduct(Forward, FlatToVisitor);
			if (Dot < 0.5f - KINDA_SMALL_NUMBER)
			{
				return false;
			}
		}

		FCollisionQueryParams Params(SCENE_QUERY_STAT(VillageCanSee), false, Observer);
		Params.AddIgnoredActor(Visitor);
		return !World->LineTraceTestByChannel(ObserverEye, VisitorEye, ECC_Visibility, Params);
	}
}
