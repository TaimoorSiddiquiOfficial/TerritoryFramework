// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/IUserObjectListEntry.h"
#include "UI/TerritoryInteractionState.h"
#include "UI/TerritoryRelationshipTypes.h"

#include "TerritoryRelationshipCardWidget.generated.h"

class UBorder;
class UImage;
class UProgressBar;
class UTextBlock;
class UNarrativeCommonButtonBase;
class UWidgetAnimation;

/** A card was picked in the directory. The page opens that person's detail panel. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTerritoryRelationshipCardSelected, FGuid, SubjectId);

/**
 * The list item a virtualized directory hands to a card entry.
 *
 * The page owns no card widgets when the list drives the directory: it hands the list one of these
 * per person, and the list recycles card widgets as the player scrolls. It carries the same row the
 * non-virtualized path passes straight to the card.
 */
UCLASS(BlueprintType)
class TERRITORYFRAMEWORK_API UTerritoryRelationshipCardObject : public UObject
{
	GENERATED_BODY()

public:
	/** Fill this item with the row the card should draw. */
	void SetRelationshipView(const FTerritoryRelationshipSubjectView& InView) { View = InView; }

	/** The row this item carries. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	const FTerritoryRelationshipSubjectView& GetRelationshipView() const { return View; }

private:
	UPROPERTY()
	FTerritoryRelationshipSubjectView View;
};

/**
 * One person's card in the Dossier's relationship directory: portrait, name, the faction line,
 * the standing pill and the bar that reads the same number.
 *
 * The card is a view over the relationship read model; it owns nothing. Colours come from the
 * band so the pill, the bar and the word can never disagree, and a subject the registry does
 * not name still draws - with its short id and no portrait rather than a borrowed face.
 */
UCLASS(BlueprintType, Blueprintable)
class TERRITORYFRAMEWORK_API UTerritoryRelationshipCardWidget : public UUserWidget,
	public IUserObjectListEntry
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

	/**
	 * Selects this card, exactly as clicking it does.
	 *
	 * The card's own button and any page or Blueprint that drives the directory go through here, so
	 * a listener bound to OnRelationshipSelected hears the choice whichever route was taken. A
	 * virtualized list hands out its own entry widgets, and without one entry point the click was
	 * easy to leave unbound (which is how the directory ended up ignoring taps).
	 */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void RequestRelationshipSelection();

	/**
	 * Draws the card in one of its three authored button states.
	 *
	 * The card's own button reports hover and press, and a page that wants to show a card as
	 * chosen asks for Active. Colour still comes from the band; the states only add motion, so a
	 * card authored without the sequences simply does not move.
	 */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void SetCardInteractionState(ETerritoryInteractionState State);

	/** The state the card is currently drawn in. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	ETerritoryInteractionState GetCardInteractionState() const { return InteractionState; }

	//~ Begin IUserObjectListEntry
	/** A virtualized list hands the card its row through this instead of InitializeRelationshipCard. */
	virtual void NativeOnListItemObjectSet(UObject* ListItemObject) override;
	//~ End IUserObjectListEntry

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

	/** The three authored button-state sequences; a card authored without them still works. */
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> NormalStateAnimation;

	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> HoverStateAnimation;

	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> ActiveStateAnimation;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> SelectButton;

private:
	/** Apply the current row to the authored widgets. */
	void RefreshCard();

	/**
	 * Draw the portrait without blocking the game thread. A face that is not resident yet is asked
	 * for asynchronously and the frame stays hidden until it arrives; a card that scrolls away or is
	 * reused for someone else drops the answer instead of painting the wrong person.
	 */
	void ApplyPortrait();

	/** The colour the band gets, shared with the page's detail panel. */
	static FLinearColor GetBandColor(ETerritoryRelationshipBand Band);

	FTerritoryRelationshipSubjectView View;

	/** True while this card is the one the detail panel shows. */
	bool bIsSelectedCard = false;

	/** The card's own button reports hover and press; the card turns that into a state. */
	void HandleSelectButtonHovered();
	void HandleSelectButtonUnhovered();
	void HandleSelectButtonPressed();
	void HandleSelectButtonReleased();

	/** Pick the sequence that matches hover, press and selection, and play it once. */
	void RefreshInteractionState();

	ETerritoryInteractionState InteractionState = ETerritoryInteractionState::Normal;

	bool bIsHoveredCard = false;

	bool bIsPressedCard = false;

	/** The in-flight portrait request, cancelled when the card goes away. */
	TSharedPtr<struct FStreamableHandle> PortraitHandle;

	/** The path the in-flight request was made for, so a reused card can ignore a stale answer. */
	FSoftObjectPath RequestedPortraitPath;
};
