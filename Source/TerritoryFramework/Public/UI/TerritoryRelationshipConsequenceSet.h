// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "UI/TerritoryRelationshipTypes.h"

#include "TerritoryRelationshipConsequenceSet.generated.h"

/** What one band means for the player, in the project's own words. */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryBandConsequence
{
	GENERATED_BODY()

	/** The band these lines describe. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Relationships")
	ETerritoryRelationshipBand Band = ETerritoryRelationshipBand::Unrecorded;

	/**
	 * One line per consequence, written the way the game actually behaves.
	 *
	 * Example: "Exclusive dialogue" or "Better prices". The page prints these and nothing else,
	 * so an empty list means the page says nothing instead of promising a feature the game does
	 * not have.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Relationships")
	TArray<FText> Consequences;
};

/**
 * The authored answer to "what does this relationship mean for me?".
 *
 * This is content, not a rules engine: the asset never grants a discount, unlocks a dialogue or
 * changes an attitude. Gameplay systems own those, and this set only describes them where a
 * designer has written the description. A project that has not built the consequences yet
 * authors nothing, and the Dossier shows a panel that says exactly that.
 */
UCLASS(BlueprintType, Const, meta = (DisplayName = "Territory Relationship Consequences"))
class TERRITORYFRAMEWORK_API UTerritoryRelationshipConsequenceSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** The lines per band. A band with no entry prints nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Relationships")
	TArray<FTerritoryBandConsequence> Bands;

	/** The authored lines for one band, empty when the designer wrote none. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	TArray<FText> GetConsequences(ETerritoryRelationshipBand Band) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
