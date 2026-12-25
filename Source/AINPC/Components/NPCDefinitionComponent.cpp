#include "Components/NPCDefinitionComponent.h"
#include "Components/UtilityAIComponent.h"
#include "Components/PersonalityComponent.h"
#include "Components/FactionReputationComponent.h"
#include "Components/GoalComponent.h"
#include "AIController.h"
#include "AINPC.h"
#include "Subsystems/NPCVillageSubsystem.h"

UNPCDefinitionComponent::UNPCDefinitionComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	
	// Default IDs
	PersonalityID = NAME_None;
	ProfessionID = NAME_None;
	SocialProfileID = NAME_None;
	
	NameID = NAME_None;
	PastEventID = NAME_None;
	FactionID = NAME_None;
	VillageID = NAME_None;
	DefinitionTemplateID = NAME_None;
}

void UNPCDefinitionComponent::LoadFromTemplate()
{
	// If no template specified, skip
	if (DefinitionTemplateID.IsNone() || !DefinitionTable)
	{
		return;
	}

	// Find the row in DT_NPCDefinitions
	FString ContextString = TEXT("NPCDefinition_LoadFromTemplate");
	const FNPCDefinitionRow* Row = DefinitionTable->FindRow<FNPCDefinitionRow>(DefinitionTemplateID, ContextString);
	
	if (!Row)
	{
		AINPC_LOG_WARNING("Failed to find template '%s' in DefinitionTable!", *DefinitionTemplateID.ToString());
		return;
	}

	// Auto-populate properties from template
	PersonalityID = Row->PersonalityID;
	ProfessionID = Row->ProfessionID;
	FactionID = Row->FactionID;
	VillageID = Row->VillageID;

	AINPC_LOG(Log, "Loaded NPC Definition from template '%s': Personality=%s, Profession=%s, Faction=%s, Village=%s",
		*DefinitionTemplateID.ToString(),
		*PersonalityID.ToString(),
		*ProfessionID.ToString(),
		*FactionID.ToString(),
		*VillageID.ToString());
}

void UNPCDefinitionComponent::RandomizeModularIdentity()
{
	// Randomize Name if not set
	if (NameID.IsNone() && NameTable)
	{
		TArray<FName> RowNames = NameTable->GetRowNames();
		if (RowNames.Num() > 0)
		{
			int32 RandomIndex = FMath::RandRange(0, RowNames.Num() - 1);
			NameID = RowNames[RandomIndex];
			AINPC_LOG(Log, "Randomized NameID: %s", *NameID.ToString());
		}
	}

	// Randomize Social Profile/Backstory if not set
	if (SocialProfileID.IsNone() && SocialProfileTable)
	{
		TArray<FName> RowNames = SocialProfileTable->GetRowNames();
		if (RowNames.Num() > 0)
		{
			int32 RandomIndex = FMath::RandRange(0, RowNames.Num() - 1);
			SocialProfileID = RowNames[RandomIndex];
			AINPC_LOG(Log, "Randomized SocialProfileID: %s", *SocialProfileID.ToString());
		}
	}

	// Randomize Past Event if not set
	if (PastEventID.IsNone() && PastEventTable)
	{
		TArray<FName> RowNames = PastEventTable->GetRowNames();
		if (RowNames.Num() > 0)
		{
			int32 RandomIndex = FMath::RandRange(0, RowNames.Num() - 1);
			PastEventID = RowNames[RandomIndex];
			AINPC_LOG(Log, "Randomized PastEventID: %s", *PastEventID.ToString());
		}
	}
}

bool UNPCDefinitionComponent::GetSocialProfileDef(FSocialProfileDef& OutDef) const
{
	if (SocialProfileID.IsNone() || !SocialProfileTable) return false;
	const FSocialProfileDef* Row = SocialProfileTable->FindRow<FSocialProfileDef>(SocialProfileID, TEXT("NPCDefinition_GetSocialProfileDef"));
	if (!Row) return false;
	OutDef = *Row;
	return true;
}

FString UNPCDefinitionComponent::GetDisplayName() const
{
	FString FinalName = "";

	// 1. Base Name (First + Last)
	FNPCNameDef NameDef;
	if (GetNameDef(NameDef))
	{
		FinalName = NameDef.FirstName;
		if (!NameDef.Surname.IsEmpty())
		{
			FinalName += " " + NameDef.Surname;
		}
	}

	// Fallback Base Name if no custom name
	if (FinalName.IsEmpty())
	{
		// Try Object Name as base if really nothing else? 
		// Or maybe Faction generic name?
		if (FactionID.ToString().Contains("Zombie")) FinalName = "Zombie";
		else FinalName = "Citizen";
	}

	// 2. Append Identity Details (Profession + Personality)
	TArray<FString> ExtraDetails;

	if (!ProfessionID.IsNone() && ProfessionID != TEXT("None"))
	{
		ExtraDetails.Add(ProfessionID.ToString());
	}
	
	if (!PersonalityID.IsNone() && PersonalityID != TEXT("None") && PersonalityID != TEXT("Default"))
	{
		ExtraDetails.Add(PersonalityID.ToString());
	}

	// 3. Combine
	if (ExtraDetails.Num() > 0)
	{
		FString DetailsStr = FString::Join(ExtraDetails, TEXT(", "));
		FinalName += FString::Printf(TEXT(" (%s)"), *DetailsStr);
	}

	return FinalName;
}

bool UNPCDefinitionComponent::GetNameDef(FNPCNameDef& OutDef) const
{
	if (NameID.IsNone() || !NameTable) return false;
	const FNPCNameDef* Row = NameTable->FindRow<FNPCNameDef>(NameID, TEXT("NPCDefinition_GetNameDef"));
	if (!Row) return false;
	OutDef = *Row;
	return true;
}

bool UNPCDefinitionComponent::GetPastEventDef(FPastEventDef& OutDef) const
{
	if (PastEventID.IsNone() || !PastEventTable) return false;
	const FPastEventDef* Row = PastEventTable->FindRow<FPastEventDef>(PastEventID, TEXT("NPCDefinition_GetPastEventDef"));
	if (!Row) return false;
	OutDef = *Row;
	return true;
}

FGuid UNPCDefinitionComponent::GetOrCreateNPCID()
{
	if (!PersistentNPCID.IsValid())
	{
		AActor* Owner = GetOwner();
		PersistentNPCID = Owner && Owner->IsNetStartupActor()
			? FGuid::NewDeterministicGuid(UWorld::RemovePIEPrefix(Owner->GetPathName()))
			: FGuid::NewGuid();
	}
	return PersistentNPCID;
}

void UNPCDefinitionComponent::BeginPlay()
{
	Super::BeginPlay();
	GetOrCreateNPCID();
	
	// Load from template if specified (unless deferred spawner has already injected fields).
	if (!bSkipTemplateLoadOnBeginPlay)
	{
		LoadFromTemplate();
	}
	
	// Auto-randomize Name, Backstory, Past Event if not set
	RandomizeModularIdentity();

	// Register into village registry after identity is ready.
	if (UWorld* World = GetWorld())
	{
		if (UNPCVillageSubsystem* VillageSubsystem = World->GetSubsystem<UNPCVillageSubsystem>())
		{
			VillageSubsystem->RegisterNPC(GetOwner(), VillageID);
		}
	}
	
	// Optional: Auto-apply if Owner is defined? 
	// Usually better to let the Owner call this when Controller is ready.
}

void UNPCDefinitionComponent::SetNameIDOverride(FName InNameID)
{
	if (!InNameID.IsNone())
	{
		NameID = InNameID;
	}
}

void UNPCDefinitionComponent::ApplyDefinition(AAIController* Controller)
{
	if (!Controller)
	{
		AINPC_LOG_WARNING("ApplyDefinition failed: Controller is null.");
		return;
	}

	AINPC_LOG(Log, "Applying Profile for %s...", *GetOwner()->GetName());

	ApplyPersonality(Controller);
	ApplyProfession(Controller);
	ApplyFaction(Controller->GetPawn());
}

void UNPCDefinitionComponent::ApplyFaction(AActor* Owner)
{
	if (!Owner || FactionID.IsNone()) return;

	if (UFactionReputationComponent* FactionComp = Owner->FindComponentByClass<UFactionReputationComponent>())
	{
		FactionComp->FactionID = FactionID;
		AINPC_LOG(Log, "Applied FactionID: %s", *FactionID.ToString());
	}
	else
	{
		AINPC_LOG_WARNING("Failed to apply FactionID: FactionReputationComponent not found on Owner.");
	}
}

void UNPCDefinitionComponent::ApplyPersonality(AAIController* Controller)
{
	if (PersonalityID.IsNone()) return;

	if (UPersonalityComponent* PersonalityComp = Controller->FindComponentByClass<UPersonalityComponent>())
	{
		PersonalityComp->SetPersonalityByID(PersonalityID);
		AINPC_LOG(Log, "Applied Personality: %s", *PersonalityID.ToString());
		
		// Fallback Faction Tags (Legacy logic, helpful for simple systems)
		AActor* Owner = GetOwner();
		if (Owner)
		{
			FString PName = PersonalityID.ToString();
			if (PName.Contains("Zombie") || PName.Contains("Monster"))
			{
				Owner->Tags.AddUnique(TEXT("Zombie"));
			}
			else if (PName.Contains("Guard") || PName.Contains("Warrior") || PName.Contains("Merchant"))
			{
				Owner->Tags.AddUnique(TEXT("Human"));
			}
		}
	}
	else
	{
		AINPC_LOG_WARNING("Failed to apply Personality: PersonalityComponent not found on Controller.");
	}
}

void UNPCDefinitionComponent::ApplyProfession(AAIController* Controller)
{
	if (ProfessionID.IsNone()) return;

	// 1. Goal Component (Schedule)
	if (UGoalComponent* GoalComp = Controller->FindComponentByClass<UGoalComponent>())
	{
		GoalComp->InitializeProfession(ProfessionID);
		AINPC_LOG(Log, "Applied Profession (Goal): %s", *ProfessionID.ToString());
	}
	else
	{
		AINPC_LOG(Log, "No GoalComponent found. Profession (Goal) ignored.");
	}

    // 2. Utility AI Component (Action Filtering)
    if (UUtilityAIComponent* UtilityComp = Controller->FindComponentByClass<UUtilityAIComponent>())
    {
        UtilityComp->SetProfession(ProfessionID);
        AINPC_LOG(Log, "Applied Profession (Utility): %s", *ProfessionID.ToString());
    }
    else
    {
        AINPC_LOG(Log, "No UtilityAIComponent found. Profession (Actions) ignored.");
    }
	// 3. Tag System Update (Narrative Support)
	AActor* Owner = GetOwner();
	if (Owner)
	{
		// Add Profession ID as a tag (e.g. "Geneva_Convention_Medic")
		Owner->Tags.AddUnique(ProfessionID);

		// Auto-Tag VIPs based on Profession
		// Narrative History listens for "VIP" deaths
		static const TSet<FName> VIPProfessions = {
			FName("King"), FName("Queen"), 
			FName("Leader"), FName("Boss"), 
			FName("Captain"), FName("General"),
			FName("HighPriest"), FName("QuestGiver")
		};

		if (VIPProfessions.Contains(ProfessionID))
		{
			Owner->Tags.AddUnique(FName("VIP"));
			AINPC_LOG(Log, "Auto-tagged %s as VIP due to profession %s", *Owner->GetName(), *ProfessionID.ToString());
		}
	}
}

