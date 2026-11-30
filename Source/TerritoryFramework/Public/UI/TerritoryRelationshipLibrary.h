// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "UI/TerritoryRelationshipTypes.h"

#include "TerritoryRelationshipLibrary.generated.h"

/**
 * Read model for the Dossier's NPC Relationships page.
 *
 * The page has no authority of its own, and it must not invent one: Narrative owns
 * faction attitudes, the diplomacy subsystem owns treaty state and reputation, and the
 * evidence ledger owns what the campaign actually recorded. This library reads those
 * three and hands the page rows it can present without a single made-up number.
 *
 * What is deliberately absent: per-character trust, respect, fear, loyalty, hostility or
 * affinity scores. No system in this project records them, so a page that drew them
 * would be drawing fiction. When a real per-character relationship authority exists,
 * this is the type to extend.
 */
UCLASS()
class TERRITORYFRAMEWORK_API UTerritoryRelationshipLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Faction rows: treaty state, campaign reputation and how many facts each faction instigated. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Build Relationship Faction Rows"))
	static TArray<FTerritoryRelationshipFactionView> BuildFactionRows(const UObject* WorldContextObject);

	/** Subject rows: what the campaign recorded about each stable subject identity. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Build Relationship Subject Rows"))
	/**
	 * True when the subject matches the player's search text.
	 *
	 * Name, role and the last remembered fact are all searched, case-insensitively: a player who
	 * types "hashir", "leader" or "castle" has to land on the person they mean, and no page-level
	 * widget state is involved, so this is testable without a world.
	 */
	static bool SubjectMatchesSearch(const FTerritoryRelationshipSubjectView& Row, const FString& SearchText);

	/** Keeps the rows that match. Empty search text returns the input untouched. */
	static TArray<FTerritoryRelationshipSubjectView> FilterSubjectRowsBySearch(
		const TArray<FTerritoryRelationshipSubjectView>& Rows, const FString& SearchText);

	static TArray<FTerritoryRelationshipSubjectView> BuildSubjectRows(const UObject* WorldContextObject);

	/**
	 * The same list with an explicit policy for people nobody authored.
	 *
	 * Callers that want today's raw rows (a test, a debug view) pass ShowAll; the Dossier passes the
	 * project's configured policy so a guard skirmish cannot bury the named characters.
	 */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Build Relationship Rows For Policy"))
	static TArray<FTerritoryRelationshipSubjectView> BuildSubjectRowsForPolicy(const UObject* WorldContextObject, ETerritoryUnnamedSubjectPolicy Policy);

	/** Honest counts plus the two readiness flags the page needs. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Get Relationship Summary"))
	static FTerritoryRelationshipSummary GetSummary(const UObject* WorldContextObject);

	/**
	 * The four counters above the directory: known people, trusted, friendly and rivals.
	 *
	 * Known is false on a reader that has not received the standing window, and the chips then
	 * say so instead of printing zeroes that would read as "nobody".
	 */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Build Relationship Directory Summary"))
	static FTerritoryRelationshipDirectorySummary BuildDirectorySummary(const UObject* WorldContextObject);

	/**
	 * The same summary under an explicit policy, so the counts match the rows the page draws.
	 */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Build Relationship Directory Summary For Policy"))
	static FTerritoryRelationshipDirectorySummary BuildDirectorySummaryForPolicy(const UObject* WorldContextObject, ETerritoryUnnamedSubjectPolicy Policy);

	/** Applies the policy in place and marks every row as authored or not. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Apply Unnamed Subject Policy"))
	static void ApplyUnnamedSubjectPolicy(const UObject* WorldContextObject,
		UPARAM(ref) TArray<FTerritoryRelationshipSubjectView>& Rows, ETerritoryUnnamedSubjectPolicy Policy);

	/**
	 * What the campaign remembers about one person, newest first, capped by Limit (0 = all).
	 *
	 * These are the evidence ledger's own rows, so this is the same record a designer sees in
	 * the History drawer - not a second memory store and not a summary that could drift from it.
	 */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Build Subject Memories"))
	static TArray<FTerritoryRelationshipMemoryView> BuildSubjectMemories(
		const UObject* WorldContextObject, const FGuid& SubjectId, int32 Limit);

	/** The campaign faction whose reputation this world tracks, empty when none was chosen. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Get Relationship Subject Faction"))
	static FGameplayTag GetSubjectFaction(const UObject* WorldContextObject);

	/**
	 * What this band means for the player, as the project authored it.
	 *
	 * Empty when no consequence set is configured or the designer wrote nothing for this band,
	 * and the page then says so - a band never invents its own consequences.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Get Relationship Consequences"))
	static TArray<FText> GetBandConsequences(const UObject* WorldContextObject, ETerritoryRelationshipBand Band);

	/** The authored consequence set, or null when the project has not configured one. */
	static class UTerritoryRelationshipConsequenceSet* GetConsequenceSet(const UObject* WorldContextObject);

	/** Last segment of a gameplay tag, the project's only faction and territory naming. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	static FText GetTagDisplayText(FGameplayTag Tag);

	/**
	 * How long ago a campaign timestamp was, in the player's words ("2 h ago", "moments ago").
	 *
	 * The page prints this instead of a raw second count. A world whose clock has not started yet
	 * reports the campaign time itself rather than pretending the moment is now.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Get Relative Campaign Time"))
	static FText GetRelativeTimeText(const UObject* WorldContextObject, double GameTimeSeconds);

	/**
	 * The name a page should print for a subject: the authored display name when the
	 * registry knows the id, otherwise the short id the page used before a registry
	 * existed. Never empty, so a row can always be labelled.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships",
		meta = (DisplayName = "Get Subject Name Text"))
	static FText GetSubjectNameText(const class UTerritorySubjectRegistry* Registry, const FGuid& SubjectId);

	/**
	 * The campaign's authored subject registry, from the project's developer settings.
	 * Null is a valid answer (no registry configured) and callers must fall back to ids.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Get Subject Registry"))
	static class UTerritorySubjectRegistry* GetSubjectRegistry(const UObject* WorldContextObject);

	/** Resolve a subject name through the configured registry, falling back to the short id. */
	static FText ResolveSubjectName(const UObject* WorldContextObject, const FGuid& SubjectId);

	/**
	 * Soft portrait the registry authors for a subject.
	 *
	 * Null when no registry is configured, when the registry does not name this subject, or
	 * when its entry has no portrait: a row then draws text alone instead of a stand-in face.
	 * The reference stays soft so opening the Dossier never force-loads every portrait.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships",
		meta = (WorldContext = "WorldContextObject", DisplayName = "Get Subject Portrait"))
	static TSoftObjectPtr<UTexture2D> GetSubjectPortrait(const UObject* WorldContextObject, const FGuid& SubjectId);

	/**
	 * The Narrative Pro character this subject bridges to, when the story authored one. The
	 * profile owns the identity (NPCName, NPCID, dialogue); TerritoryFramework only owns the
	 * standing it remembers, so this is a read of the vendor asset, never a copy of it.
	 */
	static class UNPCDefinition* GetSubjectNPCProfile(const UObject* WorldContextObject, const FGuid& SubjectId);

	/**
	 * The band's one-word reading ("Friendly", "Hostile", ...), the same word every surface prints.
	 *
	 * A page that spells its own band names drifts the moment the cuts move, so the word lives
	 * here next to the bands themselves.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships",
		meta = (DisplayName = "Get Relationship Band Text"))
	static FText GetBandDisplayText(ETerritoryRelationshipBand Band);

	/**
	 * Where a standing value sits on the rail, 0..1 across the whole -150..+150 window.
	 *
	 * One authority for the number a meter draws: a card and a detail page that disagree about
	 * what "25 standing" looks like are two different readings of one fact.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	static float GetStandingFraction(int32 Standing);

	/**
	 * The band's colour, so a status pill, a row accent and a meter agree on what "friendly" looks like.
	 *
	 * Colours are authored here rather than in each widget: two reds for "hostile" is how a kit
	 * stops reading as one design system.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships",
		meta = (DisplayName = "Get Relationship Band Color"))
	static FLinearColor GetBandColor(ETerritoryRelationshipBand Band);

	/**
	 * The icon this project authors for a band, as an asset name under
	 * /Game/TerritoryFramework/UI/Icons (for example "skull", "handshake", "shield").
	 *
	 * Returns NAME_None when the band has no icon, and the caller then draws the word alone.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships",
		meta = (DisplayName = "Get Relationship Band Icon Name"))
	static FName GetBandIconName(ETerritoryRelationshipBand Band);

	/**
	 * The icon for one standing axis: 0 Trust, 1 Respect, 2 Fear, 3 Affinity.
	 *
	 * The axes are asked for by index because the Dossier draws them from one loop; an unmatched
	 * index returns NAME_None and the meter draws its label alone.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships",
		meta = (DisplayName = "Get Relationship Dimension Icon Name"))
	static FName GetDimensionIconName(int32 AxisIndex);

	/**
	 * Loads one of the project's line icons by asset name.
	 *
	 * The icons are authored once under /Game/TerritoryFramework/UI/Icons and reused by every
	 * screen, so a new page never needs its own copy of "clock" or "users". Returns a soft
	 * reference: opening a page must not force-load every icon it might draw.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	static TSoftObjectPtr<UTexture2D> GetIconTexture(const FName& IconName);

	/**
	 * A short line naming the story assets behind a subject: the profile, the dialogue it
	 * starts and its tagged dialogue set. Empty when the subject names no NPC. Quests are
	 * deliberately absent - Narrative Pro 2.5 does not reference them from UNPCDefinition.
	 */
	static FText GetSubjectProfileText(const UObject* WorldContextObject, const FGuid& SubjectId);
};
