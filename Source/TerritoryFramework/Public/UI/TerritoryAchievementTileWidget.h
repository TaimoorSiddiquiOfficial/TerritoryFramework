// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "Blueprint/IUserObjectListEntry.h"
#include "Blueprint/UserWidget.h"
#include "CoreMinimal.h"
#include "Core/TerritoryAchievementTypes.h"

#include "TerritoryAchievementTileWidget.generated.h"

class UBorder;
class UImage;
class UTextBlock;

/**
 * One tile on the Dossier's Achievements page.
 *
 * The widget owns presentation only: name, description, icon, and an honest line about
 * whether the milestone is earned. A hidden achievement that is not unlocked deliberately
 * shows no name, description or icon - the authority blanks them, and this widget must not
 * put them back.
 */
UCLASS(Abstract, BlueprintType, Blueprintable)
class TERRITORYFRAMEWORK_API UTerritoryAchievementTileWidget : public UUserWidget, public IUserObjectListEntry
{
	GENERATED_BODY()

public:
	/** Fills the tile from a view struct (used by hand-placed tiles and by tests). */
	UFUNCTION(BlueprintCallable, Category = "Territory|Achievements")
	void InitializeAchievementView(const FTerritoryAchievementView& InView);

	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	FTerritoryAchievementView GetAchievementView() const { return View; }

	/** The headline: authored name, or the honest placeholder for a secret. */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	static FText GetAchievementNameText(const FTerritoryAchievementView& InView);

	/** The line under it: earned when, progress towards the target, or "still locked". */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	static FText GetAchievementStatusText(const FTerritoryAchievementView& InView);

	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	static FText GetAchievementDescriptionText(const FTerritoryAchievementView& InView);

	/** Tile colour: earned tiles stay bright, locked ones recede. */
	UFUNCTION(BlueprintPure, Category = "Territory|Achievements")
	static FLinearColor GetAchievementTileColor(const FTerritoryAchievementView& InView);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;

	/** Optional: a tile without these still works, it just shows less. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements", meta = (BindWidgetOptional))
	TObjectPtr<UBorder> TileSurface;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements", meta = (BindWidgetOptional))
	TObjectPtr<UImage> IconImage;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> DescriptionText;

	/** Drawn over a locked tile; collapsed once the milestone is earned. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements", meta = (BindWidgetOptional))
	TObjectPtr<UBorder> LockedOverlay;

private:
	void RefreshView();

	UPROPERTY(Transient)
	FTerritoryAchievementView View;
};
