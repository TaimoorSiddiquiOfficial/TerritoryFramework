// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/TerritoryStandingTypes.h"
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

/**
 * How a subject's standing reads on the directory cards.
 *
 * The cuts are the page's presentation of one number the campaign already records - not a
 * second relationship model, and not a gate any gameplay system consults. They exist so a
 * designer sees the same wording everywhere and Blueprint never hard-codes a threshold.
 */
UENUM(BlueprintType)
enum class ETerritoryRelationshipBand : uint8
{
	/** The campaign has never moved this person: "no choices remembered", not "neutral". */
	Unrecorded UMETA(DisplayName = "Unrecorded"),

	/** The deepest hostility: the campaign's standing is at or below the nemesis cut. */
	Nemesis UMETA(DisplayName = "Nemesis"),

	/** Standing at or below the hostile cut but above the nemesis cut. */
	Hostile UMETA(DisplayName = "Hostile"),

	/** Standing below zero but above the hostile cut: they question the player's motives. */
	Suspicious UMETA(DisplayName = "Suspicious"),

	/** Standing at zero after at least one recorded choice. */
	Neutral UMETA(DisplayName = "Neutral"),

	/** Standing above zero but below the trusted cut. */
	Friendly UMETA(DisplayName = "Friendly"),

	/** Standing at or above the trusted cut. */
	Trusted UMETA(DisplayName = "Trusted"),

	/** Exceptional loyalty: standing at or above the devoted cut. */
	Devoted UMETA(DisplayName = "Devoted")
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

	/** Campaign time of the most recent remembered choice, or 0 when none was recorded. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	double LastStandingGameTimeSeconds = 0.0;

	/** The reason the player's last choice carried, when it had one. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FText LastStandingReason;

	/**
	 * Which band the standing falls in, so a card can colour its pill without hard-coding
	 * thresholds in Blueprint. The bands are the page's reading of one number, not a second
	 * relationship model: see ETerritoryRelationshipBand for the cuts and why they sit there.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	ETerritoryRelationshipBand Band = ETerritoryRelationshipBand::Unrecorded;

	/** The band's word, ready to print on a pill ("Trusted", "Wary", "Neutral", ...). */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FText BandText;

	/** Standing clamped to 0..1 across the band range, for a progress bar. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	float StandingFraction = 0.f;

	/**
	 * The faction this subject belongs to, from the registry entry. Invalid when no registry
	 * names the subject, and a card then prints its role line alone.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FGameplayTag FactionTag;

	/** Last segment of the subject's faction tag, for the card's subtitle. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FText FactionName;

	/** The campaign's recorded reputation with the subject's faction. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 FactionReputation = 0;

	/** False when diplomacy cannot answer for this faction: the card must not print a zero. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bFactionReputationKnown = false;

	/** The role text authored on the registry entry, empty when none was authored. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FText RoleText;

	/**
	 * The story assets behind this person, when the subject bridges to a Narrative NPC
	 * profile: the profile, the dialogue it starts and its tagged dialogue set. Empty when
	 * the subject names no NPC, so the page can leave the line out rather than invent one.
	 */
	FText ProfileText;

	/** True when the campaign authored this person, which is what makes the row a named one. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bAuthored = false;

	/** True for a row that counts unnamed people instead of standing for one of them. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bRolledUp = false;

	/** How many people a rolled-up row stands for (one for a named row). */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 RolledUpSubjectCount = 0;

	/**
	 * The separate axes this person's recorded choices have moved, accumulated from the
	 * standing window. `Dimensions.bRecorded` is false when no authored choice ever declared
	 * one, and a detail panel then says the axes are not recorded rather than drawing four
	 * zeroes that would read as a measured, indifferent character.
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FTerritoryStandingDimensions Dimensions;
};

/** The directory's filter chips, in the order the page shows them. */
UENUM(BlueprintType)
enum class ETerritoryRelationshipFilter : uint8
{
	/** Everyone the campaign knows. */
	All,

	/** People whose band reads Friendly or better. */
	Allies,

	/** People whose band reads Suspicious or worse. */
	Rivals,

	/** People at the trusted cut or better. */
	Trusted
};

/** The four counters above the directory: honest counts of what the page can see. */
/**
 * How the directory treats people nobody authored as a Territory Subject.
 *
 * Fighting a faction's guards produces one fact per guard; without a policy the page fills with
 * anonymous rows and the named characters the story cares about are buried. A project decides here
 * whether those people are listed individually, counted together, or left out of the page.
 */
UENUM(BlueprintType)
enum class ETerritoryUnnamedSubjectPolicy : uint8
{
	/** Every subject with a fact gets its own row. Useful for debugging a producer. */
	ShowAll,

	/** Unnamed people are counted in one row per kind of fact they left behind. */
	RollUp,

	/** Only authored subjects appear; unnamed people still count in the ledger and the previews. */
	Hide
};

USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryRelationshipDirectorySummary
{
	GENERATED_BODY()

	/** False on a reader that has not received the standing window: the chips say "unknown". */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	bool bKnown = false;

	/** Every subject the campaign holds a fact or a standing for. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 KnownCount = 0;

	/** Subjects at or above the trusted cut. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 TrustedCount = 0;

	/** Subjects above zero and below the trusted cut. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 FriendlyCount = 0;

	/** Subjects below zero, the page's "rivals". */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 RivalCount = 0;

	/** Subjects with a fact but no recorded choice yet. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 UnrecordedCount = 0;

	/** People the registry authored, whether or not they are currently shown. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 NamedCount = 0;

	/** People with facts but no authored identity: counted in a roll-up row or hidden entirely. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 UnnamedCount = 0;
};

/** One remembered event on a subject's detail panel: a ledger row, read-only. */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryRelationshipMemoryView
{
	GENERATED_BODY()

	/** The evidence tag the campaign recorded, so a designer can trace the row. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FGameplayTag EvidenceTag;

	/** One-line reading of the fact, built by the ledger's own vocabulary. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FText Headline;

	/** The fact's weight, 1..1000, as the ledger recorded it. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	int32 Weight = 0;

	/** Campaign time of the fact. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	double GameTimeSeconds = 0.0;

	/** That time as "2 hours ago", from the campaign clock the ledger stamps. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Relationships")
	FText RelativeTimeText;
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
