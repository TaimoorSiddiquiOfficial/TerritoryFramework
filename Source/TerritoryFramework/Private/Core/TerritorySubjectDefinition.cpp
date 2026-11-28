// Copyright HOP TRENDY. All Rights Reserved.

#include "Core/TerritorySubjectDefinition.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "TerritorySubjectDefinition"

#if WITH_EDITOR
EDataValidationResult UTerritorySubjectDefinition::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	if (!SubjectId.IsValid())
	{
		// A subject without an id can never match a recorded fact or a standing row, so it is
		// dead weight in the registry rather than merely an unfinished asset.
		Context.AddError(LOCTEXT("SubjectIdMissing",
			"This subject has no id. Recorded facts and standing rows are keyed by that id, so the entry can never name anyone."));
		Result = EDataValidationResult::Invalid;
	}

	if (DisplayName.IsEmpty())
	{
		Context.AddWarning(LOCTEXT("SubjectNameMissing",
			"This subject has no display name, so the Dossier would fall back to printing its id."));
	}

	return Result;
}
#endif

int32 UTerritorySubjectRegistry::LoadSubjects(TArray<UTerritorySubjectDefinition*>& OutSubjects) const
{
	OutSubjects.Reset();

	TSet<FGuid> SeenIds;
	int32 LoadedCount = 0;

	for (const TSoftObjectPtr<UTerritorySubjectDefinition>& Entry : Subjects)
	{
		// A registry may hand over a live object (an editor tool, a test) or a path. Prefer the
		// live object: it is the same subject either way and it has no package path to load from.
		UTerritorySubjectDefinition* Subject = Entry.Get();
		if (!Subject)
		{
			Subject = Entry.LoadSynchronous();
		}

		if (!Subject)
		{
			continue;
		}

		if (!Subject->SubjectId.IsValid())
		{
			// An entry without an id can never match a recorded fact, so it is not a known
			// subject at all; IsDataValid reports the mistake where an author can see it.
			continue;
		}

		if (SeenIds.Contains(Subject->SubjectId))
		{
			// Duplicate ids can only mean one of the two assets is wrong; keeping the first
			// keeps the list usable while IsDataValid reports the mistake in the editor.
			continue;
		}

		SeenIds.Add(Subject->SubjectId);
		OutSubjects.Add(Subject);
		++LoadedCount;
	}

	return LoadedCount;
}

UTerritorySubjectDefinition* UTerritorySubjectRegistry::FindSubject(const FGuid& SubjectId) const
{
	if (!SubjectId.IsValid())
	{
		return nullptr;
	}

	for (const TSoftObjectPtr<UTerritorySubjectDefinition>& Entry : Subjects)
	{
		UTerritorySubjectDefinition* Subject = Entry.Get();
		if (!Subject)
		{
			Subject = Entry.LoadSynchronous();
		}

		if (Subject && Subject->SubjectId == SubjectId)
		{
			return Subject;
		}
	}

	return nullptr;
}

int32 UTerritorySubjectRegistry::GetKnownSubjectCount() const
{
	TArray<UTerritorySubjectDefinition*> Loaded;
	return LoadSubjects(Loaded);
}

#if WITH_EDITOR
EDataValidationResult UTerritorySubjectRegistry::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	if (Subjects.IsEmpty())
	{
		Context.AddWarning(LOCTEXT("RegistryEmpty",
			"This registry lists no subjects, so nothing in the campaign can be named by it."));
	}

	if (RegistryDisplayName.IsEmpty())
	{
		Context.AddWarning(LOCTEXT("RegistryNameMissing",
			"This registry has no display name, which makes it hard to tell apart from another one in a log."));
	}

	TMap<FGuid, FString> IdToAsset;
	for (const TSoftObjectPtr<UTerritorySubjectDefinition>& Entry : Subjects)
	{
		UTerritorySubjectDefinition* Subject = Entry.Get();
		if (!Subject)
		{
			Subject = Entry.LoadSynchronous();
		}

		if (!Subject)
		{
			Context.AddWarning(FText::Format(LOCTEXT("RegistryEntryUnresolved",
				"An entry ({0}) could not be loaded, so its subject is silently missing from every page."),
				FText::FromString(Entry.ToSoftObjectPath().ToString())));
			continue;
		}

		if (!Subject->SubjectId.IsValid())
		{
			continue;
		}

		if (const FString* Existing = IdToAsset.Find(Subject->SubjectId))
		{
			Context.AddError(FText::Format(LOCTEXT("RegistryDuplicateId",
				"Two subjects share the id {0} ({1} and {2}). Only one of them can name a recorded fact."),
				FText::FromString(Subject->SubjectId.ToString(EGuidFormats::Digits)),
				FText::FromString(*Existing),
				FText::FromString(Subject->GetName())));
			Result = EDataValidationResult::Invalid;
			continue;
		}

		IdToAsset.Add(Subject->SubjectId, Subject->GetName());
	}

	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
