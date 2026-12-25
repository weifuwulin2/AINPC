#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Components/FactionReputationComponent.h"
#include "AINPCSocialSaveGame.generated.h"

/**
 * Save game object for persisting personal social data of an NPC.
 * Maps stable social IDs to social bonds and stores the owning component's OwnerID.
 */
UCLASS(BlueprintType)
class AINPC_API UAINPCSocialSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	/** Save game version for compatibility checks. */
	UPROPERTY()
	int32 Version = 1;

	/** The owner's persistent NPC ID. Used to validate restore compatibility. */
	UPROPERTY(BlueprintReadOnly, Category = "Social Save")
	FName OwnerID;

	/** Saved social bonds keyed by stable actor identity. */
	UPROPERTY(BlueprintReadOnly, Category = "Social Save")
	TMap<FName, FSocialBond> SavedSocialBonds;

	/**
	 * Capture the current social state from a reputation component.
	 * Validates the source and copies OwnerID and SocialBonds.
	 * Returns nullptr if source is invalid.
	 */
	UFUNCTION(BlueprintCallable, Category = "Social Save")
	static UAINPCSocialSaveGame* Capture(UFactionReputationComponent* Source);

	/**
	 * Restore the saved social state onto a reputation component.
	 * Rejects mismatched NPC identity, invalid bonds, and invalid values.
	 * Clears cached personal values for restored bonds.
	 * Returns true if restore succeeded.
	 */
	UFUNCTION(BlueprintCallable, Category = "Social Save")
	bool Restore(UFactionReputationComponent* Destination) const;
};
