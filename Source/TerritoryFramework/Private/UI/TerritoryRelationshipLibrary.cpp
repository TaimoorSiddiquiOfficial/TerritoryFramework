// Copyright HOP TRENDY. All rights reserved.

#include "UI/TerritoryRelationshipLibrary.h"

#include "Core/TerritorySubjectLibrary.h"
#include "UI/TerritoryRelationshipConsequenceSet.h"

#define LOCTEXT_NAMESPACE "TerritoryRelationshipLibrary"

#include "Core/TerritoryDeveloperSettings.h"
#include "Core/TerritoryEvidenceTypes.h"
#include "Core/TerritorySubjectDefinition.h"
#include "AI/NPCDefinition.h"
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

	/**
	 * The cuts the directory bands use. They are presentation, not policy: no gameplay system
	 * gates on them, and they sit where a designer would say "they are on your side now".
	 */
	constexpr int32 DevotedStanding = 100;
	constexpr int32 TrustedStanding = 50;
	constexpr int32 FriendlyStanding = 1;
	constexpr int32 HostileStanding = -50;
	constexpr int32 NemesisStanding = -100;

	/** The band one standing falls in, from those cuts. */
	ETerritoryRelationshipBand BandForStanding(bool bKnown, int32 Standing)
	{
		if (!bKnown)
		{
			// "No choice remembered" is not the same claim as "neutral", and a page that
			// printed Neutral for both would be inventing a relationship.
			return ETerritoryRelationshipBand::Unrecorded;
		}
		if (Standing >= DevotedStanding)
		{
			return ETerritoryRelationshipBand::Devoted;
		}
		if (Standing >= TrustedStanding)
		{
			return ETerritoryRelationshipBand::Trusted;
		}
		if (Standing >= FriendlyStanding)
		{
			return ETerritoryRelationshipBand::Friendly;
		}
		if (Standing == 0)
		{
			return ETerritoryRelationshipBand::Neutral;
		}
		if (Standing <= NemesisStanding)
		{
			return ETerritoryRelationshipBand::Nemesis;
		}
		if (Standing <= HostileStanding)
		{
			return ETerritoryRelationshipBand::Hostile;
		}
		return ETerritoryRelationshipBand::Suspicious;
	}

	/** The word a card prints on its pill. */
	FText BandTextFor(ETerritoryRelationshipBand Band)
	{
		switch (Band)
		{
		case ETerritoryRelationshipBand::Devoted:
			return NSLOCTEXT("TerritoryRelationships", "BandDevoted", "Devoted");
		case ETerritoryRelationshipBand::Trusted:
			return NSLOCTEXT("TerritoryRelationships", "BandTrusted", "Trusted");
		case ETerritoryRelationshipBand::Friendly:
			return NSLOCTEXT("TerritoryRelationships", "BandFriendly", "Friendly");
		case ETerritoryRelationshipBand::Neutral:
			return NSLOCTEXT("TerritoryRelationships", "BandNeutral", "Neutral");
		case ETerritoryRelationshipBand::Suspicious:
			return NSLOCTEXT("TerritoryRelationships", "BandSuspicious", "Suspicious");
		case ETerritoryRelationshipBand::Hostile:
			return NSLOCTEXT("TerritoryRelationships", "BandHostile", "Hostile");
		case ETerritoryRelationshipBand::Nemesis:
			return NSLOCTEXT("TerritoryRelationships", "BandNemesis", "Nemesis");
		default:
			return NSLOCTEXT("TerritoryRelationships", "BandUnrecorded", "No choices");
		}
	}

	/** Standing across the band range as 0..1, so a bar and a pill never disagree. */
	float FractionForStanding(int32 Standing)
	{
		const float Clamped = FMath::Clamp(static_cast<float>(Standing), -150.f, 150.f);
		return (Clamped + 150.f) / 300.f;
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
	const TArray<FTerritoryEvidenceRecord> Facts =
		bFactsKnown ? Ledger->GetEvidenceRecords() : TArray<FTerritoryEvidenceRecord>();

	TArray<FGameplayTag> Factions;
	TMap<FGameplayTag, int32> FactCounts;
	if (bFactsKnown)
	{
		for (const FTerritoryEvidenceRecord& Record : Facts)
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

bool UTerritoryRelationshipLibrary::SubjectMatchesSearch(
	const FTerritoryRelationshipSubjectView& Row, const FString& SearchText)
{
	if (SearchText.IsEmpty())
	{
		return true;
	}

	return Row.SubjectName.ToString().Contains(SearchText, ESearchCase::IgnoreCase)
		|| Row.RoleText.ToString().Contains(SearchText, ESearchCase::IgnoreCase)
		|| Row.LastFactText.ToString().Contains(SearchText, ESearchCase::IgnoreCase);
}

TArray<FTerritoryRelationshipSubjectView> UTerritoryRelationshipLibrary::FilterSubjectRowsBySearch(
	const TArray<FTerritoryRelationshipSubjectView>& Rows, const FString& SearchText)
{
	if (SearchText.IsEmpty())
	{
		return Rows;
	}

	TArray<FTerritoryRelationshipSubjectView> Kept;
	Kept.Reserve(Rows.Num());
	for (const FTerritoryRelationshipSubjectView& Row : Rows)
	{
		if (SubjectMatchesSearch(Row, SearchText))
		{
			Kept.Add(Row);
		}
	}

	return Kept;
}

TArray<FTerritoryRelationshipSubjectView> UTerritoryRelationshipLibrary::BuildSubjectRows(
	const UObject* WorldContextObject)
{
	const UTerritoryDeveloperSettings* Settings = GetDefault<UTerritoryDeveloperSettings>();
	const ETerritoryUnnamedSubjectPolicy Policy = Settings
		? Settings->RelationshipUnnamedPolicy
		: ETerritoryUnnamedSubjectPolicy::Hide;

	return BuildSubjectRowsForPolicy(WorldContextObject, Policy);
}

TArray<FTerritoryRelationshipSubjectView> UTerritoryRelationshipLibrary::BuildSubjectRowsForPolicy(const UObject* WorldContextObject, ETerritoryUnnamedSubjectPolicy Policy)
{
	TArray<FTerritoryRelationshipSubjectView> Rows;

	UTerritoryEvidenceLedgerSubsystem* Ledger = TerritoryRelationshipPrivate::GetLedger(WorldContextObject);
	const bool bFactsKnown = Ledger && Ledger->IsEvidenceLedgerReady();

	// Facts and remembered choices arrive independently: a client whose ledger has not synced
	// can still know what it remembers about someone, and the other way round. Only when
	// neither authority knows anything is there genuinely nothing to show.
	const UTerritoryRelationshipSubsystem* RelationshipAuthority = TerritoryRelationshipPrivate::GetRelationships(WorldContextObject);
	const bool bStandingKnown = RelationshipAuthority && RelationshipAuthority->IsRelationshipLedgerReady();
	if (!bFactsKnown && !bStandingKnown)
	{
		return Rows;
	}

	const TArray<FTerritoryEvidenceRecord> Facts =
		bFactsKnown ? Ledger->GetEvidenceRecords() : TArray<FTerritoryEvidenceRecord>();

	// Subjects keep the ledger's own identity: one row per stable GUID, counted from the
	// facts themselves. A fact with no subject is not attached to a person, so it is
	// counted by the summary instead of being blamed on somebody.
	TMap<FGuid, int32> RowIndices;
	for (const FTerritoryEvidenceRecord& Record : Facts)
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
			Row.LastStandingGameTimeSeconds = Entry.LastChangeGameTimeSeconds;
			Row.Dimensions = Entry.Dimensions;
		}
	}

	// The band, the bar and the faction line are readings of the two authorities above, taken
	// once here so every card, chip and detail panel shows the same answer.
	for (FTerritoryRelationshipSubjectView& Row : Rows)
	{
		Row.Band = TerritoryRelationshipPrivate::BandForStanding(Row.bStandingKnown, Row.Standing);
		Row.BandText = TerritoryRelationshipPrivate::BandTextFor(Row.Band);
		Row.StandingFraction = TerritoryRelationshipPrivate::FractionForStanding(Row.Standing);

		if (const UTerritorySubjectRegistry* Registry = UTerritoryRelationshipLibrary::GetSubjectRegistry(WorldContextObject))
		{
			if (const UTerritorySubjectDefinition* Definition = Registry->FindSubject(Row.SubjectId))
			{
				Row.RoleText = Definition->RoleText;
				Row.ProfileText = UTerritoryRelationshipLibrary::GetSubjectProfileText(WorldContextObject, Row.SubjectId);
				Row.FactionTag = Definition->FactionTag;
				Row.FactionName = UTerritoryRelationshipLibrary::GetTagDisplayText(Definition->FactionTag);
			}
		}

		if (const UTerritoryDiplomacySubsystem* Diplomacy = TerritoryRelationshipPrivate::GetDiplomacy(WorldContextObject))
		{
			if (Row.FactionTag.IsValid())
			{
				Row.FactionReputation = Diplomacy->GetReputation(Row.FactionTag);
				Row.bFactionReputationKnown = true;
			}
		}
	}

	// The directory sorts on whichever came last, a fact in the world or a choice the person
	// remembers: sorting on facts alone would push someone the player just spoke to down the
	// list whenever their last capture happened earlier.
	Rows.Sort([](const FTerritoryRelationshipSubjectView& A, const FTerritoryRelationshipSubjectView& B)
	{
		const double LatestA = FMath::Max(A.LastFactGameTimeSeconds, A.LastStandingGameTimeSeconds);
		const double LatestB = FMath::Max(B.LastFactGameTimeSeconds, B.LastStandingGameTimeSeconds);
		return LatestA > LatestB;
	});

	ApplyUnnamedSubjectPolicy(WorldContextObject, Rows, Policy);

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
		// How many people the authorities know. The directory's policy decides which of them are
	// drawn, never how many were met, so this count ignores the presentation policy on purpose.
	Summary.SubjectCount = BuildSubjectRowsForPolicy(WorldContextObject, ETerritoryUnnamedSubjectPolicy::ShowAll).Num();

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

FText UTerritoryRelationshipLibrary::GetRelativeTimeText(const UObject* WorldContextObject, double GameTimeSeconds)
{
	// One formatter for every page: facts, remembered choices and profile lines all read the same
	// way, so a player never sees two spellings of "how long ago".
	const double Now = UTerritoryEvidenceLedgerSubsystem::ResolveCampaignGameTime(WorldContextObject);
	const double Elapsed = Now > 0.0 && GameTimeSeconds > 0.0 ? Now - GameTimeSeconds : -1.0;
	if (Elapsed < 0.0)
	{
		// A world whose clock has not started cannot say "ago"; it reports the stamp it has.
		return FText::Format(
			LOCTEXT("RelativeTimeAtCampaignTime", "at T+{0} s"),
			FText::AsNumber(FMath::RoundToInt(GameTimeSeconds)));
	}

	if (Elapsed < 60.0)
	{
		return LOCTEXT("RelativeTimeMomentsAgo", "moments ago");
	}

	if (Elapsed < 3600.0)
	{
		return FText::Format(
			LOCTEXT("RelativeTimeMinutesAgo", "{0} min ago"),
			FText::AsNumber(FMath::RoundToInt(Elapsed / 60.0)));
	}

	if (Elapsed < 86400.0)
	{
		return FText::Format(
			LOCTEXT("RelativeTimeHoursAgo", "{0} h ago"),
			FText::AsNumber(FMath::RoundToInt(Elapsed / 3600.0)));
	}

	return FText::Format(
		LOCTEXT("RelativeTimeDaysAgo", "{0} day(s) ago"),
		FText::AsNumber(FMath::RoundToInt(Elapsed / 86400.0)));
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

			// A subject that names nobody itself borrows the character's name from the
			// Narrative NPC profile it points at, so the story keeps owning the identity.
			if (const UNPCDefinition* Profile = Subject->GetNPCProfile())
			{
				if (!Profile->NPCName.IsEmpty())
				{
					return Profile->NPCName;
				}

				if (!Profile->NPCID.IsNone())
				{
					return FText::FromName(Profile->NPCID);
				}
			}
		}
	}

	// No authored name: print the short id, which is what the page did before a registry
	// existed. A row must always be labellable, so this never returns an empty text.
	return FText::FromString(SubjectId.ToString(EGuidFormats::Digits).Left(8).ToUpper());
}

UTerritoryRelationshipConsequenceSet* UTerritoryRelationshipLibrary::GetConsequenceSet(const UObject* WorldContextObject)
{
	// Authored content, like the registry: it describes consequences that other systems own.
	const UTerritoryDeveloperSettings* Settings = GetDefault<UTerritoryDeveloperSettings>();
	if (!Settings || Settings->RelationshipConsequences.IsNull())
	{
		return nullptr;
	}

	return Settings->RelationshipConsequences.LoadSynchronous();
}

TArray<FText> UTerritoryRelationshipLibrary::GetBandConsequences(const UObject* WorldContextObject,
	ETerritoryRelationshipBand Band)
{
	const UTerritoryRelationshipConsequenceSet* Set = GetConsequenceSet(WorldContextObject);
	if (!Set || Band == ETerritoryRelationshipBand::Unrecorded)
	{
		return TArray<FText>();
	}

	return Set->GetConsequences(Band);
}

UTerritorySubjectRegistry* UTerritoryRelationshipLibrary::GetSubjectRegistry(const UObject* WorldContextObject)
{
	// One door for the registry: the subject library owns how it is found (developer settings, or a
	// fixture's override), so a page and a producer can never disagree about who is authored.
	return UTerritorySubjectLibrary::GetSubjectRegistry(WorldContextObject);
}

FText UTerritoryRelationshipLibrary::ResolveSubjectName(const UObject* WorldContextObject, const FGuid& SubjectId)
{
	return GetSubjectNameText(GetSubjectRegistry(WorldContextObject), SubjectId);
}

UNPCDefinition* UTerritoryRelationshipLibrary::GetSubjectNPCProfile(const UObject* WorldContextObject, const FGuid& SubjectId)
{
	const UTerritorySubjectRegistry* Registry = GetSubjectRegistry(WorldContextObject);
	if (!Registry || !SubjectId.IsValid())
	{
		return nullptr;
	}

	const UTerritorySubjectDefinition* Subject = Registry->FindSubject(SubjectId);
	return Subject ? Subject->GetNPCProfile() : nullptr;
}

FText UTerritoryRelationshipLibrary::GetSubjectProfileText(const UObject* WorldContextObject, const FGuid& SubjectId)
{
	const UNPCDefinition* Profile = GetSubjectNPCProfile(WorldContextObject, SubjectId);
	if (!Profile)
	{
		// No bridge: the page says nothing rather than pretending the story knows this person.
		return FText::GetEmpty();
	}

	// Only what the profile actually owns is listed. Narrative Pro 2.5 does not reference
	// quests from UNPCDefinition, so claiming "quests" here would be inventing data.
	TArray<FString> Parts;
	Parts.Add(Profile->GetName());

	if (!Profile->Dialogue.IsNull())
	{
		Parts.Add(FString::Printf(TEXT("dialogue %s"), *Profile->Dialogue.GetAssetName()));
	}

	if (!Profile->TaggedDialogueSet.IsNull())
	{
		Parts.Add(FString::Printf(TEXT("tagged dialogue %s"), *Profile->TaggedDialogueSet.GetAssetName()));
	}

	return FText::FromString(FString::Join(Parts, TEXT("  |  ")));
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

FTerritoryRelationshipDirectorySummary UTerritoryRelationshipLibrary::BuildDirectorySummary(const UObject* WorldContextObject)
{
	const UTerritoryDeveloperSettings* Settings = GetDefault<UTerritoryDeveloperSettings>();
	const ETerritoryUnnamedSubjectPolicy Policy = Settings
		? Settings->RelationshipUnnamedPolicy
		: ETerritoryUnnamedSubjectPolicy::Hide;

	return BuildDirectorySummaryForPolicy(WorldContextObject, Policy);
}

void UTerritoryRelationshipLibrary::ApplyUnnamedSubjectPolicy(const UObject* WorldContextObject,
	TArray<FTerritoryRelationshipSubjectView>& Rows, ETerritoryUnnamedSubjectPolicy Policy)
{
	TSet<FGuid> AuthoredIds;
	UTerritorySubjectLibrary::CollectAuthoredSubjectIds(WorldContextObject, AuthoredIds);

	// Every row learns whether the campaign named its subject, whatever the policy then does with
	// it: a card can badge a named person, and a test can assert the classification directly.
	for (FTerritoryRelationshipSubjectView& Row : Rows)
	{
		Row.bAuthored = AuthoredIds.Contains(Row.SubjectId);
	}

	if (Policy == ETerritoryUnnamedSubjectPolicy::ShowAll)
	{
		return;
	}

	TArray<FTerritoryRelationshipSubjectView> Kept;
	TArray<FTerritoryRelationshipSubjectView> RollUps;
	TMap<FGameplayTag, int32> RollUpIndex;

	for (const FTerritoryRelationshipSubjectView& Row : Rows)
	{
		if (Row.bAuthored)
		{
			Kept.Add(Row);
			continue;
		}

		if (Policy == ETerritoryUnnamedSubjectPolicy::Hide)
		{
			// The ledger keeps their facts; the page simply does not list people nobody named.
			continue;
		}

		// Roll up by the kind of fact they left behind: a guard skirmish is one line, not sixteen.
		const FGameplayTag Key = Row.LastFactTag;
		if (int32* Existing = RollUpIndex.Find(Key))
		{
			FTerritoryRelationshipSubjectView& Target = RollUps[*Existing];
			Target.RolledUpSubjectCount += 1;
			Target.FactCount += Row.FactCount;
			Target.LastFactGameTimeSeconds = FMath::Max(Target.LastFactGameTimeSeconds, Row.LastFactGameTimeSeconds);
			Target.SubjectName = FText::Format(
				NSLOCTEXT("TerritoryRelationship", "UnnamedPeople", "{0} unnamed people  |  {1}"),
				FText::AsNumber(Target.RolledUpSubjectCount), GetTagDisplayText(Key));
			continue;
		}

		FTerritoryRelationshipSubjectView RollUp = Row;
		RollUp.bRolledUp = true;
		RollUp.RolledUpSubjectCount = 1;
		// A roll-up stands for many people: its id is nobody's id and its standing cannot be read as
		// one number, so the page says "unnamed" instead of inventing a relationship.
		RollUp.SubjectId = FGuid();
		RollUp.Standing = 0;
		RollUp.bStandingKnown = false;
		RollUp.Band = ETerritoryRelationshipBand::Unrecorded;
		RollUp.BandText = TerritoryRelationshipPrivate::BandTextFor(ETerritoryRelationshipBand::Unrecorded);
		RollUp.StandingFraction = 0.f;
		RollUp.StandingChangeCount = 0;
		RollUp.LastStandingReason = FText::GetEmpty();
		RollUp.SubjectName = FText::Format(
			NSLOCTEXT("TerritoryRelationship", "UnnamedPeople", "{0} unnamed people  |  {1}"),
			FText::AsNumber(1), GetTagDisplayText(Key));
		RollUpIndex.Add(Key, RollUps.Num());
		RollUps.Add(RollUp);
	}

	Rows = Kept;
	Rows.Append(RollUps);
	Rows.Sort([](const FTerritoryRelationshipSubjectView& A, const FTerritoryRelationshipSubjectView& B)
	{
		return FMath::Max(A.LastFactGameTimeSeconds, A.LastStandingGameTimeSeconds)
			> FMath::Max(B.LastFactGameTimeSeconds, B.LastStandingGameTimeSeconds);
	});
}

FTerritoryRelationshipDirectorySummary UTerritoryRelationshipLibrary::BuildDirectorySummaryForPolicy(const UObject* WorldContextObject, ETerritoryUnnamedSubjectPolicy Policy)
{
	FTerritoryRelationshipDirectorySummary Summary;

	const UTerritoryEvidenceLedgerSubsystem* Ledger = TerritoryRelationshipPrivate::GetLedger(WorldContextObject);
	const UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipPrivate::GetRelationships(WorldContextObject);
	if (!Ledger || !Relationships)
	{
		return Summary;
	}

	// Known means "this reader can answer". A client that has not received the ledger says so
	// through the flag, and the chips then print the reason instead of four zeroes.
	if (!Relationships->IsRelationshipLedgerReady())
	{
		return Summary;
	}

	Summary.bKnown = true;

	TSet<FGuid> Subjects;
	if (Ledger->IsEvidenceLedgerReady())
	{
		for (const FTerritoryEvidenceRecord& Record : Ledger->GetEvidenceRecords())
		{
			if (Record.SubjectId.IsValid())
			{
				Subjects.Add(Record.SubjectId);
			}
		}
	}

	TMap<FGuid, int32> Standings;
	for (const FTerritoryStandingEntry& Entry : Relationships->GetStandingEntries())
	{
		if (!Entry.SubjectId.IsValid())
		{
			continue;
		}

		Subjects.Add(Entry.SubjectId);
		Standings.Add(Entry.SubjectId, Entry.Standing);
	}

	Summary.KnownCount = Subjects.Num();

	TSet<FGuid> AuthoredIds;
	UTerritorySubjectLibrary::CollectAuthoredSubjectIds(WorldContextObject, AuthoredIds);

	for (const FGuid& SubjectId : Subjects)
	{
		const int32* Standing = Standings.Find(SubjectId);
		const ETerritoryRelationshipBand Band = TerritoryRelationshipPrivate::BandForStanding(
			Standing != nullptr, Standing ? *Standing : 0);

		const bool bAuthored = AuthoredIds.Contains(SubjectId);
		if (bAuthored)
		{
			++Summary.NamedCount;
		}
		else
		{
			++Summary.UnnamedCount;
		}

		// The chips count what the page draws: under Hide an unnamed person is not a row, and the
		// roll-up row they would share is the one that shows up in UnrecordedCount.
		if (Policy == ETerritoryUnnamedSubjectPolicy::Hide && !bAuthored)
		{
			continue;
		}

		switch (Band)
		{
		case ETerritoryRelationshipBand::Devoted:
		case ETerritoryRelationshipBand::Trusted:
			++Summary.TrustedCount;
			break;
		case ETerritoryRelationshipBand::Friendly:
			++Summary.FriendlyCount;
			break;
		case ETerritoryRelationshipBand::Suspicious:
		case ETerritoryRelationshipBand::Hostile:
		case ETerritoryRelationshipBand::Nemesis:
			++Summary.RivalCount;
			break;
		default:
			++Summary.UnrecordedCount;
			break;
		}
	}

	return Summary;
}

TArray<FTerritoryRelationshipMemoryView> UTerritoryRelationshipLibrary::BuildSubjectMemories(
	const UObject* WorldContextObject, const FGuid& SubjectId, int32 Limit)
{
	TArray<FTerritoryRelationshipMemoryView> Memories;

	if (!SubjectId.IsValid())
	{
		return Memories;
	}

	// Facts need the ledger; remembered choices do not. The relationship authority keeps its own
	// window precisely so a client can know what a character remembers about it before - or
	// without - the evidence ledger synchronising, and an empty timeline in that window would be
	// a lie about the campaign rather than a gap in the data.
	const UTerritoryEvidenceLedgerSubsystem* Ledger = TerritoryRelationshipPrivate::GetLedger(WorldContextObject);
	const bool bLedgerReady = Ledger && Ledger->IsEvidenceLedgerReady();

	TArray<FTerritoryEvidenceRecord> LedgerRecords;
	if (bLedgerReady)
	{
		LedgerRecords = Ledger->GetEvidenceRecords();
	}

	// The campaign clock is what the ledger stamps, so "2 hours ago" is measured on the same
	// clock the rows were written with. A world with no clock yet reports the raw time instead
	// of pretending everything happened just now.
	const double Now = UTerritoryEvidenceLedgerSubsystem::ResolveCampaignGameTime(WorldContextObject);

	// Facts and remembered choices are stamped by the same campaign clock, so one formatter
	// serves both kinds of memory. A world without a clock yet reports the raw time instead of
	// pretending everything happened just now.
	// One formatter for facts and remembered choices: two "ago" strings on one page is how a
	// screen starts reading like two different applications.
	auto DescribeAge = [WorldContextObject](double GameTimeSeconds) -> FText
	{
		return GetRelativeTimeText(WorldContextObject, GameTimeSeconds);
	};

	for (const FTerritoryEvidenceRecord& Record : LedgerRecords)
	{
		if (Record.SubjectId != SubjectId)
		{
			continue;
		}

		FTerritoryRelationshipMemoryView Memory;
		Memory.EvidenceTag = Record.EvidenceTag;
		Memory.Headline = TerritoryRelationshipPrivate::DescribeFact(Record);
		Memory.Weight = Record.Weight;
		Memory.GameTimeSeconds = Record.GameTimeSeconds;

		Memory.RelativeTimeText = DescribeAge(Record.GameTimeSeconds);

		Memories.Add(Memory);
	}

	// A choice a character remembers lives in the standing window, not in the evidence ledger.
	// Dialogue is exactly where those promises are made, so the profile reads both authorities
	// and keeps them separate: the ledger stays the record of what happened in the world, the
	// standing window stays the record of what one person remembers about the player.
	if (const UTerritoryRelationshipSubsystem* Relationship = TerritoryRelationshipPrivate::GetRelationships(WorldContextObject))
	{
		for (const FTerritoryStandingChange& Change : Relationship->GetPersistentState())
		{
			if (Change.SubjectId != SubjectId)
			{
				continue;
			}

			FTerritoryRelationshipMemoryView Memory;
			Memory.Headline = Change.Reason.IsEmpty()
				? FText::Format(LOCTEXT("MemoryChoiceNoReason", "A remembered choice moved standing by {0}."),
					FText::AsNumber(Change.Delta))
				: FText::Format(LOCTEXT("MemoryChoice", "{0}  ({1} standing)"),
					Change.Reason,
					FText::AsNumber(Change.Delta));
			// A choice is not a weighed world fact, so it carries no ledger weight. The row
			// prints the weight only when a fact actually has one.
			Memory.Weight = 0;
			Memory.GameTimeSeconds = Change.GameTimeSeconds;
			Memory.RelativeTimeText = DescribeAge(Change.GameTimeSeconds);
			Memories.Add(Memory);
		}
	}

	Memories.Sort([](const FTerritoryRelationshipMemoryView& A, const FTerritoryRelationshipMemoryView& B)
	{
		return A.GameTimeSeconds > B.GameTimeSeconds;
	});

	if (Limit > 0 && Memories.Num() > Limit)
	{
		Memories.SetNum(Limit);
	}

	return Memories;
}

FText UTerritoryRelationshipLibrary::GetBandDisplayText(ETerritoryRelationshipBand Band)
{
	return TerritoryRelationshipPrivate::BandTextFor(Band);
}

float UTerritoryRelationshipLibrary::GetStandingFraction(const int32 Standing)
{
	// The card's rail and the detail page's bar are the same rail: both ask here.
	return TerritoryRelationshipPrivate::FractionForStanding(Standing);
}

FLinearColor UTerritoryRelationshipLibrary::GetBandColor(ETerritoryRelationshipBand Band)
{
	switch (Band)
	{
	case ETerritoryRelationshipBand::Devoted:
		return FLinearColor(0.898f, 0.769f, 0.427f);
	case ETerritoryRelationshipBand::Trusted:
		return FLinearColor(0.404f, 0.784f, 0.514f);
	case ETerritoryRelationshipBand::Friendly:
		return FLinearColor(0.463f, 0.706f, 0.506f);
	case ETerritoryRelationshipBand::Neutral:
		return FLinearColor(0.690f, 0.686f, 0.643f);
	case ETerritoryRelationshipBand::Suspicious:
		return FLinearColor(0.898f, 0.741f, 0.373f);
	case ETerritoryRelationshipBand::Hostile:
		return FLinearColor(0.863f, 0.427f, 0.353f);
	case ETerritoryRelationshipBand::Nemesis:
		return FLinearColor(0.784f, 0.243f, 0.212f);
	default:
		return FLinearColor(0.541f, 0.565f, 0.549f);
	}
}

FName UTerritoryRelationshipLibrary::GetBandIconName(ETerritoryRelationshipBand Band)
{
	switch (Band)
	{
	case ETerritoryRelationshipBand::Devoted:
		return FName(TEXT("gem"));
	case ETerritoryRelationshipBand::Trusted:
		return FName(TEXT("shield"));
	case ETerritoryRelationshipBand::Friendly:
		return FName(TEXT("handshake"));
	case ETerritoryRelationshipBand::Neutral:
		return FName(TEXT("circle-dot"));
	case ETerritoryRelationshipBand::Suspicious:
		return FName(TEXT("eye-off"));
	case ETerritoryRelationshipBand::Hostile:
		return FName(TEXT("skull"));
	case ETerritoryRelationshipBand::Nemesis:
		return FName(TEXT("skull"));
	default:
		return NAME_None;
	}
}

FName UTerritoryRelationshipLibrary::GetDimensionIconName(int32 AxisIndex)
{
	switch (AxisIndex)
	{
	case 0:
		return FName(TEXT("handshake"));
	case 1:
		return FName(TEXT("star"));
	case 2:
		return FName(TEXT("skull"));
	case 3:
		return FName(TEXT("sparkles"));
	default:
		return NAME_None;
	}
}

TSoftObjectPtr<UTexture2D> UTerritoryRelationshipLibrary::GetIconTexture(const FName& IconName)
{
	if (IconName.IsNone())
	{
		return TSoftObjectPtr<UTexture2D>();
	}

	// The kit is a folder of same-named textures, so the name is the whole address. Soft
	// because a page may ask for a dozen icons it never draws in one frame.
	const FString ObjectPath = FString::Printf(TEXT("/Game/TerritoryFramework/UI/Icons/%s.%s"),
		*IconName.ToString(), *IconName.ToString());
	return TSoftObjectPtr<UTexture2D>(FSoftObjectPath(ObjectPath));
}

#undef LOCTEXT_NAMESPACE
