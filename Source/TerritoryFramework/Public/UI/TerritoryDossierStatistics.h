// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "TerritoryDossierStatistics.generated.h"

/**
 * One line of the campaign's statistics: a label a player can read, the number behind it, and
 * whether the number is known at all.
 */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryCampaignStatistic
{
	GENERATED_BODY()

	/** What the line counts, in the player's words. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Dossier")
	FText Label;

	/** The number, formatted for display (a count never carries a thousands separator guess). */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Dossier")
	FText ValueText;

	/** The raw number, for anything that wants to sort or compare rather than print. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Dossier")
	int32 Value = 0;

	/** False when the campaign cannot answer yet; a page must say so instead of printing a zero. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Dossier")
	bool bKnown = false;
};

/**
 * The Dossier's statistics page, read from the authorities that already exist.
 *
 * Every number here is a count of evidence the campaign actually recorded, plus the campaign
 * clock the Narrative game state owns and the progress the collectible and achievement sets
 * author. Nothing is estimated, and a page that has no ledger to read answers with an empty
 * array so the screen can say "not known yet" instead of printing zeros that look like facts.
 */
UCLASS()
class TERRITORYFRAMEWORK_API UTerritoryDossierStatisticsLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Named campaign statistics in a stable order, with any other recorded tag appended by its
	 * leaf name so a new evidence tag can never be silently dropped from the page.
	 * Empty when no campaign ledger is available yet.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Dossier", meta = (WorldContext = "WorldContextObject"))
	static TArray<FTerritoryCampaignStatistic> BuildCampaignStatistics(const UObject* WorldContextObject);

	/** "Found 2 of 4" for the authored collectible set, or a sentence saying progress is unknown. */
	UFUNCTION(BlueprintPure, Category = "Territory|Dossier", meta = (WorldContext = "WorldContextObject"))
	static FText GetCollectibleProgressLine(const UObject* WorldContextObject);

	/** "Earned 3 of 5" for the authored achievement set, or a sentence saying progress is unknown. */
	UFUNCTION(BlueprintPure, Category = "Territory|Dossier", meta = (WorldContext = "WorldContextObject"))
	static FText GetAchievementProgressLine(const UObject* WorldContextObject);

	/** The campaign clock as "3 h 12 min", "12 min 30 s" or "45 s". */
	UFUNCTION(BlueprintPure, Category = "Territory|Dossier")
	static FText FormatCampaignTime(double Seconds);
};
