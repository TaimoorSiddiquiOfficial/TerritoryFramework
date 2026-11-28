// Copyright (c) TerritoryFramework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TerritoryStandingTypes.generated.h"

/**
 * One recorded change to how a named person feels about the player.
 *
 * The change is keyed by the subject's stable id (the same identity the evidence ledger
 * uses) plus the context that caused it, so a replayed dialogue choice cannot move the
 * same standing twice. Standing itself is a Territory-owned fact: Narrative Pro has no
 * per-character relationship record (verified against 2.5 source), and the faction-level
 * reputation stays where it already lives, in UTerritoryDiplomacySubsystem.
 */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryStandingChange
{
	GENERATED_BODY()

	/** Stable identity of the person whose standing moved. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	FGuid SubjectId;

	/** How much it moved. Negative values are a loss of standing. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	int32 Delta = 0;

	/** The standing after this change was applied. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	int32 StandingAfter = 0;

	/** Deterministic id of the choice or event that caused the change. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	FGuid ContextId;

	/** Campaign time of the change. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	double GameTimeSeconds = 0.0;

	/** Designer-facing reason, shown on the Dossier's relationship page. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	FText Reason;

	/** Optional faction whose reputation moved with the same choice. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	FGameplayTag FactionTag;

	/** How much that faction's reputation moved (0 when no faction was named). */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	int32 FactionReputationDelta = 0;
};

/** The current standing of one named person, plus the last thing that changed it. */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryStandingEntry
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	FGuid SubjectId;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	int32 Standing = 0;

	/** How many accepted choices have moved this subject. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	int32 ChangeCount = 0;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	double LastChangeGameTimeSeconds = 0.0;

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	FText LastReason;
};

/** Outcome of an attempt to move a subject's standing. */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryStandingMutationResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bSuccess = false;

	/** The standing after the call, whether it changed or was already applied. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FTerritoryStandingEntry Entry;

	/** Why the call was refused, when it was. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FText FailureReason;

	/** True when this exact context had already moved this subject. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bAlreadyApplied = false;
};

/** Whether the client knows the campaign's standing records at all. */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryStandingSummary
{
	GENERATED_BODY()

	/** False on a client that has not received the published window yet. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bStandingKnown = false;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 SubjectCount = 0;

	/** Sum of every recorded change, for a one-line read of the campaign's social ledger. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 TotalDelta = 0;
};

/** Fired on the authority whenever a subject's standing moves. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTerritoryStandingChanged, const FTerritoryStandingChange&, Change);
