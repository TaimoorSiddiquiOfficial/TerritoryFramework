// Copyright (c) TerritoryFramework. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TerritoryStandingTypes.generated.h"

/**
 * The separate axes a recorded choice can move.
 *
 * A single standing number cannot say that somebody fears the player while also respecting
 * them, so the dimensions are stored next to it instead of being folded into it. They are not
 * a second relationship model: every value here came from an authored choice event's own
 * deltas, and a subject whose dimensions were never authored reports zero with the flag below
 * saying so rather than a page inventing a personality.
 */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryStandingDimensions
{
	GENERATED_BODY()

	/** Believes the player's intentions. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	int32 Trust = 0;

	/** Recognises the player's strength and decisions. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	int32 Respect = 0;

	/** Intimidated by what the player has done. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	int32 Fear = 0;

	/** Personal connection, warmth rather than judgement. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	int32 Affinity = 0;

	/** True when at least one authored choice moved an axis, so a page may draw them. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	bool bRecorded = false;

	/** Add another choice's deltas onto these, marking the result as recorded when any moved. */
	/**
	 * Largest magnitude one axis can reach.
	 *
	 * The axes accumulate over a campaign, so they are clamped to a documented range instead of
	 * riding an int32 toward overflow: a subject who has been betrayed in every chapter reads as
	 * fully hostile rather than wrapping around to friendly.
	 */
	static constexpr int32 MaximumDimensionMagnitude = 1000;

	/** Adds another set of axis deltas, clamped to the documented range. */
	void Accumulate(const FTerritoryStandingDimensions& Other)
	{
		Trust = FMath::Clamp(Trust + Other.Trust, -MaximumDimensionMagnitude, MaximumDimensionMagnitude);
		Respect = FMath::Clamp(Respect + Other.Respect, -MaximumDimensionMagnitude, MaximumDimensionMagnitude);
		Fear = FMath::Clamp(Fear + Other.Fear, -MaximumDimensionMagnitude, MaximumDimensionMagnitude);
		Affinity = FMath::Clamp(Affinity + Other.Affinity, -MaximumDimensionMagnitude, MaximumDimensionMagnitude);
		bRecorded |= Other.bRecorded;
	}
};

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

	/** The dimension deltas this change carried, as the authored choice declared them. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	FTerritoryStandingDimensions DimensionDelta;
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

	/**
	 * The axes this person's recorded choices have moved, accumulated from every change.
	 *
	 * `bRecorded` is false for a subject whose choices never declared dimensions: a detail
	 * panel then says the axes are not recorded instead of drawing four zeroes as if the
	 * character had been measured and found indifferent.
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Relationships")
	FTerritoryStandingDimensions Dimensions;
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
