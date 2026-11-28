// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/TerritoryAchievementTypes.h"
#include "Core/TerritoryEvidenceTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ScriptInterface.h"

#include "TerritoryAchievementSubsystem.generated.h"

class UTerritoryAchievementDefinition;
class UTerritoryAchievementSet;

/**
 * The campaign's achievement authority.
 *
 * Achievements are campaign-wide and server-authored, and this subsystem is the only
 * place that decides whether one unlocked: it counts the facts the evidence ledger
 * already recorded instead of trusting a widget, a quest step or a client call. The
 * Dossier then draws a read model of that decision, exactly like the history page.
 *
 * Steam delivery is optional. When the Steam Integration Kit plugin is present the
 * unlock is forwarded through reflection; when it is not, the unlock still happens and
 * the log says once that Steam was unavailable, so a build never depends on it.
 */
UCLASS()
class TERRITORYFRAMEWORK_API UTerritoryAchievementSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	//~ Begin USubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	//~ End USubsystem

	/** Deterministic id for an unlock caused by a named campaign event. */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	static FGuid MakeAchievementContextId(const FString& Key);

	/**
	 * Records that the campaign earned an achievement.
	 *
	 * Only the server may call this, and only for an achievement the campaign has not
	 * unlocked yet. It is the explicit path for milestones with no evidence behind
	 * them (a designer decision, a debug milestone); evidence-driven achievements go
	 * through `EvaluateAchievements` instead.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Territory|Achievements")
	FTerritoryAchievementMutationResult UnlockAchievement(FGameplayTag AchievementTag, FGuid ContextId);

	/** Records an unlock that was already decided elsewhere. Used by save restore and tests. */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Territory|Achievements")
	FTerritoryAchievementMutationResult RecordAchievementUnlock(const FTerritoryAchievementUnlock& Unlock);

	/**
	 * Re-counts the evidence ledger against every authored achievement.
	 *
	 * Cheap enough to run on each recorded fact (the ledger is bounded), and it is the
	 * only place that turns facts into unlocks. Returns how many achievements this
	 * call unlocked.
	 */
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category = "Territory|Achievements")
	int32 EvaluateAchievements();

	/** True once the campaign's unlocks are known: on the server, or after the client received them. */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	bool IsAchievementLedgerReady() const;

	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	bool HasAchievement(FGameplayTag AchievementTag) const;

	/** The recorded unlock for a tag. False when the campaign has not unlocked it. */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	bool GetAchievementUnlock(FGameplayTag AchievementTag, FTerritoryAchievementUnlock& OutUnlock) const;

	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	TArray<FTerritoryAchievementUnlock> GetAchievementUnlocks() const;

	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	int32 GetUnlockedCount() const;

	/** How many unlocks had to be dropped because the window was full. */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	int32 GetEvictedUnlockCount() const;

	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	int32 GetTotalRecordedUnlockCount() const;

	/** Evidence counted so far for one achievement, and the target it needs. */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	int32 GetAchievementProgress(FGameplayTag AchievementTag, int32& OutTarget) const;

	/** How far the campaign is through the authored set, with honesty about unknown progress. */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	FTerritoryAchievementSummary GetAchievementSummary() const;

	/** One view per authored achievement, in authored order, plus unlocks with no definition. */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	TArray<FTerritoryAchievementView> BuildAchievementViews() const;

	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	UTerritoryAchievementSet* GetAchievementSet() const;

	UPROPERTY(BlueprintAssignable, Category = "Territory|Achievements")
	FOnTerritoryAchievementUnlocked OnAchievementUnlocked;

	/** Unlocks are milestone-shaped, so the window is far smaller than the fact ledger's. */
	UPROPERTY(EditDefaultsOnly, Category = "Territory|Achievements", meta = (ClampMin = "1"))
	int32 MaxAchievementUnlocks = 256;

	const TArray<FTerritoryAchievementUnlock>& GetPersistentState() const { return Unlocks; }
	void RestorePersistentState(const TArray<FTerritoryAchievementUnlock>& InUnlocks);

protected:
	/** The authored set, resolved once from the project's developer settings. */
	UTerritoryAchievementSet* ResolveAchievementSet() const;

	/** Evidence counted for one definition right now (0 when it has no evidence tags). */
	int32 CountEvidenceFor(const UTerritoryAchievementDefinition& Definition, FTerritoryEvidenceRecord* OutNewestMatch = nullptr) const;

	/** The campaign clock, resolved the same way the fact ledger resolves it. */
	double GetCampaignGameTime() const;

	int32 FindExistingUnlockIndex(const FGameplayTag AchievementTag) const;
	void EnforceRetention();

	/** Forwards one unlock to the Steam integration plugin when it is present. */
	void DeliverUnlockToSteam(const FTerritoryAchievementUnlock& Unlock) const;

	/** Counts a newly recorded fact against the authored achievements. */
	UFUNCTION()
	void HandleEvidenceRecorded(const struct FTerritoryEvidenceRecord& Record);

private:
	UPROPERTY(Transient)
	TArray<FTerritoryAchievementUnlock> Unlocks;

	/** False until the campaign's unlocks are known (client projection or save restore). */
	bool bUnlocksKnown = false;

	/**
	 * A set handed to the subsystem directly instead of read from developer settings.
	 *
	 * Used by the automation tests (and by tooling) so the evidence-to-milestone rule can be
	 * exercised without editing project config; gameplay always resolves the authored set.
	 */
	UPROPERTY(Transient)
	TObjectPtr<UTerritoryAchievementSet> InjectedAchievementSet;

	int32 TotalRecordedUnlocks = 0;
	int32 EvictedUnlocks = 0;

	/** True once the log has said Steam is unavailable, so it says it once, not per unlock. */
	mutable bool bSteamUnavailableLogged = false;

	friend class FTFUserAchievementContract;
	friend class FTFUserAchievementPersistence;
};
