// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/ObjectMacros.h"

#include "TerritoryRelationshipTypes.generated.h"

class UTexture2D;

/**
 * One faction row on the Dossier's Relationships page.
 *
 * Every field is a reading of state some other system already owns: the treaty state
 * comes from the diplomacy authority, the reputation from the campaign ledger, and the
 * fact count from the evidence ledger. Nothing here is invented, and a value that is not
 * known (a client that has not received the ledger, a faction with no treaty recorded)
 * says so through its own flag instead of printing a zero that looks like a fact.
 */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryRelationshipFactionView
{
	GENERATED_BODY()

	/** The Narrative faction this row is about. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FGameplayTag FactionTag;

	/** Last segment of the tag, for display. The project has no faction-name asset. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FText FactionName;

	/** The treaty state against the campaign's subject faction, as text. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FText StateText;

	/** False when no subject faction is chosen, so no treaty state can be reported. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bStateKnown = false;

	/** How many evidence facts this faction instigated. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 FactCount = 0;

	/** The campaign's recorded reputation for this faction. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 Reputation = 0;

	/** False when the reputation ledger is not available to this reader. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bReputationKnown = false;
};

/** One subject row on the Dossier's Relationships page: what the campaign recorded about a GUID. */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryRelationshipSubjectView
{
	GENERATED_BODY()

	/** Stable identity of the subject, exactly as the evidence ledger holds it. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FGuid SubjectId;

	/** Readable stand-in: the last territory leaf the subject appeared in, or a hex token. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FText SubjectName;

	/**
	 * Portrait authored for this subject on its registry entry.
	 *
	 * Nothing is invented when no registry names the subject: the field stays soft and null, and
	 * a row draws its text alone rather than a placeholder face that would claim an identity.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	TSoftObjectPtr<UTexture2D> Portrait;

	/** How many facts the campaign holds about this subject. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 FactCount = 0;

	/** Headline of the most recent fact about this subject. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FText LastFactText;

	/** Evidence tag of the most recent fact, so a designer can trace it. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FGameplayTag LastFactTag;

	/** Campaign time of the most recent fact. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	double LastFactGameTimeSeconds = 0.0;

	/**
	 * The campaign's standing with this person, as UTerritoryRelationshipSubsystem records it.
	 * Positive means the player's choices have earned their trust; negative means the reverse.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 Standing = 0;

	/** False when the campaign has never moved this person's standing. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bStandingKnown = false;

	/** How many accepted choices have moved this person. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 StandingChangeCount = 0;

	/** The reason the player's last choice carried, when it had one. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FText LastStandingReason;
};

/** Honest counts for the Relationships page header. */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryRelationshipSummary
{
	GENERATED_BODY()

	/** False when the evidence ledger is not loaded for this reader: the page must not claim "none". */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bFactsKnown = false;

	/** False when the diplomacy authority has no subject faction, so no treaty state exists. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bTreatyStateKnown = false;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 FactionCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 SubjectCount = 0;

	/** Facts whose subject identity is not a valid GUID, so no subject row could be built. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 UnknownSubjectFactCount = 0;

	/** False on a client that has not received the standing window: "unknown", not "neutral". */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bStandingKnown = false;

	/** How many people the campaign has moved standing with. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 TrackedSubjectCount = 0;

	/** Sum of every recorded change, for a one-line read of the campaign's social ledger. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 TotalStandingDelta = 0;
};
