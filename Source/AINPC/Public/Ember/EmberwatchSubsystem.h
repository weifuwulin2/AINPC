#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Ember/VillageLife.h"
#include "Events/EventTypes.h"
#include "EmberwatchSubsystem.generated.h"

class SWidget;
class UStaticMeshComponent;
class UPointLightComponent;

UCLASS()
class AINPC_API UEmberwatchSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
	friend class FVillageChatTest;
	friend class FVillageEmotionTest;
	friend class FVillageScheduleTest;
	friend class FVillageMealInteractionTest;
	friend class FVillageMontageTest;
public:
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;
	virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;
	bool AwaitingPerception(const APawn* Pawn) const;
	APawn* ThreatFor(const APawn* Pawn, bool& Fight) const;
	float DutyScore(const APawn* Pawn, Village::ETask Job) const;
	bool HasShift(const APawn* Pawn) const;

private:
	friend class FVillageLiveTest;
	friend class FVillageRelayTest;
	friend class UEmberRelay;
	friend class UEmberDuty;
	struct FResident
	{
		TWeakObjectPtr<APawn> Pawn;
		Village::FPerson Person;
		Village::ETask Job = Village::ETask::Rest;
		FString Name;
		FString Id;
		FString NameKey;
		FString LastAccount;
		bool bCarryingForPlayer = false;
		// The latest delivery can be passed on once per eyewitness, never by listeners.
		uint64 AidId = 0;
		bool bDisavowed = false;
		bool bCanShare = false;
		FString AidSource;
		TWeakObjectPtr<class UWidgetComponent> Health;
		TWeakObjectPtr<UStaticMeshComponent> Cargo;
		int32 Appearance = 0;
		int32 LastDiscussion = 0;
		TWeakObjectPtr<class UAction_SmartObject> Active;
		float Started = -1.f;
		float LastPosition = -1.f;
		float Played = 0.f;
		TWeakObjectPtr<APawn> Danger;
		float Caution = 0.f;
		float ListenUntil = 0.f;
		bool bStand = false;
		bool bThreatActive = false;
		TWeakObjectPtr<APawn> CompanyPartner;
		float CompanyTime = 0.f;
		bool bSettled = false;
		bool bMoving = false;
		FVector LastPositionWorld = FVector::ZeroVector;
		float OutOfSight = 10.f;
		int32 Post = 0;
		int32 Completed = 0;
		bool bWatching = false;
	};
	void RestoreResident(FResident& R);
	TArray<FResident> People;
	Village::FTown Town;
	Village::FPerson Visitor;
	const FVector Hearth{8230, 330, 0};
	const FVector Depot{8570, -810, 0};
	const FVector Seam{9270, 100, 0};
	void Discover();
	void Council();
	void PlayerWork(APawn* Player, float Step, bool& Delivery);
	void UpdateOffer(APawn* Player, float Step);
	bool MayHelp(const FResident& R, APawn* Player, float* OutWillingness = nullptr) const;
	bool TakeLoad(APawn* Helper);
	TWeakObjectPtr<APawn> Volunteer;
	FString OfferText;
	float OfferAge = 0.f;
	bool bLeavePickup = false;
	void Restore();
	void Checkpoint();
	FString SavePrefix() const;
	bool bTestSave = false;
	bool bReadOnly = false;
	bool bSaveProblem = false;
	bool bDirty = false;
	float SaveAge = 0.f;
	int32 Generation = 0;
	int32 LastDay = -1;
	UPROPERTY(Transient)
	TObjectPtr<class UVillageArchive> Archive;
	bool HasFreeMeal() const;
	bool CommitMeal(APawn* Pawn, UAction_SmartObject* Action);
	void Work(FResident& R);
	void Settle(FResident& R);
	void AddStations();
	void InstallDuties(FResident& R);
	void InstallDefense(FResident& R);
	void Company(FResident& R, float Step);
	void UpdateDanger(FResident& R, float Step);
	UFUNCTION()
	void OnResidentHit(const FEventMetadata& Data);
	FGuid IncidentSubscription;
	friend class FNativeVillageTest;
	int32 MinePlays = 0;
	int32 HarvestPlays = 0;
	int32 MealPlays = 0;
	int32 SleepPlays = 0;
	void Observe(FResident& R, APawn* Player, float Step, bool bDelivery);
	void ShareNews();
	bool KnowsAid(const FResident& R) const;
	uint64 DeliveryId = 0;
	float AidExpires = 0.f;
	bool bDeliveredFood = false;
	void Report(const FString& Event);
	void SetUpScene();
	void BuildVillage(AActor* Site);
	void MoveSun(float Hour);
	TWeakObjectPtr<class UDirectionalLightComponent> Sun;
	float SunPower = 0.f;
	const FVector Field{7520,980,0};
	struct FWheatPatch
	{
		TWeakObjectPtr<class UInstancedStaticMeshComponent> Stalks, Ears;
		float CutAt = -1000.f;
	};
	FWheatPatch WheatPatches[9];
	void CutWheat(const FVector& At);
	void GrowWheat();
	void UpdatePanel(APawn* Player, bool Night);
	FString Clock() const;
	TSharedPtr<SWidget> Panel;
	TWeakObjectPtr<UGameViewportClient> Viewport;
	TWeakObjectPtr<UPointLightComponent> Fire;
	TWeakObjectPtr<UDirectionalLightComponent> Fill;
	TWeakObjectPtr<UStaticMeshComponent> PlayerCargo;
	int32 PlayerAppearance = 0;
	void UpdateCargo(APawn* Pawn, const Village::FPerson& Person, TWeakObjectPtr<UStaticMeshComponent>& Cargo, int32& Appearance);
	TArray<TWeakObjectPtr<UStaticMeshComponent>> Flames;
	FString LastSpeech;
	FText Heading, News, Nearby;
	TArray<FString> Chronicle;
	float Elapsed = 0.f;
	float Wait = 0.f;
	float Scan = 0.f;
	float CarryTime = 0.f;
	float SpeechDelay = 0.f;
	float LastNews = -100.f;
	bool bStarted = false;
	bool bByBoard = false;
	bool bCold = false;
	bool bDark = false;
	bool bSkip = false;
};
