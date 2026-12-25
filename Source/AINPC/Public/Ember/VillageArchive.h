#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "VillageArchive.generated.h"

USTRUCT()
struct FVillageRecord
{
	GENERATED_BODY()
	UPROPERTY() FString Id;
	UPROPERTY() FString NameKey;
	UPROPERTY() FString Name;
	UPROPERTY() FString LastAccount;
	UPROPERTY() int32 Post = 0;
	UPROPERTY() int32 Role = 0;
	UPROPERTY() int32 Ore = 0;
	UPROPERTY() int32 Fuel = 0;
	UPROPERTY() int32 Grain = 0;
	UPROPERTY() float Hunger = 0.f;
	UPROPERTY() float Fatigue = 0.f;
	UPROPERTY() int32 Trust = 0;
	UPROPERTY() bool bCarryingForPlayer = false;
	UPROPERTY() float PlayerAttitude = -1.f;
	UPROPERTY() int32 Work = 0;
	UPROPERTY() int32 Visits = 0;
	UPROPERTY() int32 Voted = 0;
	UPROPERTY() FVector Position = FVector::ZeroVector;
};

UCLASS()
class UVillageArchive : public USaveGame
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Version = 0;
	UPROPERTY() int32 Generation = 0;
	UPROPERTY() int32 Day = 0;
	UPROPERTY() float Hour = 0.f;
	UPROPERTY() int32 LastDay = 0;
	UPROPERTY() int32 PlayerFuel = 0;
	UPROPERTY() int32 PlayerGrain = 0;
	UPROPERTY() int32 Ore = 0;
	UPROPERTY() int32 Fuel = 0;
	UPROPERTY() int32 Mined = 0;
	UPROPERTY() int32 Sold = 0;
	UPROPERTY() int32 Forged = 0;
	UPROPERTY() int32 Burned = 0;
	UPROPERTY() int32 Meals = 0;
	UPROPERTY() int32 Cooked = 0;
	UPROPERTY() int32 Eaten = 0;
	UPROPERTY() int32 Harvested = 0;
	UPROPERTY() int32 Leader = 0;
	UPROPERTY() int32 PriorLeader = 0;
	UPROPERTY() int32 Elections = 0;
	UPROPERTY() float Heat = 0.f;
	UPROPERTY() bool bRation = false;
	UPROPERTY() TArray<FVillageRecord> People;
	UPROPERTY() TArray<FString> History;
	bool Valid() const;
};
