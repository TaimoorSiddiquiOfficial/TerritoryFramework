// Copyright HOP TRENDY. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TerritoryRelationshipConsequenceRowWidget.generated.h"

class UImage;
class UTextBlock;

/**
 * One consequence line on the NPC relationship page.
 *
 * Configured effects read as promises the campaign actually made; an unconfigured band reads as
 * an honest one-liner at reduced emphasis. The row never decides what a band means - it prints
 * what the consequence set says, so the page cannot advertise a treaty the game does not keep.
 */
UCLASS(BlueprintType, Blueprintable)
class TERRITORYFRAMEWORK_API UTerritoryRelationshipConsequenceRowWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * Fills one consequence line.
	 *
	 * @param Line        The authored consequence, or the honest "not authored yet" sentence.
	 * @param bConfigured False for the explaining line, which draws dimmer and without a tick.
	 */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void InitializeConsequenceRow(const FText& Line, bool bConfigured);

	/** The line the row is drawing, so a test can read back what it was handed. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	const FText& GetConsequenceLine() const { return ConsequenceLine; }

	/** True when the line names a consequence the campaign configured. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	bool IsConsequenceConfigured() const { return bConsequenceConfigured; }

protected:
	virtual void NativeConstruct() override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> RowCheckIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RowText;

	/** Writes the stored line onto the bound widgets. Safe to call on its own. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void RefreshConsequenceRow();

private:
	FText ConsequenceLine;
	bool bConsequenceConfigured = false;
};
