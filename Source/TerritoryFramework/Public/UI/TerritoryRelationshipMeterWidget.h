// Copyright HOP TRENDY. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TerritoryRelationshipMeterWidget.generated.h"

class UProgressBar;
class UTextBlock;

/**
 * One axis of what a person feels about the player, drawn as a meter.
 *
 * The four axes are separate on purpose (an NPC can fear the player and still dislike them), and a
 * reader understands a bar faster than a signed number, so the Dossier shows a labelled meter per
 * axis instead of a row of values.
 *
 * The bar is bipolar: the axis runs from -100 to +100, so the fill starts in the middle and grows
 * towards whichever end the value sits on. An axis nobody has recorded yet draws an empty rail and
 * says so - printing 0 would read as "no feeling", which is a different claim.
 */
UCLASS(BlueprintType, Blueprintable)
class TERRITORYFRAMEWORK_API UTerritoryRelationshipMeterWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * Fills the meter for one axis.
	 *
	 * @param Label      Player-facing axis name ("Trust", "Fear", ...).
	 * @param Value      Signed axis value; the meter clamps it to the documented range.
	 * @param bKnown     False when this campaign has never recorded the axis.
	 * @param AxisHint   One sentence on what the axis means, shown as the widget's tooltip.
	 */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void InitializeRelationshipMeter(const FText& Label, int32 Value, bool bKnown, const FText& AxisHint,
		const FName& IconName = NAME_None);

	/** The axis value the meter is currently drawing. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	int32 GetMeterValue() const { return MeterValue; }

	/** True when the meter is drawing a recorded value rather than an empty rail. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	bool IsMeterKnown() const { return bMeterKnown; }

	/** The fraction of the rail the fill covers, 0..1, with the middle standing for a zero axis. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	float GetMeterFraction() const;

	/** The colour the fill uses for the current axis value. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	FLinearColor GetMeterFillColor() const;

protected:
	/**
	 * Draws the stored axis once the widget's own children exist.
	 *
	 * InitializeRelationshipMeter runs while the Dossier is still building the row, before these
	 * bindings are resolved, so without this the meter would keep whatever the Blueprint authored
	 * (a placeholder label) no matter which axis it was handed.
	 */
	virtual void NativeConstruct() override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MeterLabelText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> MeterBar;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MeterValueText;

	/** Optional axis icon (handshake, star, skull, sparkles); the row reads faster with one. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> MeterIcon;

	/** The icon the meter draws, if any. */
	UPROPERTY(Transient)
	FName MeterIconName;

	/** Writes the current axis onto the bound widgets. Safe to call on its own. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void RefreshMeter();

	/** Lowest value the axes clamp to (mirrors FTerritoryStandingDimensions). */
	static constexpr int32 MeterMinimum = -100;

	/** Highest value the axes clamp to (mirrors FTerritoryStandingDimensions). */
	static constexpr int32 MeterMaximum = 100;

private:
	UPROPERTY(Transient)
	FText MeterLabel;

	UPROPERTY(Transient)
	FText MeterHint;

	UPROPERTY(Transient)
	int32 MeterValue = 0;

	UPROPERTY(Transient)
	bool bMeterKnown = false;
};
