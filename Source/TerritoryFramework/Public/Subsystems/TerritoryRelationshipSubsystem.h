// Copyright (c) TerritoryFramework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/TerritoryStandingTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerritoryRelationshipSubsystem.generated.h"

class UTerritoryDiplomacySubsystem;

/**
 * The campaign's record of how named people feel about the player.
 *
 * Why this exists: Narrative Pro 2.5 has no per-character relationship record of any kind
 * (its faction attitude comes from `UArsenalStatics::GetAttitude`, and there is no
 * relationship/standing/reputation class in its source). Faction reputation already has an
 * owner in this plugin - `UTerritoryDiplomacySubsystem` - and this subsystem does not
 * duplicate it: a relationship choice routes its faction part through `AddReputation`.
 *
 * What this subsystem owns: the per-subject standing window. It is server authoritative
 * (clients receive it through the World State projection), saved with the campaign, and
 * idempotent per choice context, so a replayed dialogue choice cannot move a subject twice.
 */
UCLASS()
class TERRITORYFRAMEWORK_API UTerritoryRelationshipSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	//~ End USubsystem

	/**
	 * Deterministic id for one relationship choice, so replaying the same authored choice
	 * (a save restore, a re-fired dialogue event) resolves to the same context.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	static FGuid MakeStandingContextId(const FString& Key);

	/**
	 * Moves one subject's standing. A repeated context is reported, never applied twice.
	 *
	 * DimensionDelta is optional: a choice may move a person's trust without moving the
	 * headline number, and that is recorded (as a zero-delta change) rather than dropped.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Territory|Relationships")
	FTerritoryStandingMutationResult AdjustStanding(const FGuid& SubjectId, int32 Delta, FGuid ContextId,
		const FText& Reason, FTerritoryStandingDimensions DimensionDelta);

	/**
	 * The composed choice a designer authors on a dialogue node: the subject's standing, the
	 * separate axes the choice moved, and - when a faction is named - that faction's reputation
	 * through the diplomacy authority.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Territory|Relationships")
	FTerritoryStandingMutationResult ApplyRelationshipChoice(const FGuid& SubjectId, int32 Delta,
		FTerritoryStandingDimensions DimensionDelta, FGameplayTag FactionTag, int32 FactionReputationDelta,
		FGuid ContextId, const FText& Reason);

	/** The axes this subject's recorded choices have moved, accumulated. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	FTerritoryStandingDimensions GetStandingDimensions(const FGuid& SubjectId) const;

	/** False on a client that has not received the published window: "unknown", not "nobody". */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	bool IsRelationshipLedgerReady() const { return bStandingKnown; }

	/** The subject's standing, or 0 when the campaign has never moved it. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	int32 GetStanding(const FGuid& SubjectId) const;

	/** True when the campaign has a record for this subject. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	bool GetStandingEntry(const FGuid& SubjectId, FTerritoryStandingEntry& OutEntry) const;

	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	TArray<FTerritoryStandingEntry> GetStandingEntries() const { return Entries; }

	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	int32 GetTrackedSubjectCount() const { return Entries.Num(); }

	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	int32 GetRecordedChangeCount() const { return RecordedChanges; }

	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	int32 GetEvictedChangeCount() const { return EvictedChanges; }

	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	FTerritoryStandingSummary GetSummary() const;

	/** Fired on the authority whenever a standing actually moves. */
	UPROPERTY(BlueprintAssignable, Category = "Territory|Relationships")
	FOnTerritoryStandingChanged OnStandingChanged;

	/** The save window. Bounded: see MaxStandingChanges. */
	const TArray<FTerritoryStandingChange>& GetPersistentState() const { return Changes; }

	/** Rebuilds the derived entries from a saved (or replicated) window. */
	void RestorePersistentState(const TArray<FTerritoryStandingChange>& InChanges);

	/**
	 * Choice contexts this campaign has already paid out, oldest first.
	 *
	 * The change window is bounded, so a row can be evicted while the campaign still has to
	 * remember the choice was made; the save mirror carries these ids for that reason.
	 */
	const TArray<FGuid>& GetRememberedContexts() const { return AppliedContexts; }

	/** Seeds the replay guards from a saved campaign, keeping the newest past the bound. */
	void RestoreRememberedContexts(const TArray<FGuid>& InContexts);

	/** How many changes the campaign window keeps before the oldest is dropped. */
	UPROPERTY(EditDefaultsOnly, Category = "Territory|Relationships", meta = (ClampMin = "8"))
	int32 MaxStandingChanges = 512;

	/** Standing is clamped to this magnitude, so a broken choice cannot run away with it. */
	UPROPERTY(EditDefaultsOnly, Category = "Territory|Relationships", meta = (ClampMin = "1"))
	int32 MaximumStanding = 1000;

private:
	bool CanMutateRelationships(const UWorld* World) const;
	double GetCampaignGameTime() const;
	int32 FindEntryIndex(const FGuid& SubjectId) const;
	bool HasContextBeenApplied(const FGuid& SubjectId, const FGuid& ContextId) const;
	/** Remembers a context id as applied, trimming the oldest when the guard list is full. */
	void RememberAppliedContext(const FGuid& ContextId);

	void EnforceRetention();
	void RebuildEntries();
	UTerritoryDiplomacySubsystem* GetDiplomacy() const;

	/**
	 * Context ids this campaign has already applied, kept past the change window.
	 *
	 * The change window is a bounded projection of recent activity, but the replay guard has to
	 * outlive it: a once-per-campaign choice whose row was evicted must still refuse to move the
	 * standing a second time. Only the ids are kept here, not the changes themselves.
	 */
	UPROPERTY(SaveGame)
	TArray<FGuid> AppliedContexts;

	/** How many context ids stay remembered after their change row left the window. */
	UPROPERTY(EditDefaultsOnly, Category = "Territory|Relationships",
		meta = (ClampMin = "0", ClampMax = "65536",
			ToolTip = "Replay guards kept after their change row is evicted. Set to 0 to let the window alone decide."))
	int32 MaxRememberedContexts = 4096;

	/** Accepted changes, oldest first. Dropped changes stop being replay guards too. */
	TArray<FTerritoryStandingChange> Changes;

	/** Derived from Changes: one entry per subject, in first-seen order. */
	TArray<FTerritoryStandingEntry> Entries;

	bool bStandingKnown = false;
	int32 RecordedChanges = 0;
	int32 EvictedChanges = 0;

	friend class FTFRelationshipContract;
	friend class FTFRelationshipPersistence;
};
