// Copyright HOP TRENDY. All rights reserved.

#include "UI/TerritoryRelationshipConsequenceSet.h"
#include "Misc/DataValidation.h"

#define LOCTEXT_NAMESPACE "TerritoryRelationshipConsequenceSet"

TArray<FText> UTerritoryRelationshipConsequenceSet::GetConsequences(ETerritoryRelationshipBand Band) const
{
	for (const FTerritoryBandConsequence& Entry : Bands)
	{
		if (Entry.Band == Band)
		{
			return Entry.Consequences;
		}
	}

	return TArray<FText>();
}

#if WITH_EDITOR
EDataValidationResult UTerritoryRelationshipConsequenceSet::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	if (Bands.Num() == 0)
	{
		Context.AddWarning(LOCTEXT("ConsequencesEmpty",
			"This set describes nothing, so the Dossier's relationship page will say that no consequences are authored."));
	}

	TSet<ETerritoryRelationshipBand> Seen;
	for (const FTerritoryBandConsequence& Entry : Bands)
	{
		if (Entry.Band == ETerritoryRelationshipBand::Unrecorded)
		{
			Context.AddError(LOCTEXT("ConsequenceUnrecordedBand",
				"A consequence cannot be authored for the 'not recorded' band: nothing is known about that character yet."));
			Result = EDataValidationResult::Invalid;
			continue;
		}

		if (Seen.Contains(Entry.Band))
		{
			Context.AddError(FText::Format(
				LOCTEXT("ConsequenceDuplicateBand", "The band '{0}' is described twice; only one entry per band is read."),
				FText::FromString(UEnum::GetDisplayValueAsText(Entry.Band).ToString())));
			Result = EDataValidationResult::Invalid;
			continue;
		}

		Seen.Add(Entry.Band);

		if (Entry.Consequences.Num() == 0)
		{
			Context.AddWarning(FText::Format(
				LOCTEXT("ConsequenceBandEmpty", "The band '{0}' has no lines, so the page prints nothing for it."),
				FText::FromString(UEnum::GetDisplayValueAsText(Entry.Band).ToString())));
		}
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
