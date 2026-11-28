#include "Core/TerritoryAchievementDefinition.h"

#include "Core/TerritoryAchievementTags.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "TerritoryAchievementDefinition"

FString UTerritoryAchievementDefinition::GetSteamAchievementId() const
{
	// The partner site normally uses the same identity the campaign does, so the
	// authored override only exists for the rare milestone that was renamed in Steam.
	return SteamAchievementId.IsEmpty() ? AchievementTag.ToString() : SteamAchievementId;
}

int32 UTerritoryAchievementSet::LoadDefinitions(TArray<UTerritoryAchievementDefinition*>& OutDefinitions) const
{
	const int32 StartCount = OutDefinitions.Num();
	for (const TSoftObjectPtr<UTerritoryAchievementDefinition>& Entry : Achievements)
	{
		// Prefer the object already in memory: an entry that a test or a tool handed over as a
		// live object has no package path to load from, and it is the same object either way.
		UTerritoryAchievementDefinition* Definition = Entry.Get();
		if (!Definition)
		{
			Definition = Entry.LoadSynchronous();
		}

		if (Definition)
		{
			OutDefinitions.Add(Definition);
		}
	}
	return OutDefinitions.Num() - StartCount;
}

int32 UTerritoryAchievementSet::GetCompletionCount() const
{
	// Same reasoning as the collectible set: the denominator must be true before the
	// player opens the page, so unresolved entries are resolved here rather than
	// quietly dropped while content is still streaming in.
	TArray<UTerritoryAchievementDefinition*> Definitions;
	LoadDefinitions(Definitions);

	int32 Count = 0;
	for (const UTerritoryAchievementDefinition* Definition : Definitions)
	{
		if (Definition && Definition->bCountsTowardCompletion)
		{
			++Count;
		}
	}
	return Count;
}

#if WITH_EDITOR
EDataValidationResult UTerritoryAchievementDefinition::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult SuperResult = Super::IsDataValid(Context);
	bool bValid = SuperResult != EDataValidationResult::Invalid;

	const FGameplayTag AchievementRoot = TerritoryAchievementTags::Achievement.GetTag();
	if (!AchievementTag.IsValid())
	{
		Context.AddError(LOCTEXT("MissingAchievementTag",
			"Achievement needs an AchievementTag; unlocks are recorded and saved by tag."));
		bValid = false;
	}
	else if (AchievementRoot.IsValid() && !AchievementTag.MatchesTag(AchievementRoot))
	{
		Context.AddError(FText::Format(LOCTEXT("WrongAchievementFamily",
			"AchievementTag '{0}' must belong to the Territory.Achievement.* family."),
			FText::FromString(AchievementTag.ToString())));
		bValid = false;
	}

	if (DisplayName.IsEmpty())
	{
		Context.AddWarning(LOCTEXT("MissingAchievementName",
			"No DisplayName: the Dossier tile will show the raw tag instead of a name."));
	}

	if (bHidden && Description.IsEmpty())
	{
		// Not a defect: a hidden achievement is normally described only by its reveal.
		Context.AddWarning(LOCTEXT("HiddenWithoutDescription",
			"Held back until unlock with no Description: the player will have nothing to read after it unlocks."));
	}

	if (RequiredEvidenceTags.IsEmpty() && DisplayName.IsEmpty())
	{
		Context.AddWarning(LOCTEXT("UnreachableWithoutEvidence",
			"Neither evidence tags nor a name are set, so nothing can unlock this and nothing can explain it."));
	}

	return bValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}

EDataValidationResult UTerritoryAchievementSet::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult SuperResult = Super::IsDataValid(Context);
	bool bValid = SuperResult != EDataValidationResult::Invalid;

	if (Achievements.Num() == 0)
	{
		Context.AddWarning(LOCTEXT("EmptyAchievementSet",
			"The set has no achievements, so the Dossier can only ever report a total of zero."));
	}

	int32 NullEntries = 0;
	TMap<FGameplayTag, FString> TagsSeen;
	for (const TSoftObjectPtr<UTerritoryAchievementDefinition>& Entry : Achievements)
	{
		const UTerritoryAchievementDefinition* Definition = Entry.Get();
		if (!Definition)
		{
			++NullEntries;
			continue;
		}

		const FGameplayTag Tag = Definition->AchievementTag;
		if (!Tag.IsValid())
		{
			// The definition asset reports this itself; do not double-report it here.
			continue;
		}

		if (const FString* Existing = TagsSeen.Find(Tag))
		{
			Context.AddError(FText::Format(LOCTEXT("DuplicateAchievementTag",
				"Two entries share the tag '{0}' ('{1}' and '{2}'). Unlocks are keyed by tag, so one of them could never unlock."),
				FText::FromString(Tag.ToString()),
				FText::FromString(*Existing),
				FText::FromString(Definition->GetName())));
			bValid = false;
		}
		else
		{
			TagsSeen.Add(Tag, Definition->GetName());
		}
	}

	if (NullEntries > 0)
	{
		Context.AddWarning(FText::Format(LOCTEXT("UnresolvedAchievementEntries",
			"{0} entry(ies) in this set do not resolve to a definition and are ignored."),
			FText::AsNumber(NullEntries)));
	}

	return bValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}
#endif

#undef LOCTEXT_NAMESPACE
