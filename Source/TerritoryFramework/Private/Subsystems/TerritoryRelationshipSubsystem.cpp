// Copyright (c) TerritoryFramework. All Rights Reserved.

#include "Subsystems/TerritoryRelationshipSubsystem.h"

#include "Engine/World.h"
#include "Subsystems/TerritoryDiplomacySubsystem.h"
#include "Subsystems/TerritoryEvidenceLedgerSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerritoryRelationships, Log, All);

FGuid UTerritoryRelationshipSubsystem::MakeStandingContextId(const FString& Key)
{
	return FGuid::NewDeterministicGuid(TEXT("TerritoryFramework.StandingContext|") + Key);
}

void UTerritoryRelationshipSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Changes.Reset();
	Entries.Reset();
	bStandingKnown = false;
	RecordedChanges = 0;
	EvictedChanges = 0;
}

void UTerritoryRelationshipSubsystem::Deinitialize()
{
	Changes.Reset();
	Entries.Reset();

	Super::Deinitialize();
}

void UTerritoryRelationshipSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// The server knows the campaign's standing as soon as it starts playing. A client only
	// knows it once the World State publishes the window, so its empty list means "unknown".
	if (InWorld.GetNetMode() != NM_Client)
	{
		bStandingKnown = true;
	}
}

bool UTerritoryRelationshipSubsystem::CanMutateRelationships(const UWorld* World) const
{
	return World && World->GetNetMode() != NM_Client;
}

double UTerritoryRelationshipSubsystem::GetCampaignGameTime() const
{
	// One recipe for campaign time across the plugin: the evidence ledger's resolver.
	return UTerritoryEvidenceLedgerSubsystem::ResolveCampaignGameTime(this);
}

int32 UTerritoryRelationshipSubsystem::FindEntryIndex(const FGuid& SubjectId) const
{
	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		if (Entries[Index].SubjectId == SubjectId)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool UTerritoryRelationshipSubsystem::HasContextBeenApplied(const FGuid& SubjectId, const FGuid& ContextId) const
{
	if (!ContextId.IsValid())
	{
		return false;
	}

	// The guard list outlives the window: a once-per-campaign choice stays refused even after
	// its row was evicted, which keeps a replay from paying out twice.
	if (AppliedContexts.Contains(ContextId))
	{
		return true;
	}

	for (const FTerritoryStandingChange& Change : Changes)
	{
		if (Change.SubjectId == SubjectId && Change.ContextId == ContextId)
		{
			return true;
		}
	}
	return false;
}

FTerritoryStandingMutationResult UTerritoryRelationshipSubsystem::AdjustStanding(const FGuid& SubjectId, int32 Delta,
	FGuid ContextId, const FText& Reason, FTerritoryStandingDimensions DimensionDelta)
{
	FTerritoryStandingMutationResult Result;

	if (!CanMutateRelationships(GetWorld()))
	{
		Result.FailureReason = NSLOCTEXT("TerritoryRelationships", "NoAuthority",
			"Only the server moves a character's standing.");
		return Result;
	}

	if (!SubjectId.IsValid())
	{
		Result.FailureReason = NSLOCTEXT("TerritoryRelationships", "NoSubject",
			"A standing change needs a subject; this call had none.");
		return Result;
	}

	// A choice that moves nothing records nothing; a choice that moves an axis without moving
	// the headline number is a real memory ("she respects you more, but does not trust you
	// further yet"), so it is written as a zero-delta change.
	if (Delta == 0 && !DimensionDelta.bRecorded)
	{
		Result.FailureReason = NSLOCTEXT("TerritoryRelationships", "NoChange",
			"A standing change of zero records nothing.");
		return Result;
	}

	const int32 EntryIndex = FindEntryIndex(SubjectId);
	const int32 CurrentStanding = EntryIndex == INDEX_NONE ? 0 : Entries[EntryIndex].Standing;

	if (EntryIndex != INDEX_NONE)
	{
		Result.Entry = Entries[EntryIndex];
	}
	else
	{
		Result.Entry.SubjectId = SubjectId;
	}

	// A replayed choice resolves to the same context: the end state the caller asked for
	// already holds, so nothing is written and nothing is broadcast.
	if (HasContextBeenApplied(SubjectId, ContextId))
	{
		Result.bSuccess = true;
		Result.bAlreadyApplied = true;
		return Result;
	}

	const int32 TargetStanding = FMath::Clamp(CurrentStanding + Delta, -MaximumStanding, MaximumStanding);
	const int32 AppliedDelta = TargetStanding - CurrentStanding;
	if (AppliedDelta == 0 && !DimensionDelta.bRecorded)
	{
		Result.FailureReason = FText::Format(NSLOCTEXT("TerritoryRelationships", "AtLimit",
			"Standing for this character is already at its limit ({0})."),
			FText::AsNumber(CurrentStanding));
		return Result;
	}

	FTerritoryStandingChange Change;
	Change.SubjectId = SubjectId;
	Change.Delta = AppliedDelta;
	Change.StandingAfter = TargetStanding;
	Change.ContextId = ContextId;
	Change.GameTimeSeconds = GetCampaignGameTime();
	Change.Reason = Reason;
	Change.DimensionDelta = DimensionDelta;
	Changes.Add(Change);
	++RecordedChanges;
	RememberAppliedContext(ContextId);

	FTerritoryStandingEntry& Entry = EntryIndex == INDEX_NONE
		? Entries.AddDefaulted_GetRef()
		: Entries[EntryIndex];
	Entry.SubjectId = SubjectId;
	Entry.Standing = TargetStanding;
	Entry.ChangeCount += 1;
	Entry.LastChangeGameTimeSeconds = Change.GameTimeSeconds;
	Entry.LastReason = Change.Reason;
	Entry.Dimensions.Accumulate(DimensionDelta);

	EnforceRetention();

	UE_LOG(LogTerritoryRelationships, Verbose,
		TEXT("[Relationships] standing for %s moved by %d to %d (%d subject(s) tracked)."),
		*SubjectId.ToString(EGuidFormats::Short), AppliedDelta, TargetStanding, Entries.Num());

	OnStandingChanged.Broadcast(Change);

	Result.bSuccess = true;
	Result.Entry = Entry;
	return Result;
}

FTerritoryStandingMutationResult UTerritoryRelationshipSubsystem::ApplyRelationshipChoice(const FGuid& SubjectId,
	int32 Delta, FTerritoryStandingDimensions DimensionDelta, FGameplayTag FactionTag, int32 FactionReputationDelta,
	FGuid ContextId, const FText& Reason)
{
	FTerritoryStandingMutationResult Result = AdjustStanding(SubjectId, Delta, ContextId, Reason, DimensionDelta);
	if (!Result.bSuccess)
	{
		return Result;
	}

	// A repeated choice is a no-op for the whole choice, not only for its standing half: the
	// faction reputation is part of the same commit. AdjustStanding answers "already applied"
	// as a success, so without this the dialogue could hand out reputation on every replay.
	if (Result.bAlreadyApplied)
	{
		return Result;
	}

	// The faction half goes through the authority that already owns reputation. A choice
	// that names no faction, or moves no reputation, simply has no faction half.
	if (FactionTag.IsValid() && FactionReputationDelta != 0)
	{
		if (UTerritoryDiplomacySubsystem* Diplomacy = GetDiplomacy())
		{
			Diplomacy->AddReputation(FactionTag, FactionReputationDelta);

			// The window keeps the faction half, so the Dossier can say which faction moved
			// with the same choice instead of showing a standing number with no explanation.
			if (Changes.Num() > 0)
			{
				FTerritoryStandingChange& Last = Changes.Last();
				Last.FactionTag = FactionTag;
				Last.FactionReputationDelta = FactionReputationDelta;
			}

			UE_LOG(LogTerritoryRelationships, Log,
				TEXT("[Relationships] choice '%s' moved faction %s reputation by %d."),
				*ContextId.ToString(EGuidFormats::Short), *FactionTag.ToString(), FactionReputationDelta);
		}
		else
		{
			UE_LOG(LogTerritoryRelationships, Warning,
				TEXT("[Relationships] choice '%s' named faction %s but this world has no diplomacy authority."),
				*ContextId.ToString(EGuidFormats::Short), *FactionTag.ToString());
		}
	}

	return Result;
}

int32 UTerritoryRelationshipSubsystem::GetStanding(const FGuid& SubjectId) const
{
	const int32 EntryIndex = FindEntryIndex(SubjectId);
	return EntryIndex == INDEX_NONE ? 0 : Entries[EntryIndex].Standing;
}

bool UTerritoryRelationshipSubsystem::GetStandingEntry(const FGuid& SubjectId, FTerritoryStandingEntry& OutEntry) const
{
	const int32 EntryIndex = FindEntryIndex(SubjectId);
	if (EntryIndex == INDEX_NONE)
	{
		return false;
	}

	OutEntry = Entries[EntryIndex];
	return true;
}

FTerritoryStandingSummary UTerritoryRelationshipSubsystem::GetSummary() const
{
	FTerritoryStandingSummary Summary;
	Summary.bStandingKnown = bStandingKnown;
	Summary.SubjectCount = Entries.Num();

	for (const FTerritoryStandingChange& Change : Changes)
	{
		Summary.TotalDelta += Change.Delta;
	}

	return Summary;
}

void UTerritoryRelationshipSubsystem::RestorePersistentState(const TArray<FTerritoryStandingChange>& InChanges)
{
	Changes = InChanges;
	RebuildEntries();

	// A restored window is knowledge, even on a client: the rows came from the authority.
	bStandingKnown = true;
}

void UTerritoryRelationshipSubsystem::RestoreRememberedContexts(const TArray<FGuid>& InContexts)
{
	AppliedContexts.Reset();

	if (MaxRememberedContexts <= 0)
	{
		return;
	}

	for (const FGuid& ContextId : InContexts)
	{
		if (ContextId.IsValid() && !AppliedContexts.Contains(ContextId))
		{
			AppliedContexts.Add(ContextId);
		}
	}

	if (AppliedContexts.Num() > MaxRememberedContexts)
	{
		AppliedContexts.RemoveAt(0, AppliedContexts.Num() - MaxRememberedContexts, EAllowShrinking::No);
	}
}

void UTerritoryRelationshipSubsystem::RememberAppliedContext(const FGuid& ContextId)
{
	if (!ContextId.IsValid() || MaxRememberedContexts <= 0)
	{
		return;
	}

	if (AppliedContexts.Contains(ContextId))
	{
		return;
	}

	AppliedContexts.Add(ContextId);

	if (AppliedContexts.Num() > MaxRememberedContexts)
	{
		const int32 Excess = AppliedContexts.Num() - MaxRememberedContexts;
		AppliedContexts.RemoveAt(0, Excess, EAllowShrinking::No);
	}
}

void UTerritoryRelationshipSubsystem::EnforceRetention()
{
	if (MaxStandingChanges <= 0)
	{
		return;
	}

	if (Changes.Num() <= MaxStandingChanges)
	{
		return;
	}

	const int32 Excess = Changes.Num() - MaxStandingChanges;

	// Every evicted row leaves its context id behind before it goes: the row is a projection of
	// recent activity, the guard is what stops a replay from paying out twice.
	for (int32 Index = 0; Index < Excess; ++Index)
	{
		RememberAppliedContext(Changes[Index].ContextId);
	}

	Changes.RemoveAt(0, Excess, EAllowShrinking::No);
	EvictedChanges += Excess;

	// Dropped rows stop being replay guards as well: an old context that comes back after
	// the window moved on will move the standing again, which the log says out loud.
	UE_LOG(LogTerritoryRelationships, Warning,
		TEXT("[Relationships] standing window exceeded %d row(s); evicted %d oldest change(s). Recorded %d, evicted %d."),
		MaxStandingChanges, Excess, RecordedChanges, EvictedChanges);
}

void UTerritoryRelationshipSubsystem::RebuildEntries()
{
	Entries.Reset();

	for (const FTerritoryStandingChange& Change : Changes)
	{
		const int32 EntryIndex = FindEntryIndex(Change.SubjectId);
		FTerritoryStandingEntry& Entry = EntryIndex == INDEX_NONE
			? Entries.AddDefaulted_GetRef()
			: Entries[EntryIndex];

		Entry.SubjectId = Change.SubjectId;
		Entry.Standing = Change.StandingAfter;
		Entry.ChangeCount += 1;
		Entry.LastChangeGameTimeSeconds = Change.GameTimeSeconds;
		Entry.LastReason = Change.Reason;

		// Dimensions are rebuilt from the same rows, so a restored campaign reads the same
		// axes a live session would: the window is the only record, there is no second copy.
		Entry.Dimensions.Accumulate(Change.DimensionDelta);
	}
}

FTerritoryStandingDimensions UTerritoryRelationshipSubsystem::GetStandingDimensions(const FGuid& SubjectId) const
{
	const int32 EntryIndex = FindEntryIndex(SubjectId);
	return EntryIndex == INDEX_NONE ? FTerritoryStandingDimensions() : Entries[EntryIndex].Dimensions;
}

UTerritoryDiplomacySubsystem* UTerritoryRelationshipSubsystem::GetDiplomacy() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UTerritoryDiplomacySubsystem>() : nullptr;
}
