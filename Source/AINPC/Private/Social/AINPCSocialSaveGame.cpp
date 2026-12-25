#include "Social/AINPCSocialSaveGame.h"
#include "Components/FactionReputationComponent.h"

UAINPCSocialSaveGame* UAINPCSocialSaveGame::Capture(UFactionReputationComponent* Source)
{
	if (!IsValid(Source) || !IsValid(Source->GetOwner())) { return nullptr; }

	UAINPCSocialSaveGame* Save = NewObject<UAINPCSocialSaveGame>(GetTransientPackage(), UAINPCSocialSaveGame::StaticClass());
	if (!Save) { return nullptr; }

	Save->OwnerID = Source->GetStableSocialID(Source->GetOwner());
	Save->SavedSocialBonds = Source->SocialBonds;

	// Overlay numeric personal reputations onto social bonds (never key by FactionID).
	for (const TPair<AActor*, float>& Pair : Source->PersonalReputations)
	{
		AActor* Target = Pair.Key;
		if (!IsValid(Target)) { continue; }

		const FName Key = Source->GetStableSocialID(Target);
		if (Key.IsNone()) { continue; }

		FSocialBond& Bond = Save->SavedSocialBonds.FindOrAdd(Key);
		Bond.Attitude = Pair.Value;
	}

	return Save;
}

bool UAINPCSocialSaveGame::Restore(UFactionReputationComponent* Destination) const
{
	if (Version != 1 || !IsValid(Destination)) { return false; }

	const FName ExpectedOwner = Destination->GetStableSocialID(Destination->GetOwner());
	if (ExpectedOwner.IsNone() || OwnerID.IsNone() || OwnerID != ExpectedOwner)
	{
		return false;
	}

	// Validate ALL entries before mutating any state.
	for (const TPair<FName, FSocialBond>& Pair : SavedSocialBonds)
	{
		if (Pair.Key.IsNone()) { return false; }

		const FSocialBond& Bond = Pair.Value;
		if (!FMath::IsFinite(Bond.Attitude)) { return false; }
		if (Bond.Attitude != -1.f && (Bond.Attitude < 0.f || Bond.Attitude > 100.f)) { return false; }
		if (Bond.BondSalience < 0 || Bond.BondSalience > 10) { return false; }
	}

	// Commit replacement.
	Destination->SocialBonds = SavedSocialBonds;
	Destination->PersonalReputations.Reset();

	return true;
}
