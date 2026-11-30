#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "NarrativeSavableActor.h"
#include "Core/TerritoryDiplomacyTypes.h"
#include "Core/TerritoryEvidenceTypes.h"
#include "Core/TerritoryCollectibleTypes.h"
#include "Core/TerritoryAchievementTypes.h"
#include "Core/TerritoryStandingTypes.h"
#include "Combat/TerritoryCounterAttackTypes.h"
#include "Subsystems/TerritoryEconomySubsystem.h"
#include "Core/TerritoryTransactionSnapshot.h"
#include "Core/TerritoryUpgradeTypes.h"
#include "TerritoryWorldState.generated.h"

class ATerritoryVolume;
class UTerritoryCityDefinition;
class UTerritoryDefinition;

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTerritoryProductionStateChanged);

/** Replicated snapshot of a faction's economy parameters. */
USTRUCT(BlueprintType)
struct FReplicatedFactionEconomy
{
	GENERATED_BODY()

	/** Exact Narrative faction represented by this setting or result. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Economy")
	FGameplayTag Faction;

	/** Reserved for compatibility; currency is stored in Narrative character inventories. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Economy")
	int32 Treasury = 0;

	/** Currency income projected for one economy update. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Economy")
	int32 IncomePerTick = 0;

	/** Currency costs projected for one economy update. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Economy")
	int32 CostsPerTick = 0;

	/** Number of Territories included in this summary. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Economy")
	int32 TerritoryCount = 0;
};

/**
 * Replicated transaction record for audit trail.
 */
USTRUCT(BlueprintType)
struct FReplicatedTransaction
{
	GENERATED_BODY()

	/** Unique ID identifying this verified economy transaction. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Transaction")
	FGuid TransactionID;

	/** Exact Narrative faction represented by this setting or result. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Transaction")
	FGameplayTag Faction;

	/** Kind of operation or record represented by this entry. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Transaction")
	ETerritoryTransactionType Type = ETerritoryTransactionType::Income;

	/** Amount involved in this resource or currency operation. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Transaction")
	int32 Amount = 0;

	/** Narrative currency balance observed after this transaction. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Transaction")
	int32 BalanceAfter = 0;

	/** Campaign-clock timestamp for this record, rather than wall-clock time. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Transaction")
	double GameTime = 0.0;

	/** Explanation of the reported decision or result. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Transaction")
	FString Reason;

	/** Territory from which this event, effect or transfer originates. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Transaction")
	FGameplayTag SourceTerritory;
};

/**
 * Replicated treaty record with full metadata.
 */
USTRUCT(BlueprintType)
struct FReplicatedTreaty
{
	GENERATED_BODY()

	/** Unique saved identity for this treaty record. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Diplomacy")
	FGuid TreatyID;

	/** First Narrative faction in this relationship pair. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Diplomacy")
	FGameplayTag FactionA;

	/** Second Narrative faction in this relationship pair. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Diplomacy")
	FGameplayTag FactionB;

	/** State represented by this record; use the field's enum choices to interpret it. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Diplomacy")
	EDiplomacyState State = EDiplomacyState::None;

	/** Campaign-clock time when this treaty was signed. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Diplomacy")
	double SignedGameTime = 0.0;

	/** Campaign-clock time at which this timed record expires. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Diplomacy")
	double ExpiryGameTime = -1.0;

	/** Whether this record has no timed expiry. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Diplomacy")
	bool bPermanent = true;

	/** True when reputation owns this treaty. False protects a quest-authored treaty. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Diplomacy")
	bool bReputationDerived = false;

	/** Observation of Narrative attitudes; restoring this row must not write attitudes. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Diplomacy")
	bool bNarrativeObserved = false;
};

/**
 * Replicated active capture summary for a territory.
 */
USTRUCT(BlueprintType)
struct FReplicatedCaptureSummary
{
	GENERATED_BODY()

	/** Stable Territory GameplayTag used by lookups, Narrative conditions and hierarchy references. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Capture")
	FGameplayTag TerritoryTag;

	/** Stable actor identity used when the territory is streamed or its tag changes. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Capture")
	FGuid TerritoryGUID;

	/** Exact authored parent used to evaluate availability while World Partition unloads it. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Capture")
	FGameplayTag ParentTerritoryTag;

	/** Stable presentation survives actor streaming; it is copied from the Definition. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Capture|Directory")
	FText DisplayName;

	/** Whether this entry represents a City, District or Place. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Capture|Directory")
	ETerritoryHierarchyLevel HierarchyLevel = ETerritoryHierarchyLevel::Place;

	/** Authored direct-child count. Child identities remain hidden while locked. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Capture|Directory")
	int32 TotalChildren = 0;

	/** True when the row was reconciled with a Territory Definition asset. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Capture|Directory")
	bool bDefinitionBacked = false;

	/** Narrative faction that currently owns the target Territory. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Capture")
	FGameplayTag CurrentOwner;

	/** Read projection only; the Territory's OwnershipData owns the durable history. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Territory|Capture|History")
	FGameplayTagContainer FormerOwningFactions;

	/**
	 * Read projection only; the Territory's OwnershipData owns the durable history.
	 *
	 * The faction that physically took this Place. It is published alongside CapturedFor so a
	 * client can ask "which Places did I win for the faction that betrayed me?" without loading
	 * the Territory: a Place the player is not standing in may be unloaded, and an unloaded
	 * Territory actor cannot answer, while this directory still can.
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Territory|Capture|History")
	FGameplayTag CapturedBy;

	/** Read projection only; see CapturedBy. Equal to CurrentOwner for a solo capture. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category="Territory|Capture|History")
	FGameplayTag CapturedFor;

	/** Faction currently represented by this capture contest. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Capture")
	FGameplayTag ContestingFaction;

	/** Control progress represented by this result; read with its current state and owner. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Capture")
	float ControlProgress = 0.f;

	/** State represented by this record; use the field's enum choices to interpret it. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Capture")
	ETerritoryState State = ETerritoryState::Unclaimed;

	/** Story access state, such as Locked or Unlocked; separate from who owns the Territory. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Capture")
	ETerritoryAvailability Availability = ETerritoryAvailability::Unlocked;
};

/**
 * Replicated faction reputation entry.
 */
USTRUCT(BlueprintType)
struct FReplicatedFactionReputation
{
	GENERATED_BODY()

	/** Exact Narrative faction represented by this setting or result. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Diplomacy")
	FGameplayTag Faction;

	/** Current reputation value for this faction relationship. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Diplomacy")
	int32 Reputation = 0;
};

/**
 * Replicated, Narrative-savable snapshot of multiplayer-visible territory state.
 * ExportPersistentState pulls current subsystem data at save boundaries. Live
 * subsystem delegates and explicit production publication keep replicated read
 * models current between saves.
 *
 * Place at most one instance in the level (or auto-spawn from GameMode).
 */
UCLASS(BlueprintType, Blueprintable)
class TERRITORYFRAMEWORK_API ATerritoryWorldState : public AActor, public INarrativeSavableActor
{
	GENERATED_BODY()

public:
	ATerritoryWorldState();
	virtual void PreReplication(IRepChangedPropertyTracker& ChangedPropertyTracker) override;
	/** False until a complete supported history snapshot arrives; empty history is not proof of readiness. */
	UFUNCTION(BlueprintPure, Category="Territory|Transaction")
	bool IsTransactionHistoryReady() const;

	/**
	 * False on a client until the authoritative strategic directory has actually been received.
	 *
	 * The directory is replicated, but "no rows yet" and "the server holds no rows" are the same
	 * empty array, so a client cannot tell a genuine zero from a hydration gap by looking at the
	 * contents. Counting rows would therefore answer "this faction holds nothing" during join and
	 * again after a reconnect, which is a false statement about another faction's holdings rather
	 * than an unknown one. Consumers that gate story, capture or assault decisions must treat a
	 * false result as unavailable instead of as a zero count.
	 *
	 * A server is always ready: its directory is the authority, and RegisterDefinitionHierarchy
	 * seeds every authored CampaignCities row before any client can connect.
	 */
	UFUNCTION(BlueprintPure, Category="Territory|Capture|Hierarchy",
		meta=(DisplayName="Is Capture Directory Ready"))
	bool IsCaptureDirectoryReady() const;
	virtual void PostLoad() override;
	virtual void Serialize(FArchive& Ar) override;
#if WITH_EDITOR
	virtual bool CanChangeIsSpatiallyLoadedFlag() const override { return false; }
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif

	/** Resolve the single strategic read-model actor for this world. */
	UFUNCTION(BlueprintPure, Category="Territory|World State",
		meta=(WorldContext="WorldContextObject", DisplayName="Get Territory World State"))
	static ATerritoryWorldState* FindTerritoryWorldState(
		const UObject* WorldContextObject);

	// INarrativeSavableActor
	virtual FGuid GetActorGUID_Implementation() const override;
	virtual void SetActorGUID_Implementation(const FGuid& NewGUID) override;
	virtual void PrepareForSave_Implementation() override;
	virtual void Load_Implementation() override;
	virtual bool ShouldRespawn_Implementation() const override;

	// ─── Economy API (server-authoritative) ───

	/** Projection writer used by the economy authority. Blueprint must mutate the economy subsystem. */
	void SetFactionTreasury(const FGameplayTag& Faction, const FTerritoryTreasury& Treasury);

	/** Return the faction's currency value from the current replicated account snapshot. */
	UFUNCTION(BlueprintPure, Category = "Territory|Economy")
	FTerritoryTreasury GetFactionTreasury(const FGameplayTag& Faction) const;

	/** Return factions represented in the current replicated economy snapshot. */
	UFUNCTION(BlueprintPure, Category = "Territory|Economy")
	TArray<FGameplayTag> GetAllFactionsWithEconomy() const;

	/** Projection writer used by the economy authority; not a gameplay mutation API. */
	void SetProductionState(
		const TArray<FTerritoryProductionCheckpoint>& Checkpoints,
		const TArray<FTerritoryProductionSiteRecord>& Sites,
		const TArray<FTerritoryFactionResourceSnapshot>& ResourceSnapshots);

	/** Return production-site summaries from the current world snapshot. */
	UFUNCTION(BlueprintPure, Category = "Territory|Economy|Resources")
	TArray<FTerritoryProductionSiteRecord> GetProductionSites() const { return ReplicatedProductionSites; }

	/** Return production-site summaries belonging to this Narrative faction. */
	UFUNCTION(BlueprintPure, Category = "Territory|Economy|Resources")
	TArray<FTerritoryProductionSiteRecord> GetProductionSitesForFaction(const FGameplayTag& Faction) const;

	/** Read the faction's available Narrative resource storage and item quantities. */
	UFUNCTION(BlueprintPure, Category = "Territory|Economy|Resources")
	FTerritoryFactionResourceSnapshot GetFactionResourceSnapshot(const FGameplayTag& Faction) const;

	// ─── Transaction API (server-authoritative) ───

	/** Projection writer used by the economy authority; not a gameplay mutation API. */
	void RecordTransaction(const FReplicatedTransaction& Transaction);

	/** Return recent retained economy transactions. */
	UFUNCTION(BlueprintPure, Category = "Territory|Transaction")
	TArray<FReplicatedTransaction> GetTransactionHistory(const FGameplayTag& Faction, int32 MaxEntries = 50) const;

	// ─── Treaty API (server-authoritative) ───

	/** Projection writer used by the diplomacy authority. Blueprint must mutate that subsystem. */
	void SetTreaty(const FReplicatedTreaty& Treaty);

	/** Projection writer used by the diplomacy authority. Blueprint must mutate that subsystem. */
	void RemoveTreaty(const FGuid& TreatyID);

	/** Return the treaty records currently available to this world or replicated snapshot. */
	UFUNCTION(BlueprintPure, Category = "Territory|Diplomacy")
	TArray<FReplicatedTreaty> GetAllTreaties() const;

	/** Find the treaty between the two exact Narrative factions in the current world snapshot. */
	UFUNCTION(BlueprintPure, Category = "Territory|Diplomacy")
	FReplicatedTreaty GetTreatyBetween(const FGameplayTag& FactionA, const FGameplayTag& FactionB) const;

	// ─── Reputation API (server-authoritative) ───

	/** Projection writer used by the diplomacy authority. Blueprint must mutate that subsystem. */
	void SetReputation(const FGameplayTag& Faction, int32 Value);

	/** Return the recorded reputation value for the selected faction. */
	UFUNCTION(BlueprintPure, Category = "Territory|Diplomacy")
	int32 GetReputation(const FGameplayTag& Faction) const;

	// ─── Evidence Ledger API (server-authoritative) ───

	/**
	 * Projection writer used by the evidence ledger authority. Blueprint must record a
	 * fact through UTerritoryEvidenceLedgerSubsystem; this only publishes the read model.
	 */
	void PublishEvidenceLedger();

	/** Return the evidence window this world has published or received. */
	UFUNCTION(BlueprintPure, Category = "Territory|Evidence")
	TArray<FTerritoryEvidenceRecord> GetEvidenceLedger() const;

	/**
	 * False on a client until the evidence ledger has actually been received.
	 *
	 * "No facts yet" and "the ledger has not replicated yet" are the same empty array,
	 * so a client cannot tell a real zero from a hydration gap by looking at contents.
	 * Consumers must treat a false result as unknown rather than as "no evidence".
	 * A server is always ready: its ledger is the authority.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Evidence",
		meta=(DisplayName="Is Evidence Ledger Ready"))
	bool IsEvidenceLedgerReady() const;

	// ─── Collectible Findings API (server-authoritative) ───

	/**
	 * Projection writer used by the collectible authority. Blueprint must record a
	 * finding through UTerritoryCollectibleSubsystem; this only publishes the read model.
	 */
	void PublishCollectibleFindings();

	/** Return the finding window this world has published or received. */
	UFUNCTION(BlueprintPure, Category = "Territory|Collectibles")
	TArray<FTerritoryCollectibleFinding> GetCollectibleFindings() const;

	/**
	 * False on a client until the findings have actually been received.
	 *
	 * "Nothing found yet" and "the findings have not replicated yet" are the same empty
	 * array, so a client cannot tell a real zero from a hydration gap by looking at
	 * contents. Consumers must treat a false result as unknown rather than as "none".
	 * A server is always ready: its findings are the authority.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Collectibles",
		meta=(DisplayName="Is Collectible Read Model Ready"))
	bool IsCollectibleReadModelReady() const;

	// ─── Achievement Unlock API (server-authoritative) ───

	/**
	 * Projection writer used by the achievement authority. Blueprint must unlock
	 * through UTerritoryAchievementSubsystem; this only publishes the read model.
	 */
	void PublishAchievementUnlocks();

	/** Return the unlock window this world has published or received. */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	TArray<FTerritoryAchievementUnlock> GetAchievementUnlocks() const;

	/**
	 * False on a client until the unlocks have actually been received. An empty
	 * array means "nothing unlocked yet" and "not replicated yet" at the same time,
	 * so consumers must treat a false result as unknown rather than as "none".
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements",
		meta=(DisplayName="Is Achievement Read Model Ready"))
	bool IsAchievementReadModelReady() const;

	// ─── Relationship Standing API (server-authoritative) ───

	/**
	 * Projection writer used by the relationship authority. Blueprint must move
	 * standing through UTerritoryRelationshipSubsystem; this only publishes the
	 * read model so a client can read the campaign's remembered choices.
	 */
	void PublishRelationshipStandings();

	/** Return the standing change window this world has published or received. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	TArray<FTerritoryStandingChange> GetRelationshipStandings() const;

	/**
	 * False on a client until the change window has actually been received. An
	 * empty array means "no choice remembered yet" and "not replicated yet" at
	 * the same time, so consumers must treat a false result as unknown.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships",
		meta=(DisplayName="Is Relationship Read Model Ready"))
	bool IsRelationshipReadModelReady() const;

	// ─── Capture Summary API (server-authoritative) ───

	/**
	 * Root campaign assets used to seed City -> District -> Place directory rows
	 * before World Partition loads their actors. One City asset brings its complete
	 * hierarchy; designers do not repeat every District and Place here.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Territory|Directory",
		meta=(DisplayName="Campaign City Definitions"))
	TArray<TObjectPtr<UTerritoryCityDefinition>> CampaignCities;

	/** Explicit tombstones for removed directory identities. Never populate from
	 * missing/unloaded actors. Retire every removed identity individually; keep
	 * a renamed Territory's GUID out of this list. This is current content policy,
	 * deliberately not SaveGame data that an old campaign could overwrite. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Territory|Directory")
	TSet<FGuid> RetiredDirectoryGUIDs;

	/** Permanent authored tombstone; an unloaded actor alone is never retired. */
	bool IsDirectoryIdentityRetired(const FGuid& Identity) const;

	/** Projection writer used by Territory actors/subsystems; not a gameplay mutation API. */
	void SetCaptureSummary(const FReplicatedCaptureSummary& Summary);

	/** Native projection writer for one loaded actor. */
	void PublishTerritorySummary(const ATerritoryVolume* Territory);

	/** Native projection writer for Definition rows; never overwrites live ownership. */
	void RegisterDefinitionHierarchy(const UTerritoryDefinition* Definition);

	/** Authored metadata from the existing campaign directory; never invents ownership. */
	const UTerritoryDefinition* FindTerritoryDefinition(const FGameplayTag& Tag) const
	{
		const auto* Definition = RegisteredHierarchyDefinitions.Find(Tag);
		return Definition ? Definition->Get() : nullptr;
	}

	/** Native projection reconciliation for configured and loaded Definitions. */
	void RefreshStrategicDirectory();

	/** Read the saved or replicated capture summary for the requested Territory. */
	UFUNCTION(BlueprintPure, Category = "Territory|Capture")
	FReplicatedCaptureSummary GetCaptureSummary(const FGameplayTag& TerritoryTag) const;

	/** Complete replicated directory, including Definition rows whose actors are unloaded. */
	UFUNCTION(BlueprintPure, Category = "Territory|Capture")
	TArray<FReplicatedCaptureSummary> GetAllCaptureSummaries() const
	{
		return ReplicatedCaptureSummaries;
	}

	/** Server projection writer for a faction-scoped upgrade tier. */
	void SetFactionUpgradeTier(const FGameplayTag& Faction, int32 Tier);

	/** Replicated/read-model lookup; 0 means no tier unlocked. */
	UFUNCTION(BlueprintPure, Category = "Territory|Upgrades")
	int32 GetFactionUpgradeTier(FGameplayTag Faction) const;

	UFUNCTION(BlueprintPure, Category = "Territory|Upgrades")
	TArray<FReplicatedFactionUpgradeTier> GetAllFactionUpgradeTiers() const
	{
		return ReplicatedFactionUpgradeTiers;
	}

	UFUNCTION(BlueprintPure, Category = "Territory|Upgrades")
	class UTerritoryUpgradeBalanceProfile* GetUpgradeBalanceProfile() const
	{
		return UpgradeBalanceProfile;
	}

	/**
	 * Counts the faction's currently unlocked, stable Claimed Districts from the
	 * complete replicated strategic directory. Definition-backed rows keep this
	 * correct while a District actor is unloaded by World Partition.
	 *
	 * A row that is Claimed with an owner is not yet verified control. An incomplete
	 * reduction preserves the last verified owner and state rather than committing a
	 * default view, so a District whose own Places could not be resolved is skipped
	 * here instead of granting staging eligibility to a faction that may not hold it.
	 */
	UFUNCTION(BlueprintPure, Category="Territory|Capture|Hierarchy",
		meta=(DisplayName="Get Claimed District Count For Faction"))
	int32 GetClaimedDistrictCountForFaction(const FGameplayTag& Faction) const;

	/**
	 * True when this Territory's owner was derived from a complete view of its authored
	 * children: every one of them present as an exact directory row, and every one of those
	 * complete in turn.
	 *
	 * False means part of the hierarchy is unknown and the owner, state and progress being
	 * reported are the last values that were verified rather than current control. Gameplay
	 * gates must ask this before treating a retained owner as control; presentation asks it so
	 * a row can be labelled honestly instead of showing a stale owner as fact.
	 *
	 * Recursive by design, and that is the substantive half: a City is complete only when
	 * every District resolves *and* that District's own Places resolve, so a missing
	 * grandchild denies the City too.
	 *
	 * Computed at query time from the replicated directory rather than stored. A completeness
	 * flag on FReplicatedCaptureSummary would be exported into the save with that struct, go
	 * stale between reconciliations, and become a second authority over a derived fact. The
	 * cost is one directory scan per level per call, which suits the event-driven
	 * reconciliation this is used for.
	 */
	UFUNCTION(BlueprintPure, Category="Territory|Capture|Hierarchy",
		meta=(DisplayName="Is Hierarchy Reduction Complete"))
	bool IsHierarchyReductionComplete(const FGameplayTag& TerritoryTag) const;

	/** Pure row-shape filter shared by the gameplay gate above and regression tests. */
	static int32 CountClaimedDistrictsForFaction(
		TConstArrayView<FReplicatedCaptureSummary> Summaries,
		const FGameplayTag& Faction);

	/**
	 * RAII scope for one transition frame, opened by the source Territory's commit.
	 *
	 * A child's commit publishes its summary part-way through that commit, and the publish
	 * reconciles the child's ancestors immediately. The ancestor therefore committed - and fired
	 * its City/District events - while the child still had unreconciled guards and availability
	 * and had not yet run its own state events. A parent callback could observe a child that had
	 * not finished changing.
	 *
	 * Deferring only the ancestor's *volume commit* to the end of the outermost frame fixes that
	 * without inventing a second execution path for the events: the ancestor still commits once,
	 * through the one existing path, with the live transition context. The queue holds tags, never
	 * state or pointers, so nothing durable can be stale.
	 *
	 * Declare this AFTER any TGuardValue for the transition context. Destructors run in reverse
	 * declaration order, so the frame closes while the child's ActiveTransitionContext is still
	 * installed - which is what lets the drained commit see the live child context. Declared
	 * before them, the drain would fire ancestor events with a default context and any cutscene
	 * authored on OnCityLost would find no audience. That ordering is the single subtle failure
	 * mode of this design, which is why the scope is RAII rather than paired calls: CommitOwnershipData
	 * has several early returns, and each one must close the frame.
	 */
	struct FTransitionFrameScope
	{
		explicit FTransitionFrameScope(ATerritoryWorldState* InWorldState);
		~FTransitionFrameScope();
		FTransitionFrameScope(const FTransitionFrameScope&) = delete;
		FTransitionFrameScope& operator=(const FTransitionFrameScope&) = delete;

	private:
		/** Weak because a Narrative condition can destroy actors synchronously mid-commit. */
		TWeakObjectPtr<ATerritoryWorldState> WorldState;
	};

	/** Replicated physical assault read model used by strategic UI for unloaded cells. */
	UFUNCTION(BlueprintPure, Category = "Territory|Assault")
	TArray<FTerritoryAssaultRecord> GetAllAssaultSummaries() const
	{
		return ReplicatedAssaults;
	}

	/**
	 * Checks the replicated capture read model, including summaries left behind by
	 * World Partition territories that are currently unloaded.
	 *
	 * Easy example: Market Place has just been secured, but Farm Place is still
	 * contested by the same two factions in another streamed cell. A Claimed-state
	 * peace event can use this query to avoid cancelling the Farm battle.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Capture|Conflict",
		meta=(DisplayName="Has Contested Territory Between Factions"))
	bool HasContestedTerritoryBetweenFactions(const FGameplayTag& FactionA,
		const FGameplayTag& FactionB,
		const FGameplayTag& ExcludedTerritoryTag = FGameplayTag()) const;

	// ─── State Export/Import for Save System ───

	/** Native Narrative save bridge. Blueprint treats WorldState as read-only. */
	void ExportPersistentState();

	/** Native Narrative load bridge. Blueprint treats WorldState as read-only. */
	void ImportPersistentState();

	// ─── Delegates ───
	// NOTE: Economy and diplomacy change events are broadcast by the subsystems
	// (UTerritoryEconomySubsystem::OnEconomyTickFired, UTerritoryDiplomacySubsystem::OnDiplomacyStateChanged).
	// The WorldState actor is for save/load persistence and client-visible replicated state.
	// Subscribe to subsystem delegates for reactive gameplay, not to WorldState.

	UPROPERTY(BlueprintAssignable, Category = "Territory|Transaction")
	FOnTransactionRecorded OnTransactionRecorded;

	/** Called when replicated production information changes; use it to refresh client UI. */
	UPROPERTY(BlueprintAssignable, Category = "Territory|Economy|Resources")
	FOnTerritoryProductionStateChanged OnProductionStateChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual void PostDuplicate(EDuplicateMode::Type DuplicateMode) override;
#endif

	// ─── Replicated State (TArray-based — TMap cannot be replicated in UE5) ───
	// P2-13 migration path: These arrays replicate the full state on every change.
	// For production scale (large transaction/diplomacy histories), migrate to
	// FFastArraySerializer with per-row delta replication:
	//   1. Create FFastArraySerializer subclass per data type (e.g., FFactionEconomyArray)
	//   2. Each entry becomes a FFastArraySerializerEntry with stable ID
	//   3. Replace UPROPERTY(Replicated) TArray with UPROPERTY FFastArraySerializer member
	//   4. Bind OnRep callbacks to update client read models
	//   5. ExportPersistentState reads live FastArray data, not a second representation

	UPROPERTY(ReplicatedUsing=OnRep_EconomyState)
	TArray<FReplicatedFactionEconomy> ReplicatedTreasuries;

	UPROPERTY(Transient)
	TArray<FReplicatedTransaction> ReplicatedTransactions;
	UPROPERTY(ReplicatedUsing=OnRep_TransactionState)
	FTerritoryTransactionSnapshot TransactionSnapshot;
	bool bTransactionSnapshotDirty = true;
	bool bTransactionSnapshotDecoded = false;

	UPROPERTY(ReplicatedUsing=OnRep_ProductionState)
	TArray<FTerritoryProductionSiteRecord> ReplicatedProductionSites;

	UPROPERTY(ReplicatedUsing=OnRep_ProductionState)
	TArray<FTerritoryFactionResourceSnapshot> ReplicatedResourceSnapshots;

	UPROPERTY(ReplicatedUsing=OnRep_DiplomacyState)
	TArray<FReplicatedTreaty> ReplicatedTreaties;

	UPROPERTY(ReplicatedUsing=OnRep_DiplomacyState)
	TArray<FReplicatedFactionReputation> ReplicatedReputation;

	UPROPERTY(ReplicatedUsing=OnRep_DiplomacyState)
	FGameplayTag ReplicatedReputationSubjectFaction;

	UPROPERTY(ReplicatedUsing=OnRep_DiplomacyState)
	TArray<FDiplomacyEvent> ReplicatedDiplomacyHistory;

	UPROPERTY(Replicated)
	TArray<FReplicatedCaptureSummary> ReplicatedCaptureSummaries;

	/**
	 * Server signal that the strategic directory has been seeded, replicated so a client can tell
	 * "no rows arrived yet" from "the authority holds no rows".
	 *
	 * A flag rather than a check of the array's contents because both of those states are the same
	 * empty array on the wire, and because a campaign with no authored Cities would otherwise never
	 * become ready. It is DECLARED after ReplicatedCaptureSummaries on purpose: a client applies
	 * replicating properties in RepIndex order, UClass::SetUpRuntimeReplicationData assigns RepIndex
	 * from the declared property list (native classes are not offset-sorted the way Blueprint ones
	 * are), and FRepLayout::InitFromClass then iterates Parents by RepIndex. DOREPLIFETIME call
	 * order does not affect that, so moving this declaration above the rows would break the
	 * guarantee while leaving the registration list looking correct. The flag is server-set only
	 * (see RefreshStrategicDirectory) and never cleared, so a late join receives it with the
	 * initial snapshot.
	 */
	UPROPERTY(Replicated)
	bool bCaptureDirectoryPublished = false;

	UPROPERTY(ReplicatedUsing=OnRep_AssaultState)
	TArray<FTerritoryAssaultRecord> ReplicatedAssaults;

	/** Faction-scoped Place-upgrade tiers; one member's perk unlocks the tier for the whole faction. */
	UPROPERTY(ReplicatedUsing=OnRep_UpgradeTiers, SaveGame, BlueprintReadOnly,
		Category = "Territory|Upgrades")
	TArray<FReplicatedFactionUpgradeTier> ReplicatedFactionUpgradeTiers;

	/** Committed evidence facts; the server publishes them, clients read them. */
	UPROPERTY(ReplicatedUsing=OnRep_EvidenceState)
	TArray<FTerritoryEvidenceRecord> ReplicatedEvidence;

	/**
	 * Server signal that the evidence ledger has been published, replicated so a client can tell
	 * "no rows arrived yet" from "the authority holds no facts".
	 *
	 * A flag rather than a check of the array's contents because both states are the same empty
	 * array on the wire. DECLARED after ReplicatedEvidence on purpose, for the same RepIndex
	 * reason documented on bCaptureDirectoryPublished: a client applies replicating properties in
	 * RepIndex order, so a readiness flag declared before its rows could be applied first and
	 * report readiness for an array that has not arrived. The flag is server-set only and is
	 * refreshed by PublishEvidenceLedger, so a late join receives it with the initial snapshot.
	 */
	UPROPERTY(Replicated)
	bool bEvidenceLedgerPublished = false;

	/** Committed collectible findings; the server publishes them, clients read them. */
	UPROPERTY(ReplicatedUsing=OnRep_CollectibleState)
	TArray<FTerritoryCollectibleFinding> ReplicatedCollectibleFindings;

	/**
	 * Server signal that the collectible findings have been published. Declared after the
	 * rows on purpose, for the same RepIndex reason documented on bEvidenceLedgerPublished:
	 * a client applies replicating properties in RepIndex order, so a readiness flag
	 * declared before its rows could report readiness for an array that has not arrived.
	 */
	UPROPERTY(Replicated)
	bool bCollectibleFindingsPublished = false;

	/** Recorded achievement unlocks; the server publishes them, clients read them. */
	UPROPERTY(ReplicatedUsing=OnRep_AchievementUnlockState)
	TArray<FTerritoryAchievementUnlock> ReplicatedAchievementUnlocks;

	/**
	 * Server signal that the unlocks have been published. Declared after the rows on
	 * purpose, for the same RepIndex reason documented above: a readiness flag that
	 * arrives before its array would report readiness for data still in flight.
	 */
	UPROPERTY(Replicated)
	bool bAchievementUnlocksPublished = false;

	/** Remembered relationship choices; the server publishes them, clients read them. */
	UPROPERTY(ReplicatedUsing=OnRep_RelationshipStandingState)
	TArray<FTerritoryStandingChange> ReplicatedStandingChanges;

	/**
	 * Server signal that the standing window has been published. Declared after the
	 * rows on purpose, for the same RepIndex reason documented above: a readiness
	 * flag that arrives before its array would report readiness for data in flight.
	 */
	UPROPERTY(Replicated)
	bool bRelationshipStandingsPublished = false;

	// ─── Save Data (mirrors replicated state) ───

	UPROPERTY(SaveGame)
	TArray<FReplicatedFactionEconomy> SavedTreasuries;

	UPROPERTY(SaveGame)
	TArray<FReplicatedTransaction> SavedTransactions;

	/** Server-only deterministic production scheduler state. */
	UPROPERTY(SaveGame)
	TArray<FTerritoryProductionCheckpoint> SavedProductionCheckpoints;

	UPROPERTY(SaveGame)
	TArray<FTerritoryProductionSiteRecord> SavedProductionSites;

	/** Read-only cache; Narrative inventories remain the saved quantity authority. */
	UPROPERTY(SaveGame)
	TArray<FTerritoryFactionResourceSnapshot> SavedResourceSnapshots;

	UPROPERTY(SaveGame)
	TArray<FReplicatedTreaty> SavedTreaties;

	UPROPERTY(SaveGame)
	TArray<FReplicatedFactionReputation> SavedReputation;

	/** Old saves leave this empty; the campaign must choose a subject explicitly. */
	UPROPERTY(SaveGame)
	FGameplayTag SavedReputationSubjectFaction;

	UPROPERTY(SaveGame)
	TArray<FDiplomacyEvent> SavedDiplomacyHistory;

	UPROPERTY(SaveGame)
	TArray<FTerritoryAssaultRecord> SavedAssaults;

	UPROPERTY(SaveGame)
	TArray<FReplicatedFactionUpgradeTier> SavedFactionUpgradeTiers;

	/**
	 * Coarse AI catch-up policy for faction tiers and AI-owned Places. Optional: empty disables
	 * automatic AI upgrades and leaves player/faction purchases untouched.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Upgrades")
	TObjectPtr<class UTerritoryUpgradeBalanceProfile> UpgradeBalanceProfile;

	/** Server-only deterministic cycle ledger; clients need assault read models, not scheduler history. */
	UPROPERTY(SaveGame)
	TArray<FTerritoryAssaultCycleRecord> SavedAssaultCycles;

	/**
	 * Read-only strategic directory cache for actors that may still be unloaded when
	 * a campaign resumes. This array is never applied to ATerritoryVolume; each
	 * Volume's SaveGame OwnershipData remains the sole durable capture authority.
	 * A loaded Volume publishes over the cached row as soon as it registers.
	 */
	UPROPERTY(SaveGame)
	TArray<FReplicatedCaptureSummary> SavedStrategicDirectory;

	/** Committed evidence facts, mirrored from the ledger so the window survives a restart. */
	UPROPERTY(SaveGame)
	TArray<FTerritoryEvidenceRecord> SavedEvidence;

	/**
	 * Committed collectible findings, mirrored from the collectible authority so the
	 * campaign remembers what it found across a restart.
	 */
	UPROPERTY(SaveGame)
	TArray<FTerritoryCollectibleFinding> SavedCollectibleFindings;

	/**
	 * Recorded achievement unlocks, mirrored from the achievement authority so the
	 * campaign keeps its milestones across a restart.
	 */
	UPROPERTY(SaveGame)
	TArray<FTerritoryAchievementUnlock> SavedAchievementUnlocks;

	/**
	 * Standing changes as of the last save boundary. The relationship authority owns
	 * the window; this mirror exists so a loaded campaign keeps the choices its
	 * characters remember.
	 */
	UPROPERTY(SaveGame)
	TArray<FTerritoryStandingChange> SavedStandingChanges;

	/**
	 * Replay guards as of the last save boundary.
	 *
	 * The standing window is bounded, so a once-per-campaign choice can lose its row while the
	 * campaign still has to remember that it was paid. Written wherever the window itself is
	 * mirrored, and restored with it on the authority.
	 */
	UPROPERTY(SaveGame)
	TArray<FGuid> SavedStandingContexts;

	/** Stable editor-authored identity for the world's Narrative persistence and replicated Territory snapshot actor. */
	UPROPERTY(SaveGame, EditAnywhere, BlueprintReadOnly, Category = "Territory|Identity",
		meta = (DisplayName = "World State GUID (auto-generated)"))
	FGuid WorldStateGUID;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FTFDiplomacyWorldStateLiveBridge;
	friend class FTFDirectionalDiplomacyBridge;
	friend class FTFReputationPersistenceRoundTrip;
	friend class FTFCurrencyCallbacks;
	friend class FTFJournalTransactionRefresh;
	friend class FTFUnloadedHierarchyReconciliation;
	friend class FTFHierarchyCompletenessContract;
	friend class FTFHierarchyCompletenessIdentity;
	friend class FTFDirectoryRetirement;

	friend class FTFWorldStateAssaultPersistenceRoundTrip;
	friend class FTFSaveDefaultReload;
	friend class FTFSavedStrategicDirectoryProjectionRoundTrip;
	friend class FTFWorldPartitionActorRecords;
	friend struct FTFTransitionFrameProbe;
	friend class FTFCaptureDirectoryReadiness;
	friend class FTFEvidenceLedgerProjection;
	friend class FTFEvidenceLedgerPersistence;
	friend class FTFCollectibleProjection;
	friend class FTFCollectiblePersistence;
	friend class FTFAchievementProjection;
	friend class FTFAchievementPersistence;
	friend class FTFStandingProjection;
	friend class FTFStandingPersistence;
#endif
	/** Authored topology only; political state remains in Volumes and derived snapshots. */
	UPROPERTY(Transient)
	TMap<FGameplayTag, TObjectPtr<UTerritoryDefinition>> RegisteredHierarchyDefinitions;

	TMap<FGameplayTag, uint32> RegisteredHierarchyRevisions;
	void ApplyDirectoryRetirements(bool bReconcileAssaults = true);
	void ReconcileUnloadedAncestors(const FGameplayTag& ChangedChild);
	void ReconcileUnloadedHierarchy(const TSet<FGameplayTag>* ParentsToRebuild = nullptr);
	/** Commit one resolved loaded ancestor; the single path, used both inline and by the drain. */
	void ReconcileLoadedAncestor(ATerritoryVolume* Loaded, ATerritoryVolume* Source);

	/** Frame scope hooks; see FTransitionFrameScope for why the drain closes the outermost only. */
	void EnterTransitionFrame();
	void ExitTransitionFrame();
	void DrainDeferredAncestorReconciles();

	/** Nested commit depth. The outermost exit is the one that drains. */
	int32 TransitionFrameDepth = 0;
	/** Re-entrancy guard: a nested exit returns so the outer loop keeps popping. */
	bool bDrainingDeferredReconciles = false;
	/**
	 * (parent, changed child) pairs awaiting their deferred commit.
	 *
	 * Tags rather than pointers or state, so a queued entry cannot dangle and cannot disagree
	 * with the live child by the time it drains. An empty queue on the outermost exit is normal.
	 */
	TArray<TPair<FGameplayTag, FGameplayTag>> DeferredLoadedAncestorReconciles;
	/** Recursive body of IsHierarchyReductionComplete; Visited fails a malformed row set closed. */
	bool IsHierarchyReductionComplete(const FGameplayTag& TerritoryTag,
		TSet<FGameplayTag>& Visited) const;
	/** Save departing Territory actors through Narrative before level cleanup changes their guard counts. */
	void SaveStreamingLevel(ULevel* Level, UWorld* World);
	void SyncSubsystemsFromReplicatedState();
	void SyncEconomySubsystemFromReplicatedState();
	void SyncTreasuryFromReplicatedState();
	void SyncTransactionsFromReplicatedState();
	void SyncProductionFromReplicatedState();
	void SyncDiplomacySubsystemFromReplicatedState();
	void SyncCounterAttackSubsystemFromReplicatedState();
	void SyncUpgradeSubsystemFromReplicatedState();

	/** Sync the replicated diplomacy read model from the authoritative subsystem.
	 *  Shared by the save boundary and by authority BeginPlay: the live handlers keep it
	 *  current once it changes, this seeds the relationships a session starts with. */
	void PublishDiplomacyReadModel();

	/**
	 * Seed the evidence read model from the authoritative ledger. The live handler keeps
	 * it current once it changes; this seeds the window a session opens with, which no
	 * live delegate ever fires for.
	 */
	void SyncEvidenceLedgerFromReplicatedState();

	/** Hydrate the client-side evidence read model after the authoritative snapshot replicates. */
	UFUNCTION()
	void OnRep_EvidenceState();

	UFUNCTION()
	void OnEvidenceRecordedLive(const FTerritoryEvidenceRecord& Record);

	/** Push the replicated collectible window into the local collectible authority. */
	void SyncCollectibleFindingsFromReplicatedState();

	/** Hydrate the client-side collectible read model after the authoritative snapshot replicates. */
	UFUNCTION()
	void OnRep_CollectibleState();

	UFUNCTION()
	void OnCollectibleFoundLive(const FTerritoryCollectibleFinding& Finding);

	/** Push the replicated unlock window into the local achievement authority. */
	void SyncAchievementUnlocksFromReplicatedState();

	/** Hydrate the client-side achievement read model after the snapshot replicates. */
	UFUNCTION()
	void OnRep_AchievementUnlockState();

	UFUNCTION()
	void OnAchievementUnlockedLive(const FTerritoryAchievementUnlock& Unlock);

	/** Push the replicated standing window into the local relationship authority. */
	void SyncRelationshipStandingsFromReplicatedState();

	/** Hydrate the client-side relationship read model after the snapshot replicates. */
	UFUNCTION()
	void OnRep_RelationshipStandingState();

	UFUNCTION()
	void OnStandingChangedLive(const FTerritoryStandingChange& Change);

	/** Hydrate the client-side economy query model after authoritative snapshots replicate. */
	UFUNCTION()
	void OnRep_EconomyState();

	UFUNCTION()
	void OnRep_TransactionState();

	UFUNCTION()
	void OnRep_ProductionState();

	/** Hydrate the client-side diplomacy query model after authoritative snapshots replicate. */
	UFUNCTION()
	void OnRep_DiplomacyState();

	/** Hydrate the client-side faction upgrade-tier read model. */
	UFUNCTION()
	void OnRep_UpgradeTiers();

	UFUNCTION()
	void OnReputationSubjectChangedLive(FGameplayTag SubjectFaction);

	UFUNCTION()
	void OnRep_AssaultState();

	// ─── P0-02: Live replication handlers ───
	// Subscribe to subsystem delegates so replicated arrays stay current between saves.

	// P0-03: OnTerritoryRegistered removed — Volume is sole ownership authority

	UFUNCTION()
	void OnEconomyTickLive(FGameplayTag Faction, FTerritoryEconomySnapshot Snapshot);

	UFUNCTION()
	void OnTransactionRecordedLive(const FTerritoryTransaction& Transaction);

	UFUNCTION()
	void OnDiplomacyChangedLive(FGameplayTag FactionA, FGameplayTag FactionB, EDiplomacyState NewState);

	UFUNCTION()
	void OnDiplomacyEventLive(const FDiplomacyEvent& Event);

	UFUNCTION()
	void OnReputationChangedLive(FGameplayTag Faction, int32 NewReputation);

	UFUNCTION()
	void OnTerritoryControlChangedLive(ATerritoryVolume* Territory, FGameplayTag OldOwner, FGameplayTag NewOwner);

	UFUNCTION()
	void OnAssaultChangedLive(const FTerritoryAssaultRecord& Assault);

	/** Subscribe to all subsystem delegates for live replication. */
	void SubscribeToLiveUpdates();

	/** Unsubscribe from all subsystem delegates. */
	void UnsubscribeFromLiveUpdates();

	// P0-03: PendingCaptureSummaries retry machinery removed — TerritoryVolume
	// is sole authority for ownership persistence. No cross-actor sync needed.
};
