// Copyright (c) Hop Trendy. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/TerritoryStandingTypes.h"
#include "UI/TerritoryInteractionState.h"
#include "UI/TerritoryRelationshipTypes.h"
#include "Widgets/NarrativeCommonButtonBase.h"
#include "Blueprint/UserWidget.h"
#include "TerritoryRelationshipDetailWidget.generated.h"

class UBorder;
class UHorizontalBox;
class UImage;
class UProgressBar;
class UScrollBox;
struct FStreamableHandle;
class UTextBlock;
class UWidgetAnimation;
class UVerticalBox;
class UTerritoryRelationshipConsequenceRowWidget;
class UTerritoryRelationshipMemoryEntryWidget;
class UTerritoryRelationshipMeterWidget;

/** The detail page asked to go back to the directory it was opened from. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnTerritoryRelationshipDetailBackRequested);

/**
 * One person, read in full: portrait, standing pill, the four dimensions, who they run with,
 * when the campaign last touched them, what it remembers and what the band does to you.
 *
 * The page owns no data. The Dossier hands it a resolved view and it draws that view, which is
 * why a screen can be re-read without asking the ledger anything.
 *
 * A fresh tree on purpose: the previous detail page grew out of repeated edits to a shared
 * widget tree and its rows started painting over each other. Every row here is a named child of
 * one vertical box, so a row's height is its content and nothing overlaps by construction.
 */
UCLASS(Blueprintable)
class TERRITORYFRAMEWORK_API UTerritoryRelationshipDetailWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Fill the page. Text the campaign does not know stays empty and collapses its row. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void SetRelationshipDetail(
		const FTerritoryRelationshipSubjectView& Subject,
		const TArray<FTerritoryRelationshipMemoryView>& Memories,
		const TArray<FText>& Consequences);

	/** Show this page for the subject it was last given. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void ShowRelationshipDetail();

	/**
	 * Keep the column occupied while nobody is selected.
	 *
	 * A page that collapses until the first choice leaves the list and the search field to
	 * reflow, so the whole screen jumps the moment a choice is recorded. The placeholder holds
	 * the space and says what to do instead.
	 */
	void ShowRelationshipDetailPlaceholder();

	/** Hide the page without forgetting the subject. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void HideRelationshipDetail();

	/** Ask the owner to go back to the directory. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void RequestBack();

	/** The subject this page is currently describing, for a caller that needs to match it. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	FGuid GetRelationshipSubjectId() const { return Subject.SubjectId; }

	/** True when the page has a subject to describe. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	bool HasRelationshipSubject() const { return Subject.SubjectId.IsValid(); }

	/**
	 * Draws the page's Back button in one of its three authored states.
	 *
	 * The page owns the states rather than the shared button asset: a hover lift that only the
	 * Dossier's detail page wants must not change every button in the game.
	 */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void SetDetailInteractionState(ETerritoryInteractionState State);

	/** The state the Back button is currently drawn in. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	ETerritoryInteractionState GetDetailInteractionState() const { return InteractionState; }

	/** Raised when the player presses Back. The Dossier decides what Back means. */
	UPROPERTY(BlueprintAssignable, Category = "Territory|Relationships")
	FOnTerritoryRelationshipDetailBackRequested OnBackRequested;

	/** Widget used for one dimension row. Authored, with a project fallback. */
	UPROPERTY(EditDefaultsOnly, Category = "Territory|Relationships")
	TSubclassOf<UTerritoryRelationshipMeterWidget> RelationshipMeterWidgetClass;

	/** Widget used for one remembered fact. Authored, with a project fallback. */
	UPROPERTY(EditDefaultsOnly, Category = "Territory|Relationships")
	TSubclassOf<UTerritoryRelationshipMemoryEntryWidget> MemoryEntryWidgetClass;

	/** Widget used for one configured consequence. Authored, with a project fallback. */
	UPROPERTY(EditDefaultsOnly, Category = "Territory|Relationships")
	TSubclassOf<UTerritoryRelationshipConsequenceRowWidget> ConsequenceRowWidgetClass;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** Paint the stored view. Safe to call before the bindings exist: it simply draws nothing. */
	void RefreshDetail();

	/**
	 * Reads the width the page was actually given and lays the two long sections out for it.
	 *
	 * A 780 pixel panel cannot hold memory and consequences side by side, and squeezing them
	 * there is what made the rows crawl over each other. Wide panels keep the reference
	 * arrangement, narrow ones stack the sections inside the scrolling region.
	 */
	void ApplyResponsiveDetailLayout();

	/** Portrait streamed in; ignored when the page has already moved to somebody else. */
	void HandlePortraitLoaded(FSoftObjectPath RequestedPath);

	/** The in-flight portrait request, kept so a superseded one can be cancelled. Not reflected. */
	TSharedPtr<FStreamableHandle> PortraitLoadHandle;

	/** The soft path the in-flight portrait request belongs to. */
	FSoftObjectPath PendingPortraitPath;

	UFUNCTION()
	void HandleBackClicked();

	/** The three authored button-state sequences; a page authored without them still works. */
	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> NormalStateAnimation;

	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> HoverStateAnimation;

	UPROPERTY(Transient, meta = (BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> ActiveStateAnimation;

	/** The Back button reports hover and press; the page turns that into a state. */
	void HandleBackButtonHovered();
	void HandleBackButtonUnhovered();
	void HandleBackButtonPressed();
	void HandleBackButtonReleased();

	/** Pick the sequence that matches hover and press, and play it once. */
	void RefreshInteractionState();

	ETerritoryInteractionState InteractionState = ETerritoryInteractionState::Normal;

	bool bIsHoveredButton = false;

	bool bIsPressedButton = false;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RoleText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StoryText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> StatusPill;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> StatusIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> Portrait;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> StandingBar;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StandingText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> DimensionsBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FactionCaptionText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> FactionIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FactionText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LastCaptionText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LastText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> LastTimeText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MemoriesHeaderText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> MemoriesBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MemoriesEmptyText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ConsequencesHeaderText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> ConsequencesBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ConsequencesEmptyText;

	/** The one bounded reading region: identity sits above it, the Back button below it. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UScrollBox> DetailScroll;

	/** Holds the two long sections when the panel is too narrow for them side by side. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> DetailSectionsBox;

	/** Holds the same two sections side by side when there is room for both. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UHorizontalBox> DetailSectionsRow;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> MemoriesPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> ConsequencesPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> BackButton;

private:
	FTerritoryRelationshipSubjectView Subject;
	TArray<FTerritoryRelationshipMemoryView> Memories;
	TArray<FText> Consequences;
};
