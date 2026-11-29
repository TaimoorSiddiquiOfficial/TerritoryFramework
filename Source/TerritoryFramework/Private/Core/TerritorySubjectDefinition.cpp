// Copyright HOP TRENDY. All Rights Reserved.

#include "Core/TerritorySubjectDefinition.h"
#include "AI/NPCDefinition.h"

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

	if (!NPCProfile.IsNull())
	{
		const UNPCDefinition* Profile = NPCProfile.LoadSynchronous();
		if (!Profile)
		{
			Context.AddError(LOCTEXT("SubjectProfileUnresolved",
				"This subject points at a Narrative NPC profile that does not load, so it cannot borrow the character's name or dialogue."));
			Result = EDataValidationResult::Invalid;
		}
		else
		{
			if (DisplayName.IsEmpty() && Profile->NPCName.IsEmpty())
			{
				Context.AddWarning(LOCTEXT("SubjectProfileNameless",
					"Neither this subject nor its Narrative NPC profile carries a name, so the Dossier can only print the subject id."));
			}

			if (FactionTag.IsValid() && !Profile->DefaultFactions.IsEmpty() && !Profile->DefaultFactions.HasTag(FactionTag))
			{
				// Not an error: a person can be remembered under a faction the character asset
				// does not seed. It is worth a warning because a mismatch usually means one of
				// the two assets was authored before the story moved the character.
				Context.AddWarning(FText::Format(LOCTEXT("SubjectProfileFactionMismatch",
					"This subject says faction {0}, but its Narrative NPC profile seeds {1}. Check which one the story actually uses."),
					FText::FromString(FactionTag.ToString()),
					FText::FromString(Profile->DefaultFactions.ToStringSimple())));
			}
		}
	}

	return Result;
}
#endif

UNPCDefinition* UTerritorySubjectDefinition::GetNPCProfile() const
{
	// Not editor-only: the Dossier reads the profile at runtime to borrow the character's
	// name and dialogue. A subject that names nobody simply answers null.
	return NPCProfile.IsNull() ? nullptr : NPCProfile.LoadSynchronous();
}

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

UTerritorySubjectDefinition* UTerritorySubjectRegistry::FindSubjectByProfile(const UNPCDefinition* Profile) const
{
	if (!Profile)
	{
		return nullptr;
	}

	for (const TSoftObjectPtr<UTerritorySubjectDefinition>& Entry : Subjects)
	{
		UTerritorySubjectDefinition* Subject = Entry.Get() ? Entry.Get() : Entry.LoadSynchronous();
		if (!Subject)
		{
			continue;
		}

		// Compare the resolved profile, not the soft path: a project may author the same profile
		// through two different path spellings and still mean one person.
		if (Subject->GetNPCProfile() == Profile)
		{
			return Subject;
		}
	}

	return nullptr;
}

FGuid UTerritorySubjectRegistry::ResolveSubjectIdForProfile(const UNPCDefinition* Profile) const
{
	const UTerritorySubjectDefinition* Subject = FindSubjectByProfile(Profile);
	return Subject ? Subject->SubjectId : FGuid();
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
