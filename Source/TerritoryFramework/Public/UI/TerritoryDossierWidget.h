#pragma once

#include "CoreMinimal.h"
#include "Core/TerritoryCollectibleTypes.h"
#include "GameplayTagContainer.h"
#include "UI/TerritoryActivatableWidget.h"
#include "UI/TerritoryDossierTypes.h"
#include "Core/TerritoryEvidenceTypes.h"
#include "Core/TerritoryStandingTypes.h"
#include "UI/TerritoryRelationshipTypes.h"
#include "TerritoryDossierWidget.generated.h"

class UEditableTextBox;
class UTextBlock;
class UVerticalBox;
class UWidgetSwitcher;
class UWidgetAnimation;
class UListView;
class UTileView;
class USizeBox;
class UNarrativeCommonButtonBase;
class UTerritoryDossierRowWidget;
class UTerritoryDossierEntryObject;
class UTerritoryCollectibleTileWidget;
class UTerritoryCollectibleTileObject;
class UTerritoryCollectibleSubsystem;
class UTerritoryAchievementTileWidget;
class UTerritoryAchievementTileObject;
class UTerritoryAchievementSubsystem;

/** Asks the hosting screen to focus one Territory (the Dossier itself owns no map state). */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTerritoryDossierFocusRequested, FGameplayTag, TerritoryTag);

/**
 * The Dossier: one screen for the player's history in this campaign.
 *
 * The shell owns seven drawers and a category chip row for the timeline. History, Logs and
 * Statistics are read-only projections of the evidence ledger; Collectibles and Achievements read
 * their own authorities' replicated windows; NPC Relationships joins the ledger's facts about a
 * person with the standing that person remembers, plus the authored subject that names them; Lore
 * reads discovered collectibles that carry a description. Every page reports what it does not know
 * instead of inventing rows. Nothing here writes gameplay state, and nothing here invents a second
 * authority for what happened.
 *
 * The widget stays Abstract so the project authors the layout; this class only binds, reads
 * and formats.
 */
UCLASS(Abstract, BlueprintType, Blueprintable)
class TERRITORYFRAMEWORK_API UTerritoryDossierWidget : public UTerritoryActivatableWidget
{
	GENERATED_BODY()

public:
	/** Rebuilds the drawer list from the current ledger projection. */
	UFUNCTION(BlueprintCallable, Category="Territory|Dossier")
	void RefreshDossier();

	/** Selects a drawer and shows its page. */
	UFUNCTION(BlueprintCallable, Category="Territory|Dossier")
	void SetDossierCategory(ETerritoryDossierCategory InCategory);

	/** Drawer currently shown. */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	ETerritoryDossierDrawer GetDossierDrawer() const { return SelectedDrawer; }

	/** Shows a drawer. Drawers without data show their authored placeholder text. */
	UFUNCTION(BlueprintCallable, Category="Territory|Dossier")
	void SetDossierDrawer(ETerritoryDossierDrawer InDrawer);

	/** Localised drawer name. */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	static FText GetDossierDrawerText(ETerritoryDossierDrawer Drawer);

	/**
	 * Navigation label for a drawer: the drawer name on the first line and a one-line
	 * description on the second, the way the reference sidebar labels each entry.
	 */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	static FText GetDossierDrawerNavText(ETerritoryDossierDrawer Drawer);

	/** The one-line promise of what the page holds, shown as the nav button's tooltip. */
	static FText GetDossierDrawerSubtitleText(ETerritoryDossierDrawer Drawer);

	/**
	 * What a drawer without backing data says. Batch 1 explains the gap instead of drawing
	 * placeholder rows that a player would read as real history.
	 */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	static FText GetDossierPlaceholderText(ETerritoryDossierDrawer Drawer);

	/** Drawer currently selected. */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	ETerritoryDossierCategory GetDossierCategory() const { return SelectedCategory; }

	/**
	 * Newest-first view of the facts this client can actually see, narrowed to the selected
	 * drawer. An empty array means "no visible records", which is why readiness is reported
	 * separately by GetDossierLedgerState().
	 */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	TArray<FTerritoryDossierRecordView> GetHistoryRecords() const;

	/** Readiness and retention counters, so the screen can say when history is incomplete. */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	FTerritoryDossierLedgerState GetDossierLedgerState() const;

	/** Why the list is empty right now: unavailable, trimmed, nothing recorded, or filtered out. */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	FText GetHistoryEmptyStateText() const;

	/** Localised drawer name. */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	static FText GetDossierCategoryText(ETerritoryDossierCategory Category);

	/** Drawer a fact belongs to. Derived from the tag hierarchy; never stored. */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	static ETerritoryDossierCategory ResolveDossierCategory(FGameplayTag EvidenceTag);

	/** True when a record's category passes the active History filter. */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	static bool MatchesDossierFilter(ETerritoryDossierCategory Filter, ETerritoryDossierCategory Category);

	/** One-line fact summary for a record row. */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	static FText GetEvidenceHeadlineText(const FTerritoryDossierRecordView& Record);

	/** Subject, faction, territory and campaign-time line for a record row. */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	static FText GetEvidenceMetaText(const FTerritoryDossierRecordView& Record);

	/**
	 * Subject line on its own, for the reference card where the subject is its own column.
	 * A fact recorded without a subject says so instead of printing an empty GUID.
	 */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	static FText GetEvidenceEntityText(const FTerritoryDossierRecordView& Record);

	/** Campaign-time readout on its own, so a card can print the moment next to the text. */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	static FText GetEvidenceTimeText(const FTerritoryDossierRecordView& Record);

	/**
	 * Accent colour for a drawer. The palette lives in one place so the list reads as
	 * categories (control, conflict, stealth, diplomacy, tales) instead of one grey column.
	 */
	UFUNCTION(BlueprintPure, Category="Territory|Dossier")
	static FLinearColor GetDossierCategoryAccentColor(ETerritoryDossierCategory Category);

	/** Raised when a row asks to focus its Territory. */
	UPROPERTY(BlueprintAssignable, Category="Territory|Dossier")
	FOnTerritoryDossierFocusRequested OnTerritoryFocusRequested;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual void NativeDestruct() override;

	/** History | Notes | Collectibles | Relationships, in that order. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidgetSwitcher> DossierSwitcher;

	/** Hosts the built record rows. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> HistoryEntries;

	/** Explains an empty list instead of leaving it blank. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> HistoryEmptyText;

	/**
	 * Optional virtualised History list. The reference dashboard wants a real ListView, so when a
	 * designer authors one the shell fills it with UTerritoryDossierEntryObject entries and leaves
	 * HistoryEntries alone; the plain VerticalBox stays as the fallback for hand-built rows.
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UListView> HistoryList;

	/** Hosts the session-log lines built from the ledger. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> LogsEntries;

	/** Explains an empty log instead of leaving it blank. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> LogsEmptyText;

	/** Hosts the aggregate rows derived from the ledger. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> StatisticsEntries;

	/** Explains why a statistic cannot be shown yet instead of printing a zero. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StatisticsEmptyText;

	/** Optional headline. The class writes it so the screen is localised in one place. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> TitleText;

	/** Optional status line: the real retention counters, or the reason they are unknown. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_HistoryTab;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_CollectiblesTab;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_RelationshipsTab;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_LogsTab;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_StatisticsTab;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_AchievementsTab;

	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_LoreTab;

	/** All Evidence chip, the default filter. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_FilterAll;

	/** Control chip: captures and lost territories. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_FilterControl;

	/** Conflict chip: guards and attackers killed. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_FilterConflict;

	/** Stealth chip: exposures and compromised disguises. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_FilterStealth;

	/** Diplomacy chip: treaties signed and broken. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_FilterDiplomacy;

	/** Tales chip: quests and dialogues completed. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_FilterTales;

	/** Row widget class built into HistoryEntries. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Territory|Dossier")
	TSubclassOf<UTerritoryDossierRowWidget> RecordRowWidgetClass;

	/**
	 * Optional collectible grid. The reference design calls for a tile wall, so this is a
	 * UTileView; the authored placeholder text stays visible when no grid is authored.
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTileView> CollectiblesGrid;

	/** Optional "x of y found" line above the grid. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> CollectiblesProgressText;

	/**
	 * Tile widget class for the collectibles grid, and for a hand-built tile wall. Configured
	 * with the tile class by the designer, the same way RecordRowWidgetClass is.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Territory|Dossier")
	TSubclassOf<UTerritoryCollectibleTileWidget> CollectibleTileWidgetClass;

	/**
	 * Optional achievement grid. Milestones come from the achievement authority, so this is a
	 * tile wall like the collectibles one; a page with no grid keeps its placeholder text.
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTileView> AchievementsGrid;

	/** Optional "x of y earned" line above the grid. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> AchievementsProgressText;

	/** Tile widget class for the achievements grid, configured by the designer. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Territory|Dossier")
	TSubclassOf<UTerritoryAchievementTileWidget> AchievementTileWidgetClass;

	/**
	 * Dashboard previews. The reference layout shows the History timeline in the middle with the
	 * collection, the people and the newest log lines beside and below it; each of these is the
	 * same read model the full page reads, capped so the dashboard stays a summary. A WBP that
	 * authors none of them keeps the single-page layout it has today.
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTileView> CollectiblesPreviewGrid;

	/** "x of y found" line beside the preview grid. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> CollectiblesPreviewProgressText;

	/** Preview of the people the campaign remembers, standing included. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> RelationshipsPreviewEntries;

	/** Header line beside the relationships preview: how many people, and why it may be unknown. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> RelationshipsPreviewProgressText;

	/** Preview of the newest log lines, newest first. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> LogsPreviewEntries;

	/** Preview of the ledger counters. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> StatisticsPreviewEntries;

	/** Preview of the milestones the campaign holds. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTileView> AchievementsPreviewGrid;

	/** "x of y earned" line beside the achievements preview. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> AchievementsPreviewProgressText;

	/** "View all" affordance on the relationships preview; switches to that drawer. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_RelationshipsViewAll;

	/** "View all" affordance on the achievements preview; switches to that drawer. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_AchievementsViewAll;

	/**
	 * Extends the History list by one page. The ledger can hold hundreds of facts, and a list
	 * that silently ends is indistinguishable from one that lost rows, so the button is only
	 * shown while the filtered ledger really holds more rows than the list is showing.
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_LoadMore;

	/** Row that hosts the load-more button, hidden when the list already shows everything. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> LoadMoreRow;

	/** Column that hosts the dashboard's collectible and relationship previews. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> RightColumn;

	/** Row that hosts the dashboard's log, statistic and achievement previews. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UWidget> DashboardBottomRow;

	/** Column that holds the sidebar, narrowed by the compact layout so the timeline keeps room. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<USizeBox> SidebarSize;

	/**
	 * Optional Relationships page. Rows are built at runtime from the diplomacy authority
	 * and the evidence ledger, so the page needs no authored row asset; a designer who
	 * authors neither of these two widgets keeps the page's honest placeholder text.
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> RelationshipsEntries;

	/**
	 * Optional filter chips above the directory, in filter order (All, Allies, Rivals, Trusted).
	 *
	 * The page binds whichever of them a designer authored; a chip with no binding is simply
	 * not offered, so a smaller layout can drop filters without breaking the page.
	 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_RelFilterAll;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_RelFilterAllies;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_RelFilterRivals;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_RelFilterTrusted;

	/** Optional directory box: one relationship card per known person, filtered by the chips. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UWrapBox> RelationshipsDirectoryBox;

	/**
	 * Optional virtualized directory. A project that authors a list here gets recycled cards; the
	 * wrap box beside it stays the fallback for a shell that has no list.
	 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UTileView> RelationshipsDirectoryList;

	/** Optional line beside the directory: how many people the filter is showing. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelationshipsDirectoryProgressText;

	/** Optional detail panel: everything the campaign remembers about the selected person. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UWidget> RelationshipsDetailPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UImage> RelDetailPortrait;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UVerticalBox> RelDetailNameBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelDetailNameText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelDetailRoleText;

	/** The Narrative NPC profile and dialogue behind the selected subject, when it has one. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelDetailProfileText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelDetailBandText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelDetailStandingText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UProgressBar> RelDetailStandingBar;

	/** One row per recorded dimension; a dimension nobody has moved reads as not recorded. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> RelDetailDimensionsBox;

	/** The ledger's own rows for this person, newest first. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> RelDetailMemoriesBox;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelDetailMemoriesHeaderText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelDetailMemoriesEmptyText;

	/** What this band means for the player, as authored; empty when the project wrote none. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> RelDetailConsequencesBox;

	/**
	 * Optional heading above the consequence list. The list states what the campaign has been
	 * configured to do for a band, not what is live right now, so the heading says so.
	 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelDetailConsequencesHeaderText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelDetailFactionText;

	/** The band's status pill: its colour, icon and word, so standing reads at a glance. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UBorder> RelStatusPill;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UImage> RelStatusIcon;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelStatusText;

	/** The aside column: who this person serves, and when the player last met them. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelDetailFactionCaptionText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UImage> RelFactionIcon;

	/** The two-column body: what happened between you on the left, what it earned on the right. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UHorizontalBox> RelDetailBodyRow;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UVerticalBox> RelMemoriesPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UVerticalBox> RelConsequencesPanel;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UVerticalBox> RelAsideBox;

	/** The panel and row the aside moves between when the screen is too narrow for a column. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UVerticalBox> RelationshipsDetailStack;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UHorizontalBox> RelDetailHeaderRow;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UBorder> RelationshipsDirectoryPanel;

	/** Faction and last interaction, inside the detail stack rather than beside the name. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UHorizontalBox> RelAsideInlineRow;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UScrollBox> RelDetailScroll;

	/**
	 * The detail page, authored as its own widget. The legacy nodes above stay for shells that
	 * predate it, but this page owns the look: one vertical flow, nothing can paint over a
	 * neighbour.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Territory|Dossier")
	TSubclassOf<class UTerritoryRelationshipDetailWidget> RelationshipDetailWidgetClass;

	UPROPERTY(Transient)
	TObjectPtr<class UTerritoryRelationshipDetailWidget> RelationshipDetailWidget;

	/** Create the detail page once and keep it wired to this screen's Back behaviour. */
	class UTerritoryRelationshipDetailWidget* EnsureRelationshipDetailWidget();

	UFUNCTION()
	void HandleRelationshipDetailWidgetBack();

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UHorizontalBox> RelationshipsBodyRow;

	/** Below the column threshold the two panels take turns instead of sharing the row. */
	bool bNarrowRelationshipPanel = false;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelLastInteractionCaptionText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelLastInteractionText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelLastInteractionTimeText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UNarrativeCommonButtonBase> Btn_RelDetailBack;

	/** Card class the directory spawns. Falls back to the authored demo card when unset. */
	UPROPERTY(EditDefaultsOnly, Category = "Territory|Dossier|Relationships")
	TSubclassOf<class UTerritoryRelationshipCardWidget> RelationshipCardWidgetClass;

	/** Meter class the detail panel spawns per axis. Falls back to the authored meter when unset. */
	UPROPERTY(EditDefaultsOnly, Category = "Territory|Dossier|Relationships")
	TSubclassOf<class UTerritoryRelationshipMeterWidget> RelationshipMeterWidgetClass;

	/**
	 * Memory entry class the timeline spawns. Falls back to the plain stat row the page built
	 * before this widget existed, so an older shell still renders.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Territory|Dossier|Relationships")
	TSubclassOf<class UTerritoryRelationshipMemoryEntryWidget> RelationshipMemoryEntryWidgetClass;

	/** Consequence row class; falls back to the same plain row when unset. */
	UPROPERTY(EditDefaultsOnly, Category = "Territory|Dossier|Relationships")
	TSubclassOf<class UTerritoryRelationshipConsequenceRowWidget> RelationshipConsequenceRowWidgetClass;

	/** The person the detail panel is showing; an invalid id means "nothing selected yet". */
	FGuid SelectedRelationshipSubject;

	// Set when the player closes the detail panel: a later refresh must not reopen it.
	bool bRelationshipDetailDismissed = false;

	/** Which chip is on. All by default, so the page always shows the whole directory. */
	ETerritoryRelationshipFilter RelationshipsFilter = ETerritoryRelationshipFilter::All;

	/** Strong references to the cards the directory spawned, so a refresh can rebind them. */
	TArray<TObjectPtr<class UTerritoryRelationshipCardWidget>> RelationshipCards;

	/** The items handed to the virtualized directory; the list owns their card widgets. */
	TArray<TObjectPtr<class UTerritoryRelationshipCardObject>> RelationshipCardObjects;

	/** Optional summary line above the relationship rows. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> RelationshipsProgressText;

	/** The filter chips: they belong to the directory, not to a page about one person. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UHorizontalBox> RelationshipsChipRow;

	/**
	 * Free-text filter over the directory. Matches the subject name and the role text, so a player
	 * can type "hashir" or "leader" and still land on the person they mean.
	 */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<class UEditableTextBox> RelationshipsSearchBox;

	/** Optional footer that spells out the keys this page answers to. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> RelationshipsHintText;

	/** Optional "nothing recorded yet" copy, hidden as soon as the page has rows. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> RelationshipsPlaceholderText;

	/** Optional reveal animation, same authoring contract as the Territory journal. */
	UPROPERTY(Transient, meta=(BindWidgetAnimOptional))
	TObjectPtr<UWidgetAnimation> DossierReveal;

private:
	/** Reads the drawer navigation contract (name, empty-state copy, switcher index). */
	friend class FTFDossierDrawerContract;

	UPROPERTY(Transient)
	ETerritoryDossierCategory SelectedCategory = ETerritoryDossierCategory::All;

	UPROPERTY(Transient)
	ETerritoryDossierDrawer SelectedDrawer = ETerritoryDossierDrawer::History;

	/** Buttons this instance bound, so NativeDestruct unbinds exactly those. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNarrativeCommonButtonBase>> BoundTabButtons;

	/** Filter chips this instance bound, in category order, so the active one can be marked. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNarrativeCommonButtonBase>> BoundFilterChips;

	/** Dashboard affordances this instance bound (view all, load more), unbound on destruct. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNarrativeCommonButtonBase>> BoundActionButtons;

	/** How many History rows one page of the list shows before Load More asks for more. */
	static constexpr int32 HistoryPageSize = 20;

	/** Rows the list currently shows. Grows by HistoryPageSize each time Load More is pressed. */
	int32 HistoryRowLimit = HistoryPageSize;

	/** Rows a dashboard preview panel shows, so the panels stay summaries. */
	static constexpr int32 DashboardPreviewRows = 4;

	/** Tiles a dashboard preview grid shows. */
	static constexpr int32 DashboardPreviewTiles = 4;

	/**
	 * Entries handed to HistoryList. Kept as a strong reference because the list view owns them
	 * only for as long as they are in its item array.
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerritoryDossierEntryObject>> HistoryListEntries;

	/**
	 * Entries handed to CollectiblesGrid, kept alive for the same reason as the History
	 * entries: the tile view holds them only while they are in its item array.
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerritoryCollectibleTileObject>> CollectibleTileEntries;

	/**
	 * Entries handed to CollectiblesPreviewGrid. Separate from the page's array on purpose:
	 * both grids show tiles built from the same authority, and clearing one must not strand
	 * the objects the other grid is still holding.
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerritoryCollectibleTileObject>> CollectiblePreviewTileEntries;

	/**
	 * Entries handed to AchievementsGrid. Kept alive for the same reason as the two lists
	 * above: a tile view only owns its items for as long as they sit in its item array.
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerritoryAchievementTileObject>> AchievementTileEntries;

	/**
	 * Entries handed to AchievementsPreviewGrid, kept separate from the page's array for the
	 * same reason as the collectible preview.
	 */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTerritoryAchievementTileObject>> AchievementPreviewTileEntries;

	void BuildNativeLayout();
	void BindTabButton(UNarrativeCommonButtonBase* Button, ETerritoryDossierDrawer Drawer);

	/**
	 * Puts the whole screen on the shared Territory type scale through TerritoryUITheme, so the
	 * authored shell and every generated row use the configured interface font and the same
	 * sizes and roles as the rest of the game's menus.
	 */
	void ApplyTypeScale();
	void BindFilterChip(UNarrativeCommonButtonBase* Button, ETerritoryDossierCategory Category);
	void WriteHeaderText();

	/**
	 * Labels every bound chip and marks the active one, so the History page always shows which
	 * filter is in force instead of letting the list look arbitrarily short.
	 */
	void RefreshFilterChips();

	/**
	 * Fills HistoryList with one entry per record, at most Limit rows (0 means every row).
	 * A ListView rebuilds its rows on demand, so the entries — not widgets — are the thing this
	 * class hands over.
	 */
	void FillHistoryList(const TArray<FTerritoryDossierRecordView>& Records, int32 Limit);

	/** Binds a dashboard affordance and writes its label, so the copy stays in one file. */
	void BindActionButton(UNarrativeCommonButtonBase* Button, const FText& Label,
		void (UTerritoryDossierWidget::*Handler)());

	/** Reveals the load-more row only while the filtered ledger holds more rows than are shown. */
	void RefreshHistoryPaging(int32 MatchCount);

	/** Grows the History list by one page and refreshes. */
	void HandleLoadMoreClicked();

	/** Fills every authored dashboard preview from the same read models the pages use. */
	void RefreshDashboardPreviews();

	/**
	 * Steps the dashboard's side previews aside while the widget is too narrow to seat them.
	 * The reference seats three columns; at a small viewport those columns overlap and the
	 * timeline runs underneath them, so below the threshold the timeline keeps the full width
	 * and the previews collapse. Each preview's page is still one sidebar click away.
	 */
	void UpdateDashboardResponsiveness();

	/** Last width the responsiveness pass acted on, so it only moves visibility on real changes. */
	float LastDashboardWidth = -1.f;

	/**
	 * Screen width below which the dashboard keeps its previews. Three columns plus the sidebar
	 * need real room: below this the previews are collapsed and the timeline takes the width,
	 * because a squeezed third column reads worse than no third column. Measured in the same
	 * pixels the viewport and the painted widget report, taking whichever is larger so the
	 * decision cannot feed on itself.
	 */
	static constexpr float DashboardPreviewMinimumWidth = 1100.f;

	/** Sidebar width per tier: a wide screen, a laptop window, and a half-screen viewport. */
	static constexpr float SidebarWidth = 320.f;
	static constexpr float CompactSidebarWidth = 272.f;
	static constexpr float MediumSidebarWidth = 224.f;
	static constexpr float NarrowSidebarWidth = 168.f;
	static constexpr float MediumSidebarMinimumWidth = 900.f;

	/**
	 * Fills CollectiblesGrid from the collectible authority: the authored set joined with the
	 * campaign's findings. Reports "unknown" instead of "0 of 0" when the set is not authored.
	 */
	void FillCollectiblesGrid();

	/** Fills one collectible tile wall (page grid or dashboard preview) and its progress line. */
	void FillCollectibleTiles(UTileView* Target, UTextBlock* ProgressTarget, int32 Limit);

	/** "Found x of y" line, or the honest reason the total is unknown. */
	static FText GetCollectibleProgressText(const FTerritoryCollectibleProgress& Progress);

	/** Progress snapshot from the collectible authority, for the Collectibles page header. */
	static FTerritoryCollectibleProgress GetCollectibleProgressSnapshot(const UObject* WorldContextObject);

	/** The collectible authority for this screen's world, if that world has one. */
	static UTerritoryCollectibleSubsystem* GetCollectibleSubsystem(const UObject* WorldContextObject);

	/**
	 * Fills AchievementsGrid from the achievement authority: authored milestones joined with
	 * the unlocks the campaign holds. A grid with no definitions still shows its rows, so an
	 * unconfigured project sees the milestones it earned rather than an empty page.
	 */
	void FillAchievementsGrid();

	/** Fills one achievement tile wall (page grid or dashboard preview) and its progress line. */
	void FillAchievementTiles(UTileView* Target, UTextBlock* ProgressTarget, int32 Limit);

	/** "x of y earned" line above the grid, honest when the window is not loaded. */
	static FText GetAchievementProgressText(const FTerritoryAchievementSummary& Summary);

	static FTerritoryAchievementSummary GetAchievementProgressSnapshot(const UObject* WorldContextObject);

	/**
	 * Fills RelationshipsEntries from the read model: one row per faction the campaign
	 * scored or recorded facts about, then one row per subject identity it holds facts
	 * about. The page reports treaty state, campaign reputation and fact counts only,
	 * because those are the numbers some system actually owns.
	 */
	void FillRelationshipsList();

	/**
	 * Refreshes the NPC Relationships page: the directory cards, the filter chips' labels and the
	 * detail panel. A shell with no card box keeps its flat list, so both layouts stay valid.
	 */
	void RefreshRelationshipsPage();

	/**
	 * The Dossier is a live screen: a capture, a kill or a promise kept can land while the
	 * player has it open. It binds the authorities it presents and rebuilds only the page that
	 * is on screen, rather than reconstructing every drawer for one new row.
	 */
	void BindAuthorityDelegates();
	void UnbindAuthorityDelegates();

	UFUNCTION()
	void HandleEvidenceRecordedLive(const FTerritoryEvidenceRecord& Record);

	UFUNCTION()
	void HandleStandingChangedLive(const FTerritoryStandingChange& Change);

	/** True while the delegates are bound, so construct and destruct cannot double-bind. */
	bool bBoundToAuthorities = false;

	/** The directory's filtered view of the read model, in the order the page shows it. */
	TArray<FTerritoryRelationshipSubjectView> FilterRelationshipRows(
		const TArray<FTerritoryRelationshipSubjectView>& Rows) const;

	/** Wires one filter chip: its label comes from C++ so the page is localised in one place. */
	void BindRelationshipFilterButton(UNarrativeCommonButtonBase* Button, ETerritoryRelationshipFilter Filter);


	/**
	 * The search filter the player typed, kept as typed text rather than a name so a partial word
	 * still matches. Empty means "no filter".
	 */
	FString RelationshipSearchText;

	/** Last measured width of the relationship panel, used to decide stacking. */
	float RelationshipPanelWidth = 0.f;

	/** True when the subject matches the current search text (name or role, case-insensitive). */
	bool MatchesRelationshipSearch(const struct FTerritoryRelationshipSubjectView& Row) const;

	/** Keeps only the rows whose name, role or last fact matches the search text. */
	TArray<struct FTerritoryRelationshipSubjectView> FilterRelationshipRowsBySearch(
		const TArray<struct FTerritoryRelationshipSubjectView>& Rows) const;

	/** Live filter: every keystroke re-filters the directory, no commit needed. */
	UFUNCTION()
	void HandleRelationshipSearchTextChanged(const FText& Text);

	/** Chips cycle in the authored order so the footer's R key has one honest meaning. */
	void CycleRelationshipFilter();

	/**
	 * Set the directory search from script or Blueprint, the way the journal takes its operations
	 * filter. Handy for a tutorial that highlights a person, and it is what the runtime receipt for
	 * this filter drives.
	 */
	UFUNCTION(BlueprintCallable, Category = "Territory|Dossier")
	void SetRelationshipSearchText(const FText& SearchText);

	UFUNCTION()
	void HandleRelationshipSearchChanged(const FText& Text, ETextCommit::Type CommitMethod);

	/** F jumps to the search box, R cycles the chips, Esc belongs to CommonUI's back path. */
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	void HandleRelationshipFilterClicked(ETerritoryRelationshipFilter Filter);
	/**
	 * Opens the detail panel for the person the list just reported.
	 * @details It is bound to a dynamic multicast delegate, which only accepts reflected functions, so the
	 *          UFUNCTION is load-bearing here: without it every card click raises an ensure and the panel stays shut.
	 */
	UFUNCTION()
	void HandleRelationshipCardSelected(FGuid SubjectId);
	void HandleRelationshipDetailBackClicked();

	/** Draws the detail panel for the selected person; hides it when nothing is selected. */
	void RefreshRelationshipDetail();

	/** Repaints every card so exactly the selected one reads as selected. */
	void UpdateRelationshipCardSelection();

	/**
	 * Builds the relationship rows into one column, at most Limit rows (0 means every row).
	 * The page fills its own column and the dashboard fills its preview from this same code, so
	 * a preview can never disagree with the page it summarises.
	 */
	void FillRelationshipRows(UVerticalBox* Target, int32 Limit);

	/** Header line for the page: honest counts, or why they are not known. */
	static FText GetRelationshipSummaryText(const FTerritoryRelationshipSummary& Summary);

	/** One row: a bold label plus a wrapped detail line, the shape both read-model pages use. */
	UWidget* BuildTwoLineRow(const FText& Label, const FText& Detail, const FLinearColor& Accent);

	/**
	 * One subject row: the same two lines with the portrait the registry authored in front.
	 *
	 * Falls back to the plain two-line row when no portrait is authored, so a subject nobody
	 * has a picture of draws text alone rather than an empty frame that looks broken.
	 */
	UWidget* BuildSubjectRow(const FText& Label, const FText& Detail,
		const TSoftObjectPtr<UTexture2D>& Portrait, const FLinearColor& Accent);

	/** Pixel size of the square portrait frame, so a column of rows stays aligned. */
	static constexpr float PortraitSize = 44.f;

	/**
	 * Optional Lore & Notes page. A note is a collectible the campaign has found that has
	 * something written on it, so the page has real content the moment a designer authors a
	 * description, and it reports no separate lore authority of its own.
	 */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UVerticalBox> LoreEntries;

	/** Optional summary line above the notes. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> LoreProgressText;

	/** Optional "nothing found yet" copy, hidden as soon as the page has rows. */
	UPROPERTY(meta=(BindWidgetOptional))
	TObjectPtr<UTextBlock> LorePlaceholderText;

	/** Fills LoreEntries with the readings the campaign has found. */
	void FillLoreList();

	/** Header line for the notes: how many readings the campaign holds, or why nothing is known. */
	static FText GetLoreSummaryText(const FTerritoryCollectibleProgress& Progress, int32 ReadingCount);

	static UTerritoryAchievementSubsystem* GetAchievementSubsystem(const UObject* WorldContextObject);

	/** Builds the session-log lines from the same ledger the History page reads. */
	void RefreshLogs();

	/** Builds log lines into one column; Limit rows (0 = all), newest first when asked. */
	void RefreshLogRows(UVerticalBox* Target, int32 Limit, bool bNewestFirst);

	/** Builds the aggregate rows from ledger counters; a missing number is explained, not faked. */
	void RefreshStatistics();

	/** Builds statistic rows into one column, optionally with the page's title row. */
	void RefreshStatisticRows(UVerticalBox* Target, UTextBlock* EmptyText, bool bIncludeTitle, int32 Limit);

	/** One labelled row in the Statistics page. */
	UWidget* BuildStatisticRow(const FText& Label, const FText& Value);

	/**
	 * One memory timeline row, or null when no entry class is authored (the caller then falls
	 * back to a plain row rather than dropping the memory).
	 */
	/**
	 * Apply the reading order of the fact sheet: the name is the headline, the role and the
	 * story line are secondary, and the aside captions are labels rather than prose.
	 */
	void StyleRelationshipDetail();

	/** Pin the relationship page into its switcher slot so its header cannot draw over the tabs. */
	void StyleRelationshipsPage();

	/** Latches the narrow-screen arrangement so the refresh does not reparent every tick. */
	bool bAsideStackedNarrow = false;

	UWidget* BuildRelationshipMemoryEntry(const struct FTerritoryRelationshipMemoryView& Memory,
		bool bIsLatest, bool bIsLast);

	/** One consequence line, or null when no row class is authored. */
	UWidget* BuildRelationshipConsequenceRow(const FText& Line, bool bConfigured);
	void HandleDrawerButtonClicked(ETerritoryDossierDrawer Drawer);
	void HandleFilterChipClicked(ETerritoryDossierCategory Category);
	void HandleHistoryTabClicked();
	void HandleCollectiblesTabClicked();
	void HandleRelationshipsTabClicked();
	void HandleLogsTabClicked();
	void HandleStatisticsTabClicked();
	void HandleAchievementsTabClicked();
	void HandleLoreTabClicked();

	UFUNCTION()
	void HandleHistoryRowFocusRequested(FGameplayTag TerritoryTag);

	/** Switcher page index for a drawer. */
	static int32 GetSwitcherIndexForDrawer(ETerritoryDossierDrawer Drawer);
};
