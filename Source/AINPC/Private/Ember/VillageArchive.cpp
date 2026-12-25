#include "Ember/VillageArchive.h"
#include "Controller/UtilityAIController.h"
#include "UtilityAI/UNPCMentalState.h"
#include "Ember/EmberwatchSubsystem.h"
#include "Subsystems/TimeManager.h"
#include "Components/NPCDefinitionComponent.h"
#include "Components/FactionReputationComponent.h"
#include "GameFramework/Pawn.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"

bool UVillageArchive::Valid() const
{
	if (Version != 1 || Generation <= 0 || Generation >= MAX_int32-1 || Day < 0 || LastDay < 0 || LastDay > Day ||
		!FMath::IsFinite(Hour) || Hour < 0 || Hour >= 24 || !FMath::IsFinite(Heat) || Heat < 0 || Heat > 100 ||
		People.Num() != 8 || History.Num() > 48 || Ore < 0 || Ore > 6 || Fuel < 0 || Fuel > 4 || Meals < 0 || Meals > 12 ||
		Leader < 0 || Leader > 2 || PriorLeader < 0 || PriorLeader > 2 || Elections < 0 ||
		PlayerFuel < 0 || PlayerGrain < 0 || PlayerFuel > 1 || PlayerGrain > 1 || PlayerFuel + PlayerGrain > 1) return false;
	for (int32 N : {Mined,Sold,Forged,Burned,Cooked,Eaten,Harvested}) if (N < 0 || N > 100000000) return false;
	int32 Bags = PlayerFuel, Loads = 0, Bundles = PlayerGrain;
	TSet<FString> Seen;
	for (const auto& R : People)
	{
		if (Seen.Contains(R.Id) || R.Id.IsEmpty() || R.Name.IsEmpty() || R.Role < 0 || R.Role > 4 ||
			R.Ore < 0 || R.Fuel < 0 || R.Grain < 0 || R.Ore > 1 || R.Fuel > 1 || R.Grain > 1 || R.Ore+R.Fuel+R.Grain > 1 ||
			!FMath::IsFinite(R.Hunger) || R.Hunger < 0 || R.Hunger > 1 || !FMath::IsFinite(R.Fatigue) || R.Fatigue < 0 || R.Fatigue > 1 ||
			!FMath::IsFinite(R.PlayerAttitude) || (R.PlayerAttitude != -1.f && (R.PlayerAttitude < 0.f || R.PlayerAttitude > 100.f)) ||
			R.Trust < 0 || R.Trust > 10 || R.Post < 0 || R.Work < 0 || R.Visits < 0 || R.Position.ContainsNaN()) return false;
		if (R.bCarryingForPlayer && R.Fuel + R.Grain != 1) return false;
		Seen.Add(R.Id);
		Bags += R.Fuel;
		Loads += R.Ore;
		Bundles += R.Grain;
	}
	return Mined == Sold + Loads && Sold == Ore + Forged && 1 + Forged == Fuel + Bags + Burned &&
		Harvested == Cooked + Bundles && 4 + 3*Cooked == Meals + Eaten;
}

FString UEmberwatchSubsystem::SavePrefix() const
{
#if WITH_DEV_AUTOMATION_TESTS
	if (FParse::Param(FCommandLine::Get(),TEXT("EmberwatchQA")) ||
		FString(FCommandLine::Get()).Contains(TEXT("Automation RunTests")))
	{
		FString Pair;
		if (FParse::Value(FCommandLine::Get(), TEXT("VillagePair="), Pair) && Pair.Len() == 16 && Pair.IsNumeric())
			return TEXT("Village_Test_Pair_") + Pair;
		static const FString Test = TEXT("Village_Test_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		return Test;
	}
#endif
	return GetWorld()->WorldType == EWorldType::PIE ? TEXT("Emberwatch_PIE_Society") : TEXT("Emberwatch_Society");
}

void UEmberwatchSubsystem::Restore()
{
	Archive = nullptr;
	bool Exists = false;
	for (const TCHAR* End : {TEXT("_A"),TEXT("_B")})
	{
		const FString Slot = SavePrefix() + End;
		if (!UGameplayStatics::DoesSaveGameExist(Slot,0)) continue;
		Exists = true;
		auto* Data = Cast<UVillageArchive>(UGameplayStatics::LoadGameFromSlot(Slot,0));
		if (Data && Data->Valid() && (!Archive || Data->Generation > Archive->Generation)) Archive = Data;
	}
	bReadOnly = Exists && !Archive;
	if (!Archive) return;
	auto* Data = Archive.Get();
	Generation = Data->Generation;
	LastDay = Data->LastDay;
	GetWorld()->GetGameInstance()->GetSubsystem<UTimeManager>()->ResumeClock(Data->Day,Data->Hour);
	Visitor.Fuel = Data->PlayerFuel;
	Visitor.Grain = Data->PlayerGrain;
	Chronicle = Data->History;
	LastNews = Elapsed;
	Town.Ore = Data->Ore;
	Town.Fuel = Data->Fuel;
	Town.Mined = Data->Mined;
	Town.Sold = Data->Sold;
	Town.Forged = Data->Forged;
	Town.Burned = Data->Burned;
	Town.Meals = Data->Meals;
	Town.Cooked = Data->Cooked;
	Town.Eaten = Data->Eaten;
	Town.Harvested = Data->Harvested;
	Town.Leader = Data->Leader;
	Town.PriorLeader = Data->PriorLeader;
	Town.Elections = Data->Elections;
	Town.Heat = Data->Heat;
	Town.bRation = Data->bRation;
	bDark = Data->Hour < 6 || Data->Hour >= 18;
	bCold = Town.Heat < 30;
	UE_LOG(LogTemp,Display,TEXT("[Village] restored generation %d day %d"),Generation,Data->Day);
}

void UEmberwatchSubsystem::RestoreResident(FResident& R)
{
	if (!Archive) return;
	auto* Saved = Archive->People.FindByPredicate([&R](const auto& Entry){ return Entry.Id == R.Id; });
	if (!Saved || Saved->Role != int32(R.Person.Role)) { bReadOnly = true; return; }
	R.Name = Saved->Name;
	R.NameKey = Saved->NameKey;
	R.Post = Saved->Post;
	R.LastAccount = Saved->LastAccount;
	R.Person.Ore = Saved->Ore;
	R.Person.Fuel = Saved->Fuel;
	R.Person.Grain = Saved->Grain;
	R.Person.Hunger = Saved->Hunger;
	R.Person.Fatigue = Saved->Fatigue;
	R.Person.Trust = Saved->Trust;
	R.bCarryingForPlayer = Saved->bCarryingForPlayer;
	R.Person.Work = Saved->Work;
	R.Person.Visits = Saved->Visits;
	R.Person.Voted = Saved->Voted;

	auto* Pawn = R.Pawn.Get();
	if (auto* Def = Pawn->FindComponentByClass<UNPCDefinitionComponent>())
		Def->SetNameIDOverride(FName(*R.NameKey));
	if (Saved->Position.Z > 30 && Saved->Position.Z < 500 && FVector::Dist2D(Saved->Position,Hearth) < 7000)
		Pawn->TeleportTo(Saved->Position,Pawn->GetActorRotation());
	auto* Rep = Pawn->FindComponentByClass<UFactionReputationComponent>();
	auto* Player = UGameplayStatics::GetPlayerPawn(GetWorld(),0);
	if (Rep && Player && (Saved->PlayerAttitude >= 0 || R.Person.Trust > 0))
	{
		const auto* Current = Rep->PersonalReputations.Find(Player);
		const float Before = Current ? *Current : Rep->GetAttitudeTowards(Player);
		// Legacy slots only stored the number of witnessed contributions.
		const float Desired = Saved->PlayerAttitude >= 0 ? Saved->PlayerAttitude : FMath::Min(100.f,50.f + R.Person.Trust*5.f);
		if (!FMath::IsNearlyEqual(Before,Desired)) Rep->ModifyReputation(Player,Desired - Before);
	}
}

void UEmberwatchSubsystem::Checkpoint()
{
	SaveAge = 0.f;
	if (bReadOnly || People.Num() != 8 || !GetWorld()->GetGameInstance()) return;
#if WITH_DEV_AUTOMATION_TESTS
	if (SavePrefix().StartsWith(TEXT("Village_Test_")) && !bTestSave) return;
#endif
	auto* Time = GetWorld()->GetGameInstance()->GetSubsystem<UTimeManager>();
	if (!Time) return;
	auto* Data = NewObject<UVillageArchive>();
	Data->Version = 1;
	Data->Generation = Generation + 1;
	Data->Day = Time->GetCurrentDay();
	Data->Hour = Time->GetCurrentHour();
	Data->LastDay = LastDay;
	Data->PlayerFuel = Visitor.Fuel;
	Data->PlayerGrain = Visitor.Grain;
	Data->History = Chronicle;
	Data->Ore = Town.Ore;
	Data->Fuel = Town.Fuel;
	Data->Mined = Town.Mined;
	Data->Sold = Town.Sold;
	Data->Forged = Town.Forged;
	Data->Burned = Town.Burned;
	Data->Meals = Town.Meals;
	Data->Cooked = Town.Cooked;
	Data->Eaten = Town.Eaten;
	Data->Harvested = Town.Harvested;
	Data->Leader = Town.Leader;
	Data->PriorLeader = Town.PriorLeader;
	Data->Elections = Town.Elections;
	Data->Heat = Town.Heat;
	Data->bRation = Town.bRation;
	for (const auto& R : People)
	{
		if (!R.Pawn.IsValid()) return;
		auto& Saved = Data->People.AddDefaulted_GetRef();
		Saved.Id = R.Id;
		Saved.Name = R.Name;
		Saved.NameKey = R.NameKey;
		Saved.Post = R.Post;
		Saved.Role = int32(R.Person.Role);
		Saved.Position = R.Pawn->GetActorLocation();
		Saved.LastAccount = R.LastAccount;
		Saved.Ore = R.Person.Ore;
		Saved.Fuel = R.Person.Fuel;
		Saved.Grain = R.Person.Grain;
		// A serving and its first recovery can commit between two village updates.
		const auto* Owner = R.Pawn.IsValid() ? Cast<AUtilityAIController>(R.Pawn->GetController()) : nullptr;
		Saved.Hunger = Owner && Owner->MentalState ? Owner->MentalState->Hunger : R.Person.Hunger;
		Saved.Fatigue = R.Person.Fatigue;
		Saved.Trust = R.Person.Trust;
		Saved.bCarryingForPlayer = R.bCarryingForPlayer;
		if (auto* Rep = R.Pawn->FindComponentByClass<UFactionReputationComponent>())
			if (auto* Player = UGameplayStatics::GetPlayerPawn(GetWorld(),0))
				if (const auto* Value = Rep->PersonalReputations.Find(Player)) Saved.PlayerAttitude = *Value;
		Saved.Work = R.Person.Work;
		Saved.Visits = R.Person.Visits;
		Saved.Voted = R.Person.Voted;
	}
	const FString Slot = SavePrefix() + (Data->Generation % 2 ? TEXT("_A") : TEXT("_B"));
	bSaveProblem = !Data->Valid() || !UGameplayStatics::SaveGameToSlot(Data,Slot,0);
	if (!bSaveProblem)
	{
		Generation = Data->Generation;
		bDirty = false;
		Archive = Data;
	}
}
