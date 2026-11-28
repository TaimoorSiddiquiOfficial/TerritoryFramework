// Copyright HOP TRENDY. All rights reserved.

#include "UI/TerritoryRelationshipLibrary.h"

#define LOCTEXT_NAMESPACE "TerritoryRelationshipLibrary"

#include "Core/TerritoryDeveloperSettings.h"
#include "Core/TerritoryEvidenceTypes.h"
#include "Core/TerritorySubjectDefinition.h"
#include "Engine/World.h"
#include "Subsystems/TerritoryDiplomacySubsystem.h"
#include "Subsystems/TerritoryEvidenceLedgerSubsystem.h"
#include "Subsystems/TerritoryRelationshipSubsystem.h"
#include "UI/TerritoryUIBlueprintLibrary.h"

namespace TerritoryRelationshipPrivate
{
	/** Both authorities live on the same world as the asking widget. */
	UWorld* ResolveWorld(const UObject* WorldContextObject)
	{
		return WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	}

	UTerritoryEvidenceLedgerSubsystem* GetLedger(const UObject* WorldContextObject)
	{
		UWorld* World = ResolveWorld(WorldContextObject);
		return World ? World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>() : nullptr;
	}

	UTerritoryDiplomacySubsystem* GetDiplomacy(const UObject* WorldContextObject)
	{
		UWorld* World = ResolveWorld(WorldContextObject);
		return World ? World->GetSubsystem<UTerritoryDiplomacySubsystem>() : nullptr;
	}

	/** The standing window, which is the only thing that records a player's choices. */
	const UTerritoryRelationshipSubsystem* GetRelationships(const UObject* WorldContextObject)
	{
		UWorld* World = ResolveWorld(WorldContextObject);
		return World ? World->GetSubsystem<UTerritoryRelationshipSubsystem>() : nullptr;
	}

	/** The territory a fact happened in, as a readable leaf, for the row's second line. */
	FText DescribeFact(const FTerritoryEvidenceRecord& Record)
	{
		const FString FactName = Record.EvidenceTag.IsValid()
			? Record.EvidenceTag.ToString().Replace(TEXT("Territory.Evidence."), TEXT(""))
			: FString(TEXT("Fact"));

		if (Record.SourceTerritory.IsValid())
		{
			return FText::Format(
				NSLOCTEXT("TerritoryRelationships", "FactInTerritory", "{0} in {1}"),
				FText::FromString(FactName),
				UTerritoryRelationshipLibrary::GetTagDisplayText(Record.SourceTerritory));
		}

		return FText::FromString(FactName);
	}
}

TArray<FTerritoryRelationshipFactionView> UTerritoryRelationshipLibrary::BuildFactionRows(const UObject* WorldContextObject)
{
	TArray<FTerritoryRelationshipFactionView> Rows;

	UTerritoryEvidenceLedgerSubsystem* Ledger = TerritoryRelationshipPrivate::GetLedger(WorldContextObject);
	UTerritoryDiplomacySubsystem* Diplomacy = TerritoryRelationshipPrivate::GetDiplomacy(WorldContextObject);

	const bool bFactsKnown = Ledger && Ledger->IsEvidenceLedgerReady();
	if (!bFactsKnown && !Diplomacy)
	{
		return Rows;
	}

	const FGameplayTag SubjectFaction = Diplomacy ? Diplomacy->GetReputationSubjectFaction() : FGameplayTag();

	// The faction set is the union of what the campaign recorded and what it has scored:
	// a faction with reputation but no facts still belongs on this page, and so does the
	// campaign's own subject faction even before either exists.
	TArray<FGameplayTag> Factions;
	TMap<FGameplayTag, int32> FactCounts;
	if (bFactsKnown)
	{
		for (const FTerritoryEvidenceRecord& Record : Ledger->GetEvidenceRecords())
		{
			if (!Record.InstigatorFaction.IsValid())
			{
				continue;
			}

			int32& Count = FactCounts.FindOrAdd(Record.InstigatorFaction);
			++Count;
			Factions.AddUnique(Record.InstigatorFaction);
		}
	}

	if (Diplomacy)
	{
		for (const TPair<FGameplayTag, int32>& Entry : Diplomacy->GetAllReputation())
		{
			if (Entry.Key.IsValid())
			{
				Factions.AddUnique(Entry.Key);
			}
		}
	}

	if (SubjectFaction.IsValid())
	{
		Factions.AddUnique(SubjectFaction);
	}

	Factions.Sort([](const FGameplayTag& A, const FGameplayTag& B)
	{
		return A.ToString() < B.ToString();
	});

	Rows.Reserve(Factions.Num());
	for (const FGameplayTag& Faction : Factions)
	{
		FTerritoryRelationshipFactionView Row;
		Row.FactionTag = Faction;
		Row.FactionName = GetTagDisplayText(Faction);
		Row.FactCount = FactCounts.FindRef(Faction);

		if (Diplomacy)
		{
			Row.bReputationKnown = true;
			Row.Reputation = Diplomacy->GetReputation(Faction);
		}

		// A treaty state needs two factions, so it is only reported when the campaign has
		// chosen the faction its reputation represents and the row is about somebody else.
		if (Diplomacy && SubjectFaction.IsValid() && SubjectFaction != Faction)
		{
			Row.bStateKnown = true;
			Row.StateText = UTerritoryUIBlueprintLibrary::GetDiplomacyStateText(
				Diplomacy->GetDiplomacyState(SubjectFaction, Faction));
		}

		Rows.Add(Row);
	}

	return Rows;
}

TArray<FTerritoryRelationshipSubjectView> UTerritoryRelationshipLibrary::BuildSubjectRows(const UObject* WorldContextObject)
{
	TArray<FTerritoryRelationshipSubjectView> Rows;

	UTerritoryEvidenceLedgerSubsystem* Ledger = TerritoryRelationshipPrivate::GetLedger(WorldContextObject);
	if (!Ledger || !Ledger->IsEvidenceLedgerReady())
	{
		return Rows;
	}

	// Subjects keep the ledger's own identity: one row per stable GUID, counted from the
	// facts themselves. A fact with no subject is not attached to a person, so it is
	// counted by the summary instead of being blamed on somebody.
	TMap<FGuid, int32> RowIndices;
	for (const FTerritoryEvidenceRecord& Record : Ledger->GetEvidenceRecords())
	{
		if (!Record.SubjectId.IsValid())
		{
			continue;
		}

		int32* Existing = RowIndices.Find(Record.SubjectId);
		if (!Existing)
		{
			FTerritoryRelationshipSubjectView Row;
			Row.SubjectId = Record.SubjectId;
			Row.SubjectName = UTerritoryRelationshipLibrary::ResolveSubjectName(WorldContextObject, Record.SubjectId);
			Row.Portrait = UTerritoryRelationshipLibrary::GetSubjectPortrait(WorldContextObject, Record.SubjectId);
			Row.LastFactTag = Record.EvidenceTag;
			Row.LastFactText = TerritoryRelationshipPrivate::DescribeFact(Record);
			Row.LastFactGameTimeSeconds = Record.GameTimeSeconds;
			Row.FactCount = 1;

			RowIndices.Add(Record.SubjectId, Rows.Add(Row));
			continue;
		}

		FTerritoryRelationshipSubjectView& Row = Rows[*Existing];
		++Row.FactCount;

		// The ledger is append order, but a restored save must not depend on that: the
		// newest fact is the one with the largest campaign time.
		if (Record.GameTimeSeconds >= Row.LastFactGameTimeSeconds)
		{
			Row.LastFactTag = Record.EvidenceTag;
			Row.LastFactText = TerritoryRelationshipPrivate::DescribeFact(Record);
			Row.LastFactGameTimeSeconds = Record.GameTimeSeconds;
		}
	}

	// The standing window is its own authority, so a person whose standing moved belongs on
	// this page even when no ledger fact names them: the choice itself is the relationship.
	if (const UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipPrivate::GetRelationships(WorldContextObject))
	{
		for (const FTerritoryStandingEntry& Entry : Relationships->GetStandingEntries())
		{
			if (!Entry.SubjectId.IsValid())
			{
				continue;
			}

			int32 RowIndex = INDEX_NONE;
			if (const int32* Existing = RowIndices.Find(Entry.SubjectId))
			{
				RowIndex = *Existing;
			}
			else
			{
				FTerritoryRelationshipSubjectView NewRow;
				NewRow.SubjectId = Entry.SubjectId;
				NewRow.SubjectName = UTerritoryRelationshipLibrary::ResolveSubjectName(WorldContextObject, Entry.SubjectId);
				NewRow.Portrait = UTerritoryRelationshipLibrary::GetSubjectPortrait(WorldContextObject, Entry.SubjectId);

				RowIndex = Rows.Add(NewRow);
				RowIndices.Add(Entry.SubjectId, RowIndex);
			}

			FTerritoryRelationshipSubjectView& Row = Rows[RowIndex];
			Row.Standing = Entry.Standing;
			Row.bStandingKnown = true;
			Row.StandingChangeCount = Entry.ChangeCount;
			Row.LastStandingReason = Entry.LastReason;
		}
	}

	Rows.Sort([](const FTerritoryRelationshipSubjectView& A, const FTerritoryRelationshipSubjectView& B)
	{
		return A.LastFactGameTimeSeconds > B.LastFactGameTimeSeconds;
	});

	return Rows;
}

FTerritoryRelationshipSummary UTerritoryRelationshipLibrary::GetSummary(const UObject* WorldContextObject)
{
	FTerritoryRelationshipSummary Summary;

	UTerritoryEvidenceLedgerSubsystem* Ledger = TerritoryRelationshipPrivate::GetLedger(WorldContextObject);
	UTerritoryDiplomacySubsystem* Diplomacy = TerritoryRelationshipPrivate::GetDiplomacy(WorldContextObject);

	Summary.bFactsKnown = Ledger && Ledger->IsEvidenceLedgerReady();
	Summary.bTreatyStateKnown = Diplomacy && Diplomacy->GetReputationSubjectFaction().IsValid();

	// The standing window is what records the player's choices, so its readiness is reported
	// separately: an unloaded client must read "unknown" rather than "nobody".
	if (const UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipPrivate::GetRelationships(WorldContextObject))
	{
		const FTerritoryStandingSummary Standing = Relationships->GetSummary();
		Summary.bStandingKnown = Standing.bStandingKnown;
		Summary.TrackedSubjectCount = Standing.SubjectCount;
		Summary.TotalStandingDelta = Standing.TotalDelta;
	}

	if (Summary.bFactsKnown)
	{
		Summary.FactionCount = BuildFactionRows(WorldContextObject).Num();
		Summary.SubjectCount = BuildSubjectRows(WorldContextObject).Num();

		for (const FTerritoryEvidenceRecord& Record : Ledger->GetEvidenceRecords())
		{
			if (!Record.SubjectId.IsValid())
			{
				++Summary.UnknownSubjectFactCount;
			}
		}
	}

	return Summary;
}

FGameplayTag UTerritoryRelationshipLibrary::GetSubjectFaction(const UObject* WorldContextObject)
{
	UTerritoryDiplomacySubsystem* Diplomacy = TerritoryRelationshipPrivate::GetDiplomacy(WorldContextObject);
	return Diplomacy ? Diplomacy->GetReputationSubjectFaction() : FGameplayTag();
}

FText UTerritoryRelationshipLibrary::GetTagDisplayText(FGameplayTag Tag)
{
	if (!Tag.IsValid())
	{
		return FText::GetEmpty();
	}

	const FString TagName = Tag.ToString();
	int32 SeparatorIndex = INDEX_NONE;
	if (TagName.FindLastChar(TEXT('.'), SeparatorIndex))
	{
		return FText::FromString(TagName.RightChop(SeparatorIndex + 1));
	}

	return FText::FromString(TagName);
}

FText UTerritoryRelationshipLibrary::GetSubjectNameText(const UTerritorySubjectRegistry* Registry, const FGuid& SubjectId)
{
	if (!SubjectId.IsValid())
	{
		return LOCTEXT("SubjectNone", "No subject");
	}

	if (Registry)
	{
		if (const UTerritorySubjectDefinition* Subject = Registry->FindSubject(SubjectId))
		{
			if (!Subject->DisplayName.IsEmpty())
			{
				return Subject->DisplayName;
			}
		}
	}

	// No authored name: print the short id, which is what the page did before a registry
	// existed. A row must always be labellable, so this never returns an empty text.
	return FText::FromString(SubjectId.ToString(EGuidFormats::Digits).Left(8).ToUpper());
}

UTerritorySubjectRegistry* UTerritoryRelationshipLibrary::GetSubjectRegistry(const UObject* WorldContextObject)
{
	// The registry is authored content, not world state, so it comes from the project's
	// developer settings the same way the other authored references do.
	const UTerritoryDeveloperSettings* Settings = GetDefault<UTerritoryDeveloperSettings>();
	if (!Settings || Settings->SubjectRegistry.IsNull())
	{
		return nullptr;
	}

	return Settings->SubjectRegistry.LoadSynchronous();
}

FText UTerritoryRelationshipLibrary::ResolveSubjectName(const UObject* WorldContextObject, const FGuid& SubjectId)
{
	return GetSubjectNameText(GetSubjectRegistry(WorldContextObject), SubjectId);
}

TSoftObjectPtr<UTexture2D> UTerritoryRelationshipLibrary::GetSubjectPortrait(
	const UObject* WorldContextObject, const FGuid& SubjectId)
{
	if (!SubjectId.IsValid())
	{
		// Nothing can be authored for the zero id, and a lookup would be a lie about intent.
		return TSoftObjectPtr<UTexture2D>();
	}

	const UTerritorySubjectRegistry* Registry = GetSubjectRegistry(WorldContextObject);
	if (!Registry)
	{
		return TSoftObjectPtr<UTexture2D>();
	}

	const UTerritorySubjectDefinition* Subject = Registry->FindSubject(SubjectId);
	return Subject ? Subject->Portrait : TSoftObjectPtr<UTexture2D>();
}

#undef LOCTEXT_NAMESPACE
