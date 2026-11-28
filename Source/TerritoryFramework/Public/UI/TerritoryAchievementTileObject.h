// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/TerritoryAchievementTypes.h"
#include "UObject/Object.h"

#include "TerritoryAchievementTileObject.generated.h"

/**
 * One achievement handed to a TileView.
 *
 * List and tile views render UObject items, not structs, so the view struct the authority
 * builds is wrapped once per row. The object is transient by design: the authority owns the
 * data, this only carries it to a widget.
 */
UCLASS(BlueprintType)
class TERRITORYFRAMEWORK_API UTerritoryAchievementTileObject : public UObject
{
	GENERATED_BODY()

public:
	void SetAchievementView(const FTerritoryAchievementView& InView) { View = InView; }

	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	FTerritoryAchievementView GetAchievementView() const { return View; }

	/** False for a recycled item that has not been filled yet. */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	bool HasAchievementView() const { return View.AchievementTag.IsValid(); }

private:
	UPROPERTY(Transient)
	FTerritoryAchievementView View;
};
