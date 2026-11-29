// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/TerritoryRelationshipTypes.h"

#include "TerritoryRelationshipCardWidget.generated.h"

class UBorder;
class UImage;
class UProgressBar;
class UTextBlock;
class UNarrativeCommonButtonBase;

/** A card was picked in the directory. The page opens that person's detail panel. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTerritoryRelationshipCardSelected, FGuid, SubjectId);

/**
 * One person's card in the Dossier's relationship directory: portrait, name, the faction line,
 * the standing pill and the bar that reads the same number.
 *
 * The card is a view over the relationship read model; it owns nothing. Colours come from the
 * band so the pill, the bar and the word can never disagree, and a subject the registry does
 * not name still draws - with its short id and no portrait rather than a borrowed face.
 */
UCLASS(BlueprintType, Blueprintable)
class TERRITORYFRAMEWORK_API UTerritoryRelationshipCardWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Bind this card to one subject row. Safe before the widget is constructed. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void InitializeRelationshipCard(const FTerritoryRelationshipSubjectView& InView);

	/**
	 * Marks this card as the one the detail panel is showing. Selection is a state of the
	 * screen, not of the record, so it is set from the outside instead of being stored twice.
	 */
	void SetRelationshipCardSelected(bool bSelected);

	/** The row this card is showing, for a parent that wants to re-read it. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	const FTerritoryRelationshipSubjectView& GetRelationshipCard() const { return View; }

	/** Raised when the card's own button is pressed. */
	UPROPERTY(BlueprintAssignable, Category = "Territory|Relationships")
	FOnTerritoryRelationshipCardSelected OnRelationshipSelected;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;

	/** Optional bindings: a card authored without one simply shows less, never a blank frame. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> CardSurface;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> PortraitImage;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SubtitleText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> StandingBar;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StandingValueText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> SelectButton;

private:
	/** Apply the current row to the authored widgets. */
	void RefreshCard();

	/** The colour the band gets, shared with the page's detail panel. */
	static FLinearColor GetBandColor(ETerritoryRelationshipBand Band);

	/** Announce the pick. */
	UFUNCTION()
	void HandleSelectClicked();

	FTerritoryRelationshipSubjectView View;

	/** True while this card is the one the detail panel shows. */
	bool bIsSelectedCard = false;
};
