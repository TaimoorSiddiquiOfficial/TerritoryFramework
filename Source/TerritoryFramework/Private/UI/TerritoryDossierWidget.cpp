#include "UI/TerritoryDossierWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/EditableTextBox.h"
#include "Styling/SlateTypes.h"
#include "InputCoreTypes.h"
#include "Components/TileView.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/VerticalBox.h"
#include "Components/Widget.h"
#include "Components/WidgetSwitcherSlot.h"
#include "Components/WrapBox.h"
#include "Components/WidgetSwitcher.h"
#include "Subsystems/TerritoryAchievementSubsystem.h"
#include "Subsystems/TerritoryCollectibleSubsystem.h"
#include "Subsystems/TerritoryEvidenceLedgerSubsystem.h"
#include "Subsystems/TerritoryRelationshipSubsystem.h"
#include "UI/TerritoryAchievementTileObject.h"
#include "UI/TerritoryAchievementTileWidget.h"
#include "UI/TerritoryCollectibleTileObject.h"
#include "UI/TerritoryCollectibleTileWidget.h"
#include "UI/TerritoryRelationshipCardWidget.h"
#include "UI/TerritoryRelationshipConsequenceRowWidget.h"
#include "UI/TerritoryRelationshipMemoryEntryWidget.h"
#include "UI/TerritoryRelationshipMeterWidget.h"
#include "UI/TerritoryRelationshipLibrary.h"
#include "UI/TerritoryRelationshipDetailWidget.h"
#include "UI/TerritoryUITheme.h"
#include "Engine/GameViewportClient.h"
#include "UI/TerritoryDossierEntryObject.h"
#include "UI/TerritoryDossierStatistics.h"
#include "UI/TerritoryDossierRowWidget.h"
#include "Widgets/NarrativeCommonButtonBase.h"
#include "Engine/World.h"

#define LOCTEXT_NAMESPACE "TerritoryDossierWidget"

namespace
{
	/** Resolves a tag the ledger is expected to have registered; a missing tag is not fatal here. */
	FGameplayTag DossierRequestTag(const TCHAR* TagName)
	{
		return FGameplayTag::RequestGameplayTag(FName(TagName), /*ErrorIfNotFound=*/false);
	}

	/**
	 * Short player-readable label for a tag: the tag's own leaf, e.g.
	 * Territory.HavenReach.MarketSquare.Blacksmith -> Blacksmith.
	 *
	 * The Dossier is a client-side read model and has no world of its own, so it cannot ask the
	 * Territory actor for the authored display name; the leaf segment is the authored short name
	 * and is documented as the fallback rather than a fabricated string.
	 */
	FString DossierTagLeaf(const FGameplayTag& Tag)
	{
		if (!Tag.IsValid())
		{
			return FString();
		}
		const FString FullName = Tag.GetTagName().ToString();
		int32 SeparatorIndex = INDEX_NONE;
		if (FullName.FindLastChar(TEXT('.'), SeparatorIndex))
		{
			return FullName.RightChop(SeparatorIndex + 1);
		}
		return FullName;
	}

	/** Ledger for this widget's world, or null when the world has no evidence authority yet. */
	const UTerritoryEvidenceLedgerSubsystem* ResolveDossierLedger(const UObject* WorldContextObject)
	{
		if (!WorldContextObject)
		{
			return nullptr;
		}
		const UWorld* World = WorldContextObject->GetWorld();
		return World ? World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>() : nullptr;
	}
}

void UTerritoryDossierWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	BuildNativeLayout();
	RefreshDossier();
}

void UTerritoryDossierWidget::NativeConstruct()
{
	Super::NativeConstruct();
	BindAuthorityDelegates();
	BuildNativeLayout();
	ApplyTypeScale();
	RefreshDossier();
	// The dashboard seats three columns; the first pass after construct decides whether this
	// widget is wide enough for them, and NativeTick re-checks whenever that answer changes.
	LastDashboardWidth = -1.f;
	UpdateDashboardResponsiveness();

	// The search box filters as the player types; no commit step, because a directory that waits
	// for Enter looks broken in a menu that answers every other key immediately.
	if (RelationshipsSearchBox)
	{
		RelationshipsSearchBox->OnTextChanged.AddUniqueDynamic(
			this, &UTerritoryDossierWidget::HandleRelationshipSearchTextChanged);
		RelationshipsSearchBox->SetHintText(LOCTEXT("RelationshipSearchHint", "Search NPCs..."));


	}

	if (RelationshipsHintText)
	{
		RelationshipsHintText->SetText(LOCTEXT("RelationshipHintBar", "F  Search      R  Filter      Esc  Close"));
	}

	// F and R are answered by the page itself, so any focused child button can hand them up here.
	SetIsFocusable(true);
	if (DossierReveal)
	{
		PlayAnimation(DossierReveal);
	}
}

void UTerritoryDossierWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	UpdateDashboardResponsiveness();
}

void UTerritoryDossierWidget::UpdateDashboardResponsiveness()
{
	// GetCachedGeometry is empty before the first paint, so a zero width means "not measured
	// yet" rather than "very narrow": collapsing on it would flash the pages' previews away
	// and back on every open. The width is read in screen pixels, not local units: a small
	// window still reports the design's local size after DPI scaling, and the previews have to
	// answer to the space the player actually sees.
	// The screen width decides, and it has to come from the viewport rather than from this
	// widget: inside a CommonUI stack the dossier is measured from its content, so hiding the
	// previews shrank the very width that hid them and the layout latched in the compact state.
	// The viewport is what the player sees and it does not depend on this decision. The painted
	// width still counts, because a widget that has been given real space (a full-screen stack)
	// may be wider than the window is tall — taking the larger of the two keeps the answer
	// monotonic: hiding never makes the input bigger, so the decision cannot flip back.
	FVector2D ViewportSize;
	float ViewportWidth = 0.f;
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(ViewportSize);
		ViewportWidth = ViewportSize.X;
	}
	const float PanelWidth = GetCachedGeometry().GetAbsoluteSize().X;
	const float PixelWidth = FMath::Max(ViewportWidth, PanelWidth);
	if (PixelWidth <= 0.f || FMath::IsNearlyEqual(PixelWidth, LastDashboardWidth, 1.f))
	{
		return;
	}
	LastDashboardWidth = PixelWidth;

	const bool bSeatsPreviews = PixelWidth >= DashboardPreviewMinimumWidth;
	const ESlateVisibility PreviewVisibility = bSeatsPreviews ? ESlateVisibility::Visible : ESlateVisibility::Collapsed;
	if (RightColumn)
	{
		RightColumn->SetVisibility(PreviewVisibility);
	}
	if (DashboardBottomRow)
	{
		DashboardBottomRow->SetVisibility(PreviewVisibility);
	}
	// The sidebar gives up width before the timeline does: its labels wrap either way, while a
	// timeline that loses its width stops being scannable. Three tiers rather than two, because
	// a 780 px window is neither a wide dashboard nor a phone.
	float SidebarWidthForWidth = NarrowSidebarWidth;
	if (bSeatsPreviews)
	{
		SidebarWidthForWidth = SidebarWidth;
	}
	else if (PixelWidth >= MediumSidebarMinimumWidth)
	{
		SidebarWidthForWidth = MediumSidebarWidth;
	}
	else if (PixelWidth >= DashboardPreviewMinimumWidth * 0.6f)
	{
		SidebarWidthForWidth = CompactSidebarWidth;
	}
	if (SidebarSize)
	{
		SidebarSize->SetWidthOverride(SidebarWidthForWidth);
	}

	UE_LOG(LogTerritory, Display,
		TEXT("[Dossier] screen width %.0f px (panel %.0f): previews %s, sidebar %.0f."),
		PixelWidth, GetCachedGeometry().GetAbsoluteSize().X, bSeatsPreviews ? TEXT("shown") : TEXT("hidden"),
		SidebarWidthForWidth);
}

void UTerritoryDossierWidget::ApplyTypeScale()
{
	// Every other Territory page writes its type through TerritoryUITheme, which owns the
	// configured interface font, the role weight and the player's text scale. The Dossier does
	// the same here rather than trusting whatever font the authored shell happens to carry, and
	// the generated rows copy these texts, so one pass styles the whole screen.
	const FLinearColor TitleColor(0.694f, 0.565f, 0.361f, 1.f);   // the screen's gold
	const FLinearColor PanelTitleColor(0.800f, 0.847f, 0.816f, 1.f);
	const FLinearColor BodyColor(0.784f, 0.835f, 0.800f, 1.f);
	const FLinearColor MutedColor(0.608f, 0.663f, 0.635f, 1.f);

	auto Style = [](UTextBlock* Text, int32 Size, const FLinearColor& Color, ETerritoryTextRole Role)
	{
		if (Text)
		{
			TerritoryUITheme::ApplyText(Text, Size, Color, Role);
		}
	};

	Style(TitleText, TerritoryTypography::ScreenTitle, TitleColor, ETerritoryTextRole::Title);
	Style(StatusText, TerritoryTypography::Metadata, MutedColor, ETerritoryTextRole::Muted);

	// Panel headings the authored shell names, so a designer can restyle them without C++.
	static const FName PanelTitleNames[] = {
		FName(TEXT("CollectiblesPanelTitle")),
		FName(TEXT("RelationshipsPanelTitle")),
		FName(TEXT("LogsPanelTitle")),
		FName(TEXT("StatisticsPanelTitle")),
		FName(TEXT("AchievementsPanelTitle"))
	};
	if (WidgetTree)
	{
		for (const FName& Name : PanelTitleNames)
		{
			Style(Cast<UTextBlock>(WidgetTree->FindWidget(Name)), TerritoryTypography::CardTitle,
				PanelTitleColor, ETerritoryTextRole::Heading);
		}
	}

	// Progress lines, empty states and placeholders are supporting copy: body size at metadata
	// weight, never the headline size they would get from a plain import.
	UTextBlock* ProgressTexts[] = {
		CollectiblesProgressText, RelationshipsProgressText, LogsEmptyText, StatisticsEmptyText,
		AchievementsProgressText, LoreProgressText, CollectiblesPreviewProgressText,
		RelationshipsPreviewProgressText, AchievementsPreviewProgressText
	};
	for (UTextBlock* Text : ProgressTexts)
	{
		Style(Text, TerritoryTypography::Metadata, MutedColor, ETerritoryTextRole::Muted);
	}

	// The timeline's empty state speaks to the player, so it keeps body weight and colour.
	Style(HistoryEmptyText, TerritoryTypography::Body, BodyColor, ETerritoryTextRole::Body);
	Style(RelationshipsPlaceholderText, TerritoryTypography::Body, BodyColor, ETerritoryTextRole::Body);
	Style(LorePlaceholderText, TerritoryTypography::Body, BodyColor, ETerritoryTextRole::Body);
}

void UTerritoryDossierWidget::NativeDestruct()
{
	UnbindAuthorityDelegates();

	for (const TObjectPtr<UNarrativeCommonButtonBase>& Button : BoundTabButtons)
	{
		if (Button)
		{
			Button->OnClicked().RemoveAll(this);
		}
	}
	BoundTabButtons.Reset();
	for (const TObjectPtr<UNarrativeCommonButtonBase>& Chip : BoundFilterChips)
	{
		if (Chip)
		{
			Chip->OnClicked().RemoveAll(this);
		}
	}
	BoundFilterChips.Reset();
	for (const TObjectPtr<UNarrativeCommonButtonBase>& Action : BoundActionButtons)
	{
		if (Action)
		{
			Action->OnClicked().RemoveAll(this);
		}
	}
	BoundActionButtons.Reset();
	HistoryListEntries.Reset();
	CollectibleTileEntries.Reset();
	AchievementTileEntries.Reset();
	Super::NativeDestruct();
}

void UTerritoryDossierWidget::BuildNativeLayout()
{
	// The dashboard row is authored with the timeline holding the width it asks for, which left
	// the preview column nothing to paint: at run time both sides fill, so the row splits its
	// width instead of letting one side win. The rule that collapses the column on a small
	// window still owns the cheap state, and the timeline's rows wrap rather than overdraw.
	if (RightColumn)
	{
		if (UHorizontalBoxSlot* RightSlot = Cast<UHorizontalBoxSlot>(RightColumn->Slot))
		{
			RightSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			RightSlot->SetHorizontalAlignment(HAlign_Fill);
		}
	}

	BindTabButton(Btn_HistoryTab, ETerritoryDossierDrawer::History);
	BindTabButton(Btn_CollectiblesTab, ETerritoryDossierDrawer::Collectibles);
	BindTabButton(Btn_RelationshipsTab, ETerritoryDossierDrawer::Relationships);
	BindTabButton(Btn_LogsTab, ETerritoryDossierDrawer::Logs);
	BindTabButton(Btn_StatisticsTab, ETerritoryDossierDrawer::Statistics);
	BindTabButton(Btn_AchievementsTab, ETerritoryDossierDrawer::Achievements);
	BindTabButton(Btn_LoreTab, ETerritoryDossierDrawer::Lore);

	BindFilterChip(Btn_FilterAll, ETerritoryDossierCategory::All);
	BindFilterChip(Btn_FilterControl, ETerritoryDossierCategory::Control);
	BindFilterChip(Btn_FilterConflict, ETerritoryDossierCategory::Conflict);
	BindFilterChip(Btn_FilterStealth, ETerritoryDossierCategory::Stealth);
	BindFilterChip(Btn_FilterDiplomacy, ETerritoryDossierCategory::Diplomacy);
	BindFilterChip(Btn_FilterTales, ETerritoryDossierCategory::Tales);

	// The dashboard's own affordances. Each one is a real action on this screen: the two "view
	// all" buttons switch the drawer, and load-more extends the list rather than pretending a
	// capped list is the whole ledger.
	BindRelationshipFilterButton(Btn_RelFilterAll, ETerritoryRelationshipFilter::All);
	BindRelationshipFilterButton(Btn_RelFilterAllies, ETerritoryRelationshipFilter::Allies);
	BindRelationshipFilterButton(Btn_RelFilterRivals, ETerritoryRelationshipFilter::Rivals);
	BindRelationshipFilterButton(Btn_RelFilterTrusted, ETerritoryRelationshipFilter::Trusted);
	if (Btn_RelDetailBack)
	{
		Btn_RelDetailBack->SetButtonText(LOCTEXT("RelationshipDetailBack", "Back to the directory"));
		Btn_RelDetailBack->OnClicked().AddUObject(this, &UTerritoryDossierWidget::HandleRelationshipDetailBackClicked);
		BoundActionButtons.Add(Btn_RelDetailBack);
	}
	BindActionButton(Btn_RelationshipsViewAll, LOCTEXT("DossierViewAllRelationships", "View all"),
		&UTerritoryDossierWidget::HandleRelationshipsTabClicked);
	BindActionButton(Btn_AchievementsViewAll, LOCTEXT("DossierViewAllAchievements", "View all achievements"),
		&UTerritoryDossierWidget::HandleAchievementsTabClicked);
	BindActionButton(Btn_LoadMore, LOCTEXT("DossierLoadMore", "Load more"),
		&UTerritoryDossierWidget::HandleLoadMoreClicked);

	// UListViewBase keeps EntryWidgetClass protected and only exposes GetEntryWidgetClass() to the
	// editor, so the entry widget is authored on the list itself. The shell cannot complete that
	// wiring at runtime; a list without an entry class simply renders no rows, and the hand-built
	// HistoryEntries column stays available as the fallback the designer can lean on.
	if (HistoryList && !RecordRowWidgetClass)
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[Dossier] %s exposes a history ListView but no row widget class, so a designer ")
			TEXT("cannot know which entry WBP the list must use."),
			*GetNameSafe(this));
	}

	RefreshFilterChips();
	WriteHeaderText();
}

void UTerritoryDossierWidget::BindTabButton(UNarrativeCommonButtonBase* Button, ETerritoryDossierDrawer Drawer)
{
	if (!Button || BoundTabButtons.Contains(Button))
	{
		return;
	}

	// The project writes every territory button label in C++ (the authored WBP only carries the
	// placeholder), so each tab gets its localised drawer name here rather than in the asset.
	Button->SetButtonText(GetDossierDrawerNavText(Drawer));
	Button->SetToolTipText(GetDossierDrawerSubtitleText(Drawer));

	switch (Drawer)
	{
	case ETerritoryDossierDrawer::Collectibles:
		Button->OnClicked().AddUObject(this, &UTerritoryDossierWidget::HandleCollectiblesTabClicked);
		break;
	case ETerritoryDossierDrawer::Relationships:
		Button->OnClicked().AddUObject(this, &UTerritoryDossierWidget::HandleRelationshipsTabClicked);
		break;
	case ETerritoryDossierDrawer::Logs:
		Button->OnClicked().AddUObject(this, &UTerritoryDossierWidget::HandleLogsTabClicked);
		break;
	case ETerritoryDossierDrawer::Statistics:
		Button->OnClicked().AddUObject(this, &UTerritoryDossierWidget::HandleStatisticsTabClicked);
		break;
	case ETerritoryDossierDrawer::Achievements:
		Button->OnClicked().AddUObject(this, &UTerritoryDossierWidget::HandleAchievementsTabClicked);
		break;
	case ETerritoryDossierDrawer::Lore:
		Button->OnClicked().AddUObject(this, &UTerritoryDossierWidget::HandleLoreTabClicked);
		break;
	case ETerritoryDossierDrawer::History:
	default:
		Button->OnClicked().AddUObject(this, &UTerritoryDossierWidget::HandleHistoryTabClicked);
		break;
	}

	BoundTabButtons.Add(Button);
}

void UTerritoryDossierWidget::BindFilterChip(UNarrativeCommonButtonBase* Button, ETerritoryDossierCategory Category)
{
	if (!Button || BoundFilterChips.Contains(Button))
	{
		return;
	}

	// Same convention as the drawer tabs: the label is written here, so the authored chip only has
	// to exist with the right name and the localisation stays in one file.
	Button->SetButtonText(GetDossierCategoryText(Category));
	Button->OnClicked().AddUObject(this, &UTerritoryDossierWidget::HandleFilterChipClicked, Category);
	BoundFilterChips.Add(Button);
}

void UTerritoryDossierWidget::BindActionButton(UNarrativeCommonButtonBase* Button, const FText& Label,
	void (UTerritoryDossierWidget::*Handler)())
{
	if (!Button || BoundActionButtons.Contains(Button))
	{
		return;
	}

	// Same convention as the tabs and chips: the label is written here so the localisation of
	// this screen stays in the class that owns its behaviour.
	Button->SetButtonText(Label);
	Button->OnClicked().AddUObject(this, Handler);
	BoundActionButtons.Add(Button);
}

void UTerritoryDossierWidget::RefreshFilterChips()
{
	// The active chip is disabled rather than restyled: the shell reads every filter state from
	// one place, and a disabled chip is the one clear "already applied" signal available to any
	// CommonUI button style without this class reaching into a designer's brush.
	static constexpr ETerritoryDossierCategory ChipOrder[] =
	{
		ETerritoryDossierCategory::All,
		ETerritoryDossierCategory::Control,
		ETerritoryDossierCategory::Conflict,
		ETerritoryDossierCategory::Stealth,
		ETerritoryDossierCategory::Diplomacy,
		ETerritoryDossierCategory::Tales
	};

	for (int32 Index = 0; Index < BoundFilterChips.Num(); ++Index)
	{
		UNarrativeCommonButtonBase* Chip = BoundFilterChips[Index];
		if (!Chip)
		{
			continue;
		}

		const ETerritoryDossierCategory ChipCategory = ChipOrder[Index < UE_ARRAY_COUNT(ChipOrder) ? Index : 0];
		Chip->SetIsEnabled(ChipCategory != SelectedCategory);
	}
}

void UTerritoryDossierWidget::HandleFilterChipClicked(ETerritoryDossierCategory Category)
{
	// Switching the filter starts the list over at one page: keeping a grown limit across
	// filters would make the same filter show a different number of rows each time.
	HistoryRowLimit = HistoryPageSize;
	SetDossierCategory(Category);
}

void UTerritoryDossierWidget::HandleLoadMoreClicked()
{
	HistoryRowLimit += HistoryPageSize;
	RefreshDossier();
}

void UTerritoryDossierWidget::RefreshHistoryPaging(int32 MatchCount)
{
	if (LoadMoreRow)
	{
		// The row is only there when there is something more to show, so a finished list looks
		// finished instead of offering a button that would do nothing.
		LoadMoreRow->SetVisibility(MatchCount > HistoryRowLimit
			? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
	if (Btn_LoadMore && MatchCount > HistoryRowLimit)
	{
		Btn_LoadMore->SetButtonText(FText::Format(
			LOCTEXT("DossierLoadMoreCount", "Load more ({0} of {1} shown)"),
			FText::AsNumber(HistoryRowLimit),
			FText::AsNumber(MatchCount)));
	}
}

void UTerritoryDossierWidget::FillHistoryList(const TArray<FTerritoryDossierRecordView>& Records, int32 Limit)
{
	if (!HistoryList)
	{
		return;
	}

	HistoryListEntries.Reset();
	TArray<UObject*> Items;
	Items.Reserve(Limit > 0 ? FMath::Min(Limit, Records.Num()) : Records.Num());

	int32 Added = 0;
	for (const FTerritoryDossierRecordView& Record : Records)
	{
		if (Limit > 0 && Added >= Limit)
		{
			// The ledger keeps more than the list shows; Load More is what reveals the rest.
			break;
		}

		// Outer is this widget so the entries live exactly as long as the screen that shows them.
		UTerritoryDossierEntryObject* Entry = NewObject<UTerritoryDossierEntryObject>(this);
		Entry->SetDossierRecord(Record);
		HistoryListEntries.Add(Entry);
		Items.Add(Entry);
		++Added;
	}

	// SetListItems clears first, so a refresh never stacks a second copy of the history.
	HistoryList->SetListItems(Items);
}

void UTerritoryDossierWidget::FillCollectiblesGrid()
{
	FillCollectibleTiles(CollectiblesGrid, CollectiblesProgressText, 0);
}

void UTerritoryDossierWidget::FillCollectibleTiles(UTileView* Target, UTextBlock* ProgressTarget, int32 Limit)
{
	if (!Target && !ProgressTarget)
	{
		return;
	}

	const FTerritoryCollectibleProgress Progress = GetCollectibleProgressSnapshot(this);

	if (ProgressTarget)
	{
		ProgressTarget->SetText(GetCollectibleProgressText(Progress));
	}

	if (!Target)
	{
		return;
	}

	if (Target->GetEntryWidgetClass() == nullptr)
	{
		// A list with no entry class renders nothing at all, and C++ cannot set it
		// (UListViewBase::EntryWidgetClass is protected, and there is no setter), so name the
		// asset the designer is expected to assign instead of leaving a silently empty grid.
		UE_LOG(LogTerritory, Warning,
			TEXT("[Dossier] %s exposes collectibles TileView '%s' with no entry widget class. ")
			TEXT("Assign %s to it, or the grid renders nothing."),
			*GetNameSafe(this),
			*GetNameSafe(Target),
			CollectibleTileWidgetClass
				? *CollectibleTileWidgetClass->GetPathName()
				: TEXT("/Game/TerritoryFramework/UI/WBP_CollectibleTile"));
		return;
	}

	// The dashboard preview keeps its own strong reference: the page grid and the preview show
	// the same tiles but are separate item arrays, and clearing one must not strand the other.
	TArray<TObjectPtr<UTerritoryCollectibleTileObject>>& Entries =
		(Target == CollectiblesPreviewGrid) ? CollectiblePreviewTileEntries : CollectibleTileEntries;
	Entries.Reset();
	TArray<UObject*> Items;

	const UTerritoryCollectibleSubsystem* Collectibles = GetCollectibleSubsystem(this);
	const TArray<FTerritoryCollectibleView> Views = Collectibles
		? Collectibles->BuildCollectibleViews()
		: TArray<FTerritoryCollectibleView>();

	Items.Reserve(Limit > 0 ? FMath::Min(Limit, Views.Num()) : Views.Num());
	int32 Added = 0;
	for (const FTerritoryCollectibleView& View : Views)
	{
		if (Limit > 0 && Added >= Limit)
		{
			break;
		}

		// Same ownership rule as the history entries: the tile view holds them only while they
		// are in its item array, so the shell keeps the strong reference.
		UTerritoryCollectibleTileObject* Entry = NewObject<UTerritoryCollectibleTileObject>(this);
		Entry->SetCollectibleView(View);
		Entries.Add(Entry);
		Items.Add(Entry);
		++Added;
	}

	Target->SetListItems(Items);
}

FText UTerritoryDossierWidget::GetCollectibleProgressText(const FTerritoryCollectibleProgress& Progress)
{
	if (!Progress.bProgressKnown)
	{
		// The page says it does not know rather than claiming an empty collection.
		return LOCTEXT("DossierCollectiblesUnknown", "Collection progress is not known on this client.");
	}

	if (Progress.UnknownTagCount > 0)
	{
		return FText::Format(
			LOCTEXT("DossierCollectiblesWithUnknown", "Found {0} of {1}  |  {2} found item(s) no longer in the authored set"),
			FText::AsNumber(Progress.FoundCount),
			FText::AsNumber(Progress.TotalCount),
			FText::AsNumber(Progress.UnknownTagCount));
	}

	return FText::Format(
		LOCTEXT("DossierCollectiblesProgress", "Found {0} of {1}"),
		FText::AsNumber(Progress.FoundCount),
		FText::AsNumber(Progress.TotalCount));
}

FTerritoryCollectibleProgress UTerritoryDossierWidget::GetCollectibleProgressSnapshot(const UObject* WorldContextObject)
{
	const UTerritoryCollectibleSubsystem* Collectibles = GetCollectibleSubsystem(WorldContextObject);
	return Collectibles ? Collectibles->GetCollectibleProgress() : FTerritoryCollectibleProgress();
}

UTerritoryCollectibleSubsystem* UTerritoryDossierWidget::GetCollectibleSubsystem(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UTerritoryCollectibleSubsystem>() : nullptr;
}

void UTerritoryDossierWidget::FillAchievementsGrid()
{
	FillAchievementTiles(AchievementsGrid, AchievementsProgressText, 0);
}

void UTerritoryDossierWidget::FillAchievementTiles(UTileView* Target, UTextBlock* ProgressTarget, int32 Limit)
{
	if (!Target && !ProgressTarget)
	{
		return;
	}

	const FTerritoryAchievementSummary Summary = GetAchievementProgressSnapshot(this);

	if (ProgressTarget)
	{
		ProgressTarget->SetText(GetAchievementProgressText(Summary));
	}

	if (!Target)
	{
		return;
	}

	if (Target->GetEntryWidgetClass() == nullptr)
	{
		// Same contract as the collectibles grid: EntryWidgetClass is protected and has no
		// setter, and a list without one renders nothing, so name the asset to assign.
		UE_LOG(LogTerritory, Warning,
			TEXT("[Dossier] %s exposes achievements TileView '%s' with no entry widget class. ")
			TEXT("Assign %s to it, or the grid renders nothing."),
			*GetNameSafe(this),
			*GetNameSafe(Target),
			AchievementTileWidgetClass
				? *AchievementTileWidgetClass->GetPathName()
				: TEXT("/Game/TerritoryFramework/UI/WBP_AchievementTile"));
		return;
	}

	TArray<TObjectPtr<UTerritoryAchievementTileObject>>& Entries =
		(Target == AchievementsPreviewGrid) ? AchievementPreviewTileEntries : AchievementTileEntries;
	Entries.Reset();
	TArray<UObject*> Items;

	const UTerritoryAchievementSubsystem* Achievements = GetAchievementSubsystem(this);
	const TArray<FTerritoryAchievementView> Views = Achievements
		? Achievements->BuildAchievementViews()
		: TArray<FTerritoryAchievementView>();

	Items.Reserve(Limit > 0 ? FMath::Min(Limit, Views.Num()) : Views.Num());
	int32 Added = 0;
	for (const FTerritoryAchievementView& View : Views)
	{
		if (Limit > 0 && Added >= Limit)
		{
			break;
		}

		// Same ownership rule as the history and collectible entries: the tile view only
		// holds its items while they sit in its item array, so the shell keeps them alive.
		UTerritoryAchievementTileObject* Entry = NewObject<UTerritoryAchievementTileObject>(this);
		Entry->SetAchievementView(View);
		Entries.Add(Entry);
		Items.Add(Entry);
		++Added;
	}

	Target->SetListItems(Items);
}

FText UTerritoryDossierWidget::GetAchievementProgressText(const FTerritoryAchievementSummary& Summary)
{
	if (!Summary.bProgressKnown)
	{
		// Milestones the campaign holds are still counted (UnlockedCount), so the line says
		// what is missing instead of pretending the player earned nothing.
		return Summary.UnlockedCount > 0
			? FText::Format(LOCTEXT("DossierAchievementsUnscoped", "{0} milestone(s) earned  |  the authored set is not configured"),
				FText::AsNumber(Summary.UnlockedCount))
			: LOCTEXT("DossierAchievementsUnknown", "Milestone progress is not known on this client.");
	}

	if (Summary.UnknownTagCount > 0)
	{
		return FText::Format(
			LOCTEXT("DossierAchievementsWithUnknown", "Earned {0} of {1}  |  {2} earned milestone(s) are no longer in the authored set"),
			FText::AsNumber(Summary.UnlockedCount),
			FText::AsNumber(Summary.TotalCount),
			FText::AsNumber(Summary.UnknownTagCount));
	}

	return FText::Format(
		LOCTEXT("DossierAchievementsProgress", "Earned {0} of {1}"),
		FText::AsNumber(Summary.UnlockedCount),
		FText::AsNumber(Summary.TotalCount));
}

FTerritoryAchievementSummary UTerritoryDossierWidget::GetAchievementProgressSnapshot(const UObject* WorldContextObject)
{
	const UTerritoryAchievementSubsystem* Achievements = GetAchievementSubsystem(WorldContextObject);
	return Achievements ? Achievements->GetAchievementSummary() : FTerritoryAchievementSummary();
}

UTerritoryAchievementSubsystem* UTerritoryDossierWidget::GetAchievementSubsystem(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UTerritoryAchievementSubsystem>() : nullptr;
}

void UTerritoryDossierWidget::WriteHeaderText()
{
	if (TitleText)
	{
		TitleText->SetText(LOCTEXT("DossierTitle", "Dossier"));
	}

	if (!StatusText)
	{
		return;
	}

	const FTerritoryDossierLedgerState State = GetDossierLedgerState();
	if (!State.bLedgerReady)
	{
		// "Not known yet" is not the same claim as "nothing happened" (AGENTS.md §4.2).
		StatusText->SetText(LOCTEXT("DossierStatusSyncing", "History is still syncing with the server"));
		return;
	}

	StatusText->SetText(State.bHistoryTruncated
		? FText::Format(LOCTEXT("DossierStatusTrimmed",
			"{0} facts recorded  |  {1} kept  |  {2} trimmed"),
			FText::AsNumber(State.TotalRecordedCount),
			FText::AsNumber(State.RetainedCount),
			FText::AsNumber(State.EvictedCount))
		: FText::Format(LOCTEXT("DossierStatusCounts", "{0} facts recorded  |  {1} kept"),
			FText::AsNumber(State.TotalRecordedCount),
			FText::AsNumber(State.RetainedCount)));
}

FLinearColor UTerritoryDossierWidget::GetDossierCategoryAccentColor(ETerritoryDossierCategory Category)
{
	// Linear values, in step with the territory palette the journal and district rows use.
	switch (Category)
	{
	case ETerritoryDossierCategory::Control:
		return FLinearColor(0.588f, 0.391f, 0.061f);
	case ETerritoryDossierCategory::Conflict:
		return FLinearColor(0.549f, 0.086f, 0.070f);
	case ETerritoryDossierCategory::Stealth:
		return FLinearColor(0.247f, 0.131f, 0.420f);
	case ETerritoryDossierCategory::Diplomacy:
		return FLinearColor(0.090f, 0.251f, 0.502f);
	case ETerritoryDossierCategory::Tales:
		return FLinearColor(0.130f, 0.400f, 0.200f);
	case ETerritoryDossierCategory::All:
	default:
		return FLinearColor(0.451f, 0.478f, 0.502f);
	}
}

void UTerritoryDossierWidget::HandleHistoryTabClicked()
{
	HandleDrawerButtonClicked(ETerritoryDossierDrawer::History);
}

void UTerritoryDossierWidget::HandleCollectiblesTabClicked()
{
	HandleDrawerButtonClicked(ETerritoryDossierDrawer::Collectibles);
}

void UTerritoryDossierWidget::HandleRelationshipsTabClicked()
{
	HandleDrawerButtonClicked(ETerritoryDossierDrawer::Relationships);
}

void UTerritoryDossierWidget::HandleLogsTabClicked()
{
	HandleDrawerButtonClicked(ETerritoryDossierDrawer::Logs);
}

void UTerritoryDossierWidget::HandleStatisticsTabClicked()
{
	HandleDrawerButtonClicked(ETerritoryDossierDrawer::Statistics);
}

void UTerritoryDossierWidget::HandleAchievementsTabClicked()
{
	HandleDrawerButtonClicked(ETerritoryDossierDrawer::Achievements);
}

void UTerritoryDossierWidget::HandleLoreTabClicked()
{
	HandleDrawerButtonClicked(ETerritoryDossierDrawer::Lore);
}

void UTerritoryDossierWidget::HandleDrawerButtonClicked(ETerritoryDossierDrawer Drawer)
{
	SetDossierDrawer(Drawer);
}

int32 UTerritoryDossierWidget::GetSwitcherIndexForDrawer(ETerritoryDossierDrawer Drawer)
{
	return static_cast<int32>(Drawer);
}

void UTerritoryDossierWidget::SetDossierDrawer(ETerritoryDossierDrawer InDrawer)
{
	SelectedDrawer = InDrawer;
	if (DossierSwitcher)
	{
		DossierSwitcher->SetActiveWidgetIndex(GetSwitcherIndexForDrawer(InDrawer));
	}

	// Only the page being opened is rebuilt; the Data pages are cheap, the row pages are not.
	switch (InDrawer)
	{
	case ETerritoryDossierDrawer::Collectibles:
		FillCollectiblesGrid();
		break;
	case ETerritoryDossierDrawer::Achievements:
		FillAchievementsGrid();
		break;
	case ETerritoryDossierDrawer::Relationships:
		FillRelationshipsList();
		break;
	case ETerritoryDossierDrawer::Lore:
		FillLoreList();
		break;
	case ETerritoryDossierDrawer::Logs:
		RefreshLogs();
		break;
	case ETerritoryDossierDrawer::Statistics:
		RefreshStatistics();
		break;
	case ETerritoryDossierDrawer::History:
	default:
		RefreshDossier();
		break;
	}
}

void UTerritoryDossierWidget::SetDossierCategory(ETerritoryDossierCategory InCategory)
{
	SelectedCategory = InCategory;

	// The chips are the visible half of the filter: without this the list would look arbitrarily
	// short with no indication of which category is in force.
	RefreshFilterChips();
	RefreshDossier();
}

FText UTerritoryDossierWidget::GetDossierDrawerText(ETerritoryDossierDrawer Drawer)
{
	switch (Drawer)
	{
	case ETerritoryDossierDrawer::Collectibles:
		return LOCTEXT("DossierDrawerCollectibles", "Collectibles");
	case ETerritoryDossierDrawer::Relationships:
		return LOCTEXT("DossierDrawerRelationships", "NPC Relationships");
	case ETerritoryDossierDrawer::Logs:
		return LOCTEXT("DossierDrawerLogs", "Game Logs");
	case ETerritoryDossierDrawer::Statistics:
		return LOCTEXT("DossierDrawerStatistics", "Statistics");
	case ETerritoryDossierDrawer::Achievements:
		return LOCTEXT("DossierDrawerAchievements", "Achievements");
	case ETerritoryDossierDrawer::Lore:
		return LOCTEXT("DossierDrawerLore", "Lore & Notes");
	case ETerritoryDossierDrawer::History:
	default:
		return LOCTEXT("DossierDrawerHistory", "Game History");
	}
}

FText UTerritoryDossierWidget::GetDossierDrawerNavText(ETerritoryDossierDrawer Drawer)
{
	// One line only. The nav buttons are ordinary tab buttons whose art fixes their height, so a
	// two-line label overlapped the frame below it; the page's promise is carried by the tooltip
	// instead, where it still comes from this file and still survives a button-art swap.
	return GetDossierDrawerText(Drawer);
}

FText UTerritoryDossierWidget::GetDossierDrawerSubtitleText(ETerritoryDossierDrawer Drawer)
{
	// The reference layout labels each navigation entry with a title and a one-line promise of
	// what the page holds. Both lines are written here, in the same place as every other label
	// this screen owns, so a designer who swaps the button art still gets the copy.
	FText Subtitle;
	switch (Drawer)
	{
	case ETerritoryDossierDrawer::Collectibles:
		Subtitle = LOCTEXT("DossierNavCollectiblesSub", "Found items");
		break;
	case ETerritoryDossierDrawer::Relationships:
		Subtitle = LOCTEXT("DossierNavRelationshipsSub", "Allies & factions");
		break;
	case ETerritoryDossierDrawer::Logs:
		Subtitle = LOCTEXT("DossierNavLogsSub", "System & world logs");
		break;
	case ETerritoryDossierDrawer::Statistics:
		Subtitle = LOCTEXT("DossierNavStatisticsSub", "Your progress");
		break;
	case ETerritoryDossierDrawer::Achievements:
		Subtitle = LOCTEXT("DossierNavAchievementsSub", "Milestones");
		break;
	case ETerritoryDossierDrawer::Lore:
		Subtitle = LOCTEXT("DossierNavLoreSub", "Readings & notes");
		break;
	case ETerritoryDossierDrawer::History:
	default:
		Subtitle = LOCTEXT("DossierNavHistorySub", "Events & actions");
		break;
	}

	return Subtitle;
}

FText UTerritoryDossierWidget::GetDossierPlaceholderText(ETerritoryDossierDrawer Drawer)
{
	switch (Drawer)
	{
	case ETerritoryDossierDrawer::Collectibles:
		return LOCTEXT("DossierCollectiblesPlaceholder",
			"Collectibles are not tracked yet. This page stays empty rather than listing items the campaign never recorded.");
	case ETerritoryDossierDrawer::Relationships:
		return LOCTEXT("DossierRelationshipsPlaceholder",
			"Per-character standing is not tracked yet. Until a relationship authority exists, this page shows nothing.");
	case ETerritoryDossierDrawer::Achievements:
		return LOCTEXT("DossierAchievementsPlaceholder",
			"Achievements are not tracked yet. They must be awarded by gameplay, never by this screen.");
	case ETerritoryDossierDrawer::Lore:
		return LOCTEXT("DossierLorePlaceholder",
			"Notes and lore readings are not tracked yet. When they are, they will be the player's own words and will never be written by the campaign.");
	case ETerritoryDossierDrawer::Logs:
		return LOCTEXT("DossierLogsPlaceholder",
			"Committed facts about this campaign appear here as a timeline.");
	case ETerritoryDossierDrawer::Statistics:
		return LOCTEXT("DossierStatisticsPlaceholder",
			"No statistic can be derived from the campaign ledger yet.");
	case ETerritoryDossierDrawer::History:
	default:
		return LOCTEXT("DossierHistoryPlaceholder",
			"Committed facts about this campaign appear here.");
	}
}

FTerritoryDossierLedgerState UTerritoryDossierWidget::GetDossierLedgerState() const
{
	FTerritoryDossierLedgerState State;
	const UTerritoryEvidenceLedgerSubsystem* Ledger = ResolveDossierLedger(this);
	if (!Ledger)
	{
		return State;
	}

	State.bLedgerReady = Ledger->IsEvidenceLedgerReady();
	if (!State.bLedgerReady)
	{
		// An unready replica has no rows to count, and reporting zeros would read as "nothing
		// happened" instead of "not known yet" (AGENTS.md §4.2).
		return State;
	}

	State.RetainedCount = Ledger->GetRetainedEvidenceCount();
	State.EvictedCount = Ledger->GetEvictedEvidenceCount();
	State.TotalRecordedCount = Ledger->GetTotalRecordedEvidenceCount();
	State.bHistoryTruncated = State.EvictedCount > 0;
	State.FilteredCount = GetHistoryRecords().Num();
	return State;
}

TArray<FTerritoryDossierRecordView> UTerritoryDossierWidget::GetHistoryRecords() const
{
	TArray<FTerritoryDossierRecordView> Views;

	const UTerritoryEvidenceLedgerSubsystem* Ledger = ResolveDossierLedger(this);
	if (!Ledger || !Ledger->IsEvidenceLedgerReady())
	{
		return Views;
	}

	const TArray<FTerritoryEvidenceRecord> Records = Ledger->GetEvidenceRecords();
	Views.Reserve(Records.Num());

	// The ledger keeps campaign order; the Dossier reads newest first.
	for (int32 Index = Records.Num() - 1; Index >= 0; --Index)
	{
		const FTerritoryEvidenceRecord& Record = Records[Index];
		const ETerritoryDossierCategory Category = ResolveDossierCategory(Record.EvidenceTag);
		if (!MatchesDossierFilter(SelectedCategory, Category))
		{
			continue;
		}

		FTerritoryDossierRecordView View;
		View.ContextId = Record.ContextId;
		View.EvidenceTag = Record.EvidenceTag;
		View.Category = Category;
		View.SubjectId = Record.SubjectId;
		View.InstigatorFaction = Record.InstigatorFaction;
		View.SourceTerritory = Record.SourceTerritory;
		View.Weight = Record.Weight;
		View.GameTimeSeconds = Record.GameTimeSeconds;
		Views.Add(View);
	}

	return Views;
}

void UTerritoryDossierWidget::RefreshDossier()
{
	// Each page refreshes on its own so a WBP that only authors one of them still works.
	const TArray<FTerritoryDossierRecordView> Records = GetHistoryRecords();

	if (HistoryList)
	{
		// The virtualised list wins when it exists: filling both would list every fact twice.
		// The VerticalBox below stays the fallback for a WBP that authors plain rows instead,
		// and preferring it starved the ListView whenever a WBP authored both - which is
		// exactly the shape the authored shell ships, so the history page rendered empty.
		FillHistoryList(Records, HistoryRowLimit);
	}

	else if (HistoryEntries)
	{
		HistoryEntries->ClearChildren();

		if (RecordRowWidgetClass)
		{
			APlayerController* OwningPlayer = GetOwningPlayer();
			for (const FTerritoryDossierRecordView& View : Records)
			{
				UTerritoryDossierRowWidget* Row = OwningPlayer
					? CreateWidget<UTerritoryDossierRowWidget>(OwningPlayer, RecordRowWidgetClass)
					: CreateWidget<UTerritoryDossierRowWidget>(this, RecordRowWidgetClass);
				if (!Row)
				{
					continue;
				}

				Row->OnTerritoryRequested.AddUniqueDynamic(this, &UTerritoryDossierWidget::HandleHistoryRowFocusRequested);
				Row->InitializeDossierRecord(View);
				HistoryEntries->AddChildToVerticalBox(Row);
			}
		}
	}

	if (HistoryEmptyText)
	{
		HistoryEmptyText->SetText(GetHistoryEmptyStateText());
		HistoryEmptyText->SetVisibility(Records.Num() > 0 ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}

	// The counters move as facts are recorded, so the header is rewritten with the rows.
	WriteHeaderText();
	// The timeline shows a page at a time, so the paging row learns how many facts matched.
	RefreshHistoryPaging(Records.Num());
	RefreshLogs();
	RefreshStatistics();
	FillCollectiblesGrid();
	FillAchievementsGrid();
	// The relationships page is both a directory of cards and, on an older shell, a flat list.
	// The modern page builds its own rows, so only a shell without one pays for the flat list:
	// building both and then hiding one was two passes over the same people.
	if (!RelationshipsDirectoryList && !RelationshipsDirectoryBox)
	{
		FillRelationshipsList();
	}
	RefreshRelationshipsPage();
	FillLoreList();
	RefreshDashboardPreviews();
}

void UTerritoryDossierWidget::RefreshDashboardPreviews()
{
	// The dashboard panels summarise the same authority the pages read, only shorter: four
	// collectibles, four remembered people, the newest four log lines, four counters and four
	// milestones. Nothing here is a second source of truth - each preview calls the same
	// filler the full page calls, with a limit. A WBP that authors no previews simply does
	// nothing here.
	FillCollectibleTiles(CollectiblesPreviewGrid, CollectiblesPreviewProgressText, DashboardPreviewTiles);
	FillAchievementTiles(AchievementsPreviewGrid, AchievementsPreviewProgressText, DashboardPreviewTiles);
	FillRelationshipRows(RelationshipsPreviewEntries, DashboardPreviewRows);
	RefreshLogRows(LogsPreviewEntries, DashboardPreviewRows, /*bNewestFirst=*/true);
	RefreshStatisticRows(StatisticsPreviewEntries, /*EmptyText=*/nullptr, /*bIncludeTitle=*/false, DashboardPreviewRows);

	if (RelationshipsPreviewProgressText)
	{
		RelationshipsPreviewProgressText->SetText(
			GetRelationshipSummaryText(UTerritoryRelationshipLibrary::GetSummary(this)));
	}
}

void UTerritoryDossierWidget::RefreshLogs()
{
	RefreshLogRows(LogsEntries, 0, false);
}

void UTerritoryDossierWidget::RefreshLogRows(UVerticalBox* Target, int32 Limit, bool bNewestFirst)
{
	if (!Target)
	{
		return;
	}

	Target->ClearChildren();

	// Only the page owns the empty-state copy; the dashboard panel is summarised by its header.
	const bool bIsPage = (Target == LogsEntries);

	const TArray<FTerritoryDossierRecordView> Records = GetHistoryRecords();
	if (Records.Num() == 0)
	{
		if (bIsPage && LogsEmptyText)
		{
			LogsEmptyText->SetText(GetHistoryEmptyStateText());
			LogsEmptyText->SetVisibility(ESlateVisibility::Visible);
		}
		return;
	}

	if (bIsPage && LogsEmptyText)
	{
		LogsEmptyText->SetVisibility(ESlateVisibility::Collapsed);
	}

	// The log lines are written from the same ledger rows the History page lists, so a player who
	// reads the log and a player who reads the history can never be told two different stories.
	// The dashboard asks for the newest few, which is why this can walk the window backwards.
	const int32 Step = bNewestFirst ? -1 : 1;
	int32 Index = bNewestFirst ? Records.Num() - 1 : 0;
	int32 Added = 0;
	for (; Index >= 0 && Index < Records.Num(); Index += Step)
	{
		if (Limit > 0 && Added >= Limit)
		{
			break;
		}

		const FTerritoryDossierRecordView& View = Records[Index];

		UTextBlock* Line = WidgetTree ? WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass()) : nullptr;
		if (!Line)
		{
			continue;
		}

		Line->SetText(FText::Format(
			LOCTEXT("DossierLogLineFmt", "[{0}] {1}: {2}"),
			FText::AsNumber(FMath::RoundToInt(View.GameTimeSeconds)),
			GetDossierCategoryText(View.Category),
			GetEvidenceHeadlineText(View)));
		if (const UTextBlock* Reference = LogsEmptyText ? LogsEmptyText.Get() : HistoryEmptyText.Get())
		{
			Line->SetFont(Reference->GetFont());
		}
		Target->AddChildToVerticalBox(Line);
		++Added;
	}
}

void UTerritoryDossierWidget::RefreshStatistics()
{
	RefreshStatisticRows(StatisticsEntries, StatisticsEmptyText, true, 0);
}

void UTerritoryDossierWidget::RefreshStatisticRows(UVerticalBox* Target, UTextBlock* EmptyText,
	bool bIncludeTitle, int32 Limit)
{
	if (!Target)
	{
		return;
	}

	Target->ClearChildren();

	const FTerritoryDossierLedgerState State = GetDossierLedgerState();
	if (!State.bLedgerReady)
	{
		// Showing zeros here would read as "nothing ever happened" instead of "not known yet".
		if (EmptyText)
		{
			EmptyText->SetText(GetDossierPlaceholderText(ETerritoryDossierDrawer::Statistics));
			EmptyText->SetVisibility(ESlateVisibility::Visible);
		}
		return;
	}

	if (EmptyText)
	{
		EmptyText->SetVisibility(ESlateVisibility::Collapsed);
	}

	int64 TotalWeight = 0;
	if (const UTerritoryEvidenceLedgerSubsystem* Ledger = ResolveDossierLedger(this))
	{
		for (const FTerritoryEvidenceRecord& Record : Ledger->GetEvidenceRecords())
		{
			TotalWeight += Record.Weight;
		}
	}

	// A page of bare numbers reads as debug output, so it gets a title the way the other pages do.
	// The dashboard preview is titled by its own panel header, so it asks for no title row.
	if (bIncludeTitle && WidgetTree)
	{
		if (UTextBlock* Title = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass()))
		{
			const UTextBlock* Reference = EmptyText ? EmptyText : HistoryEmptyText.Get();
			Title->SetText(LOCTEXT("DossierStatisticsTitle", "Campaign statistics"));
			if (Reference)
			{
				Title->SetFont(Reference->GetFont());
			}
			Title->SetColorAndOpacity(FSlateColor(FLinearColor(1.f, 1.f, 1.f, 1.f)));
			if (UVerticalBoxSlot* TitleSlot = Target->AddChildToVerticalBox(Title))
			{
				TitleSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 10.f));
			}
		}
	}

	// One place counts the rows that made it into the target, so the limit is honoured by every
	// caller without each of them re-checking it.
	int32 Added = 0;
	auto AddRow = [this, Target, Limit, &Added](const FText& Label, const FText& Value)
	{
		if (Limit > 0 && Added >= Limit)
		{
			return;
		}
		if (UWidget* Row = BuildStatisticRow(Label, Value))
		{
			Target->AddChildToVerticalBox(Row);
			++Added;
		}
	};

	AddRow(LOCTEXT("DossierStatRecorded", "Facts recorded"), FText::AsNumber(State.TotalRecordedCount));
	AddRow(LOCTEXT("DossierStatKept", "Facts kept in this window"), FText::AsNumber(State.RetainedCount));
	AddRow(LOCTEXT("DossierStatTrimmed", "Facts trimmed by the retention limit"), FText::AsNumber(State.EvictedCount));
	AddRow(LOCTEXT("DossierStatWeight", "Recorded weight"), FText::AsNumber(TotalWeight));

	// Named campaign numbers next: a player reads "Guards killed  12", not a tag path. The order
	// is stable, and a tag the library does not name yet still gets a line rather than vanishing.
	for (const FTerritoryCampaignStatistic& Statistic : UTerritoryDossierStatisticsLibrary::BuildCampaignStatistics(this))
	{
		if (Statistic.bKnown)
		{
			AddRow(Statistic.Label, Statistic.ValueText);
		}
	}

	// The two authored sets know their own progress; this page only prints what they answer.
	// The dashboard preview is short of space and skips them.
	if (bIncludeTitle)
	{
		AddRow(LOCTEXT("DossierStatCollectibles", "Collectibles"),
			UTerritoryDossierStatisticsLibrary::GetCollectibleProgressLine(this));
		AddRow(LOCTEXT("DossierStatAchievements", "Achievements"),
			UTerritoryDossierStatisticsLibrary::GetAchievementProgressLine(this));
	}
}

void UTerritoryDossierWidget::FillRelationshipsList()
{
	FillRelationshipRows(RelationshipsEntries, 0);
}

void UTerritoryDossierWidget::FillRelationshipRows(UVerticalBox* Target, int32 Limit)
{
	if (!Target)
	{
		// The page has no authored list, so the designer's placeholder text stays.
		return;
	}

	Target->ClearChildren();

	const TArray<FTerritoryRelationshipFactionView> Factions =
		UTerritoryRelationshipLibrary::BuildFactionRows(this);
	const TArray<FTerritoryRelationshipSubjectView> Subjects =
		UTerritoryRelationshipLibrary::BuildSubjectRows(this);

	int32 RowCount = 0;

	for (const FTerritoryRelationshipFactionView& Faction : Factions)
	{
		if (Limit > 0 && RowCount >= Limit)
		{
			break;
		}

		// The detail line reports only what a system owns. A missing subject faction is
		// not "Neutral": nothing has been chosen yet, and saying Neutral would be a claim.
		TArray<FString> Parts;
		if (Faction.bStateKnown)
		{
			Parts.Add(Faction.StateText.ToString());
		}
		else
		{
			Parts.Add(LOCTEXT("RelationshipNoSubjectFaction",
				"No campaign faction chosen yet, so no treaty state is reported.").ToString());
		}

		if (Faction.bReputationKnown)
		{
			Parts.Add(FText::Format(LOCTEXT("RelationshipReputation", "reputation {0}"),
				FText::AsNumber(Faction.Reputation)).ToString());
		}

		Parts.Add(FText::Format(LOCTEXT("RelationshipFactCount", "{0} recorded fact(s)"),
			FText::AsNumber(Faction.FactCount)).ToString());

		if (UWidget* Row = BuildTwoLineRow(Faction.FactionName,
			FText::FromString(FString::Join(Parts, TEXT("  |  "))),
			FLinearColor(0.902f, 0.824f, 0.478f, 1.f)))
		{
			Target->AddChildToVerticalBox(Row);
			++RowCount;
		}
	}

	for (const FTerritoryRelationshipSubjectView& Subject : Subjects)
	{
		if (Limit > 0 && RowCount >= Limit)
		{
			break;
		}

		// The row reports facts and recorded choices side by side: a person the campaign has
		// only ever made choices about still belongs here, and then the fact columns are
		// simply absent rather than printing a zero that looks like "nothing happened".
		TArray<FString> Parts;

		if (!Subject.LastFactText.IsEmpty())
		{
			Parts.Add(Subject.LastFactText.ToString());
			Parts.Add(FText::Format(LOCTEXT("RelationshipSubjectTime", "T+{0} s"),
				FText::AsNumber(FMath::RoundToInt(Subject.LastFactGameTimeSeconds))).ToString());
			Parts.Add(FText::Format(LOCTEXT("RelationshipSubjectFacts", "{0} recorded fact(s)"),
				FText::AsNumber(Subject.FactCount)).ToString());
		}

		if (Subject.bStandingKnown)
		{
			Parts.Add(FText::Format(LOCTEXT("RelationshipSubjectStanding", "standing {0} from {1} remembered choice(s)"),
				FText::AsNumber(Subject.Standing),
				FText::AsNumber(Subject.StandingChangeCount)).ToString());

			if (!Subject.LastStandingReason.IsEmpty())
			{
				Parts.Add(Subject.LastStandingReason.ToString());
			}
		}

		const FText Detail = FText::FromString(FString::Join(Parts, TEXT("  |  ")));

		if (UWidget* Row = BuildSubjectRow(Subject.SubjectName, Detail, Subject.Portrait,
			FLinearColor(0.729f, 0.792f, 0.757f, 1.f)))
		{
			Target->AddChildToVerticalBox(Row);
			++RowCount;
		}
	}

	// Only the page owns the header line and the placeholder copy; a dashboard preview is
	// summarised by its own panel header and must not overwrite the page's state.
	if (Target != RelationshipsEntries)
	{
		return;
	}

	if (RelationshipsProgressText)
	{
		RelationshipsProgressText->SetText(
			GetRelationshipSummaryText(UTerritoryRelationshipLibrary::GetSummary(this)));
	}

	// A page with rows must not also print "nothing is tracked yet".
	if (RelationshipsPlaceholderText)
	{
		RelationshipsPlaceholderText->SetVisibility(RowCount > 0
			? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
}

void UTerritoryDossierWidget::BindRelationshipFilterButton(UNarrativeCommonButtonBase* Button, ETerritoryRelationshipFilter Filter)
{
	if (!Button)
	{
		return;
	}

	const FText Label = Filter == ETerritoryRelationshipFilter::All
		? LOCTEXT("RelationshipFilterAll", "All")
		: Filter == ETerritoryRelationshipFilter::Allies
			? LOCTEXT("RelationshipFilterAllies", "Allies")
			: Filter == ETerritoryRelationshipFilter::Rivals
				? LOCTEXT("RelationshipFilterRivals", "Rivals")
				: LOCTEXT("RelationshipFilterTrusted", "Trusted");

	Button->SetButtonText(Label);

	// A weak lambda keeps the chip safe if the page outlives it, and the filter travels with the
	// binding instead of being read from a shared index later.
	Button->OnClicked().AddWeakLambda(this, [this, Filter]() { HandleRelationshipFilterClicked(Filter); });
}

TArray<FTerritoryRelationshipSubjectView> UTerritoryDossierWidget::FilterRelationshipRows(
	const TArray<FTerritoryRelationshipSubjectView>& Rows) const
{
	if (RelationshipsFilter == ETerritoryRelationshipFilter::All)
	{
		return Rows;
	}

	TArray<FTerritoryRelationshipSubjectView> Filtered;
	for (const FTerritoryRelationshipSubjectView& Row : Rows)
	{
		// The chips read the same derived band the cards print, so a filter can never disagree
		// with the pill on the card it just kept.
		const bool bAllied = Row.Band == ETerritoryRelationshipBand::Friendly
			|| Row.Band == ETerritoryRelationshipBand::Trusted
			|| Row.Band == ETerritoryRelationshipBand::Devoted;
		const bool bRival = Row.Band == ETerritoryRelationshipBand::Suspicious
			|| Row.Band == ETerritoryRelationshipBand::Hostile
			|| Row.Band == ETerritoryRelationshipBand::Nemesis;
		const bool bTrusted = Row.Band == ETerritoryRelationshipBand::Trusted
			|| Row.Band == ETerritoryRelationshipBand::Devoted;

		const bool bKeep =
			(RelationshipsFilter == ETerritoryRelationshipFilter::Allies && bAllied)
			|| (RelationshipsFilter == ETerritoryRelationshipFilter::Rivals && bRival)
			|| (RelationshipsFilter == ETerritoryRelationshipFilter::Trusted && bTrusted);

		if (bKeep)
		{
			Filtered.Add(Row);
		}
	}

	return Filtered;
}

void UTerritoryDossierWidget::StyleRelationshipsPage()
{
	// The relationships page is the tallest drawer page. While the switcher centred it, the
	// page's first line was drawn above its own slot - over the tab row - and the rows below it
	// overlapped. Pinning the slot to Fill makes the page start where the switcher starts, and
	// clipping keeps anything that still does not fit inside the page instead of on its
	// neighbours.
	UWidget* Page = DossierSwitcher
		? DossierSwitcher->GetWidgetAtIndex(GetSwitcherIndexForDrawer(ETerritoryDossierDrawer::Relationships))
		: nullptr;

	if (!Page)
	{
		return;
	}

	Page->SetClipping(EWidgetClipping::ClipToBounds);

	if (UWidgetSwitcherSlot* SwitcherSlot = Cast<UWidgetSwitcherSlot>(Page->Slot))
	{
		SwitcherSlot->SetHorizontalAlignment(HAlign_Fill);
		SwitcherSlot->SetVerticalAlignment(VAlign_Fill);
	}
}

void UTerritoryDossierWidget::RefreshRelationshipsPage()
{
	StyleRelationshipsPage();

	const TArray<FTerritoryRelationshipSubjectView> AllRows = UTerritoryRelationshipLibrary::BuildSubjectRows(this);
	const TArray<FTerritoryRelationshipSubjectView> ChipRows = FilterRelationshipRows(AllRows);
	const TArray<FTerritoryRelationshipSubjectView> Rows = FilterRelationshipRowsBySearch(ChipRows);

	if (RelationshipsDirectoryProgressText)
	{
		// The header carries the compact count the reference layout uses; the sentence that spells
		// out what the count means moves into the tooltip, so the number stays honest without
		// eating the width the directory needs.
		if (Rows.Num() == 0 && !RelationshipSearchText.IsEmpty())
		{
			RelationshipsDirectoryProgressText->SetText(FText::Format(
				LOCTEXT("RelationshipDirectoryNoSearchMatch", "No one matches \"{0}\""),
				FText::FromString(RelationshipSearchText)));
		}
		else
		{
			RelationshipsDirectoryProgressText->SetText(FText::Format(
				LOCTEXT("RelationshipDirectoryCount", "{0} / {1}"),
				FText::AsNumber(Rows.Num()), FText::AsNumber(AllRows.Num())));
		}

		RelationshipsDirectoryProgressText->SetToolTipText(FText::Format(
			LOCTEXT("RelationshipDirectoryShownTooltip", "{0} of {1} known person(s) shown"),
			FText::AsNumber(Rows.Num()), FText::AsNumber(AllRows.Num())));
	}

	// One card class serves both directory shapes: the wrap box creates the cards itself, the
	// virtualized list asks for them through the entry class it owns.
	TSubclassOf<UTerritoryRelationshipCardWidget> CardClass = RelationshipCardWidgetClass;
	if (!CardClass)
	{
		CardClass = LoadClass<UTerritoryRelationshipCardWidget>(nullptr,
			TEXT("/Game/TerritoryFramework/UI/WBP_RelationshipCard.WBP_RelationshipCard_C"));
	}

	if (RelationshipsDirectoryList && CardClass)
	{
		// The list recycles a handful of cards for any number of people; the page only hands it the
		// rows. This is what keeps a long directory off the one-widget-per-row path.
		RelationshipCardObjects.Reset();
		for (const FTerritoryRelationshipSubjectView& Row : Rows)
		{
			UTerritoryRelationshipCardObject* Item = NewObject<UTerritoryRelationshipCardObject>(this);
			Item->SetRelationshipView(Row);
			RelationshipCardObjects.Add(Item);
		}

		RelationshipsDirectoryList->SetListItems(RelationshipCardObjects);
		RelationshipsDirectoryList->SetVisibility(ESlateVisibility::Visible);

		if (RelationshipsDirectoryBox)
		{
			// Only one directory may draw: the wrap box steps aside once the list is populated.
			RelationshipsDirectoryBox->ClearChildren();
			RelationshipCards.Reset();
			RelationshipsDirectoryBox->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	else if (RelationshipsDirectoryBox)
	{
		RelationshipsDirectoryBox->ClearChildren();
		RelationshipCards.Reset();
		RelationshipsDirectoryBox->SetVisibility(ESlateVisibility::Visible);

		if (CardClass)
		{
			APlayerController* OwningPlayer = GetOwningPlayer();
			for (const FTerritoryRelationshipSubjectView& Row : Rows)
			{
				// Every other row on this screen is created for the owning player; when a menu is
				// previewed without one, the card is simply skipped rather than parented to nothing.
				UTerritoryRelationshipCardWidget* Card = OwningPlayer
					? CreateWidget<UTerritoryRelationshipCardWidget>(OwningPlayer, CardClass)
					: nullptr;
				if (!Card)
				{
					continue;
				}

				Card->InitializeRelationshipCard(Row);
				Card->OnRelationshipSelected.AddUniqueDynamic(this, &UTerritoryDossierWidget::HandleRelationshipCardSelected);
				RelationshipsDirectoryBox->AddChildToWrapBox(Card);
				RelationshipCards.Add(Card);
			}
		}
		else
		{
			UE_LOG(LogTerritory, Warning,
				TEXT("[Dossier] no relationship card class is set, so the directory cannot draw cards. ")
				TEXT("Set RelationshipCardWidgetClass on the dossier or author ")
				TEXT("/Game/TerritoryFramework/UI/WBP_RelationshipCard."));
		}
	}
	else
	{
		// An older shell has no card box; its flat list is still a directory.
		FillRelationshipRows(RelationshipsEntries, 0);
	}

	// Two directories would show the same people twice, but the flat list is also the fallback
	// when no card class is authored: it may only step aside once a card actually stands there.
	if (RelationshipsEntries)
	{
		RelationshipsEntries->SetVisibility((RelationshipCards.Num() + RelationshipCardObjects.Num()) > 0
			? ESlateVisibility::Collapsed
			: ESlateVisibility::Visible);
	}

	// The page opens on someone rather than on an empty panel, and a stale selection (a person
	// who no longer matches the chip) is replaced by the first row the chip shows.
	if (Rows.Num() > 0)
	{
		const bool bSelectionStillListed = Rows.ContainsByPredicate(
			[this](const FTerritoryRelationshipSubjectView& Row) { return Row.SubjectId == SelectedRelationshipSubject; });
		if (!bSelectionStillListed)
		{
			if (bRelationshipDetailDismissed)
			{
				// The player closed the panel on purpose, so an empty selection stays empty until
				// they choose somebody.
				SelectedRelationshipSubject.Invalidate();
			}
			else
			{
				SelectedRelationshipSubject = Rows[0].SubjectId;
			}
		}
	}
	else
	{
		SelectedRelationshipSubject.Invalidate();
	}

	RefreshRelationshipDetail();
}


void UTerritoryDossierWidget::StyleRelationshipDetail()
{
	// The typography lives here rather than in the authored widget: the sizes and the
	// hierarchy are the reading order of a fact sheet, and they need to stay identical
	// on every screen that shows the same data. BindWidgetOptional throughout, so a
	// slimmer authored skin simply skips a line.
	if (RelDetailNameText)
	{
		FSlateFontInfo NameFont = RelDetailNameText->GetFont();
		NameFont.Size = 28;
		RelDetailNameText->SetFont(NameFont);
		RelDetailNameText->SetColorAndOpacity(FSlateColor(FLinearColor(0.937f, 0.902f, 0.804f)));
	}

	if (RelDetailRoleText)
	{
		FSlateFontInfo RoleFont = RelDetailRoleText->GetFont();
		RoleFont.Size = 13;
		RelDetailRoleText->SetFont(RoleFont);
		RelDetailRoleText->SetColorAndOpacity(FSlateColor(FLinearColor(0.604f, 0.686f, 0.631f)));
	}

	if (RelDetailProfileText)
	{
		FSlateFontInfo ProfileFont = RelDetailProfileText->GetFont();
		ProfileFont.Size = 11;
		RelDetailProfileText->SetFont(ProfileFont);
		RelDetailProfileText->SetColorAndOpacity(FSlateColor(FLinearColor(0.486f, 0.545f, 0.518f)));
	}

	if (RelStatusPill)
	{
		RelStatusPill->SetPadding(FMargin(10.f, 3.f));
	}

	if (RelStatusText)
	{
		FSlateFontInfo StatusFont = RelStatusText->GetFont();
		StatusFont.Size = 13;
		RelStatusText->SetFont(StatusFont);
	}

	if (RelStatusIcon)
	{
		RelStatusIcon->SetDesiredSizeOverride(FVector2D(15.f, 15.f));
	}

	if (RelDetailStandingText)
	{
		FSlateFontInfo StandingFont = RelDetailStandingText->GetFont();
		StandingFont.Size = 12;
		RelDetailStandingText->SetFont(StandingFont);
		RelDetailStandingText->SetColorAndOpacity(FSlateColor(FLinearColor(0.596f, 0.663f, 0.612f)));
	}

	if (RelDetailFactionCaptionText)
	{
		FSlateFontInfo CaptionFont = RelDetailFactionCaptionText->GetFont();
		CaptionFont.Size = 9;
		RelDetailFactionCaptionText->SetFont(CaptionFont);
		RelDetailFactionCaptionText->SetColorAndOpacity(FSlateColor(FLinearColor(0.478f, 0.545f, 0.502f)));
		RelDetailFactionCaptionText->SetText(NSLOCTEXT("TerritoryRelationshipDetail", "FactionCaption", "FACTION ASSOCIATION"));
	}

	if (RelFactionIcon)
	{
		RelFactionIcon->SetDesiredSizeOverride(FVector2D(22.f, 22.f));
	}

	if (RelDetailFactionText)
	{
		FSlateFontInfo FactionFont = RelDetailFactionText->GetFont();
		FactionFont.Size = 13;
		RelDetailFactionText->SetFont(FactionFont);
		RelDetailFactionText->SetColorAndOpacity(FSlateColor(FLinearColor(0.863f, 0.769f, 0.565f)));
	}

	if (RelLastInteractionCaptionText)
	{
		FSlateFontInfo CaptionFont = RelLastInteractionCaptionText->GetFont();
		CaptionFont.Size = 9;
		RelLastInteractionCaptionText->SetFont(CaptionFont);
		RelLastInteractionCaptionText->SetColorAndOpacity(FSlateColor(FLinearColor(0.478f, 0.545f, 0.502f)));
		RelLastInteractionCaptionText->SetText(NSLOCTEXT("TerritoryRelationshipDetail", "LastInteractionCaption", "LAST INTERACTION"));
	}

	if (RelLastInteractionText)
	{
		FSlateFontInfo LastFont = RelLastInteractionText->GetFont();
		LastFont.Size = 12;
		RelLastInteractionText->SetFont(LastFont);
		RelLastInteractionText->SetColorAndOpacity(FSlateColor(FLinearColor(0.898f, 0.867f, 0.784f)));
	}

	if (RelLastInteractionTimeText)
	{
		FSlateFontInfo LastTimeFont = RelLastInteractionTimeText->GetFont();
		LastTimeFont.Size = 10;
		RelLastInteractionTimeText->SetFont(LastTimeFont);
		RelLastInteractionTimeText->SetColorAndOpacity(FSlateColor(FLinearColor(0.541f, 0.604f, 0.573f)));
	}

	if (RelDetailMemoriesHeaderText)
	{
		FSlateFontInfo HeaderFont = RelDetailMemoriesHeaderText->GetFont();
		HeaderFont.Size = 11;
		RelDetailMemoriesHeaderText->SetFont(HeaderFont);
		RelDetailMemoriesHeaderText->SetColorAndOpacity(FSlateColor(FLinearColor(0.863f, 0.769f, 0.565f)));
	}

	if (RelDetailConsequencesHeaderText)
	{
		FSlateFontInfo HeaderFont = RelDetailConsequencesHeaderText->GetFont();
		HeaderFont.Size = 11;
		RelDetailConsequencesHeaderText->SetFont(HeaderFont);
		RelDetailConsequencesHeaderText->SetColorAndOpacity(FSlateColor(FLinearColor(0.863f, 0.769f, 0.565f)));
	}

	if (RelDetailPortrait)
	{
		RelDetailPortrait->SetDesiredSizeOverride(FVector2D(140.f, 140.f));
	}

	// The aside is a column, not a third sentence: it keeps its own width and the name
	// takes the rest, so a long role line cannot push the faction block off the panel.
	// The name column takes the slack: without a fill weight a long role line pushes
	// the aside past the panel edge, which is how the two blocks used to overlap.
	if (RelDetailNameBox)
	{
		if (UHorizontalBoxSlot* NameSlot = Cast<UHorizontalBoxSlot>(RelDetailNameBox->Slot))
		{
			FSlateChildSize NameSize(ESlateSizeRule::Fill);
			NameSize.Value = 1.f;
			NameSlot->SetSize(NameSize);
			NameSlot->SetPadding(FMargin(14.f, 0.f, 0.f, 0.f));
		}
	}

	if (RelAsideBox)
	{
		if (UHorizontalBoxSlot* AsideSlot = Cast<UHorizontalBoxSlot>(RelAsideBox->Slot))
		{
			AsideSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			AsideSlot->SetPadding(FMargin(18.f, 0.f, 0.f, 0.f));
		}
	}

	if (RelDetailBodyRow)
	{
		if (RelMemoriesPanel)
		{
			if (UHorizontalBoxSlot* PanelSlot = Cast<UHorizontalBoxSlot>(RelMemoriesPanel->Slot))
			{
				FSlateChildSize MemoriesSize(ESlateSizeRule::Fill);
				MemoriesSize.Value = 0.55f;
				PanelSlot->SetSize(MemoriesSize);
				PanelSlot->SetPadding(FMargin(0.f, 0.f, 14.f, 0.f));
			}
		}

		if (RelConsequencesPanel)
		{
			if (UHorizontalBoxSlot* PanelSlot = Cast<UHorizontalBoxSlot>(RelConsequencesPanel->Slot))
			{
				FSlateChildSize ConsequencesSize(ESlateSizeRule::Fill);
				ConsequencesSize.Value = 0.45f;
				PanelSlot->SetSize(ConsequencesSize);
				PanelSlot->SetHorizontalAlignment(HAlign_Fill);
			}
		}
	}

	// A 720 px game panel cannot hold a third column, so below a threshold the aside
	// moves under the body instead of squeezing the name. The latch keeps the reparent a
	// one-time cost per width regime rather than a per-frame tree edit.
	if (RelationshipsDetailPanel && RelAsideBox && RelationshipsDetailStack && RelDetailHeaderRow)
	{
		const float PanelWidth = RelationshipsDetailPanel->GetCachedGeometry().GetLocalSize().X;
		if (PanelWidth > 1.f)
		{
			const bool bNarrow = PanelWidth < 1000.f;
			if (bNarrow != bAsideStackedNarrow)
			{
				RelAsideBox->RemoveFromParent();
				if (bNarrow)
				{
					RelationshipsDetailStack->AddChildToVerticalBox(RelAsideBox);
				}
				else
				{
					RelDetailHeaderRow->AddChildToHorizontalBox(RelAsideBox);
				}
				bAsideStackedNarrow = bNarrow;
			}
		}
	}

	// Two panels share this row, so both must wrap inside their half: an automatic slot grows
	// to fit the longest line and paints over the neighbour.
	if (RelationshipsBodyRow)
	{
		for (int32 ChildIndex = 0; ChildIndex < RelationshipsBodyRow->GetChildrenCount(); ++ChildIndex)
		{
			UWidget* Child = RelationshipsBodyRow->GetChildAt(ChildIndex);
			if (!Child) { continue; }
			if (UHorizontalBoxSlot* ChildSlot = Cast<UHorizontalBoxSlot>(Child->Slot))
			{
				FSlateChildSize ChildSize(ESlateSizeRule::Fill);
				ChildSize.Value = Child == RelationshipsDetailPanel ? 0.62f : 0.38f;
				ChildSlot->SetSize(ChildSize);
			}
		}
	}
	if (RelationshipsDetailStack)
	{
		if (UVerticalBoxSlot* StackSlot = Cast<UVerticalBoxSlot>(RelationshipsDetailStack->Slot))
		{
			StackSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
	}
	if (UWidget* DetailScroll = WidgetTree ? WidgetTree->FindWidget(TEXT("RelDetailScroll")) : nullptr)
	{
		if (UVerticalBoxSlot* ScrollSlot = Cast<UVerticalBoxSlot>(DetailScroll->Slot))
		{
			ScrollSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		}
	}
	// The authored skin is free to drop these lines: the widget-building code below wraps
	// every text block anyway, and a missing optional binding must never be dereferenced.
	if (RelDetailProfileText)
	{
		RelDetailProfileText->SetAutoWrapText(true);
	}
	if (RelDetailRoleText)
	{
		RelDetailRoleText->SetAutoWrapText(true);
	}

	// Everything inside the panel wraps and stays inside it: an automatic slot grows to the
	// longest line it is handed, so one unwrapped caption is enough to paint over the rows
	// around it.
	if (RelationshipsDetailPanel)
	{
		RelationshipsDetailPanel->SetClipping(EWidgetClipping::ClipToBounds);
	}
	if (WidgetTree)
	{
		WidgetTree->ForEachWidget([](UWidget* Widget)
		{
			if (UTextBlock* Text = Cast<UTextBlock>(Widget))
			{
				Text->SetAutoWrapText(true);
			}
		});
	}
	if (RelAsideInlineRow)
	{
		if (UVerticalBoxSlot* AsideSlot = Cast<UVerticalBoxSlot>(RelAsideInlineRow->Slot))
		{
			AsideSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
			AsideSlot->SetHorizontalAlignment(HAlign_Fill);
		}
		else if (RelDetailHeaderRow && RelAsideInlineRow->GetParent() == RelDetailHeaderRow)
		{
			RelAsideInlineRow->RemoveFromParent();
			if (RelationshipsDetailStack)
			{
				RelationshipsDetailStack->InsertChildAt(1, RelAsideInlineRow);
			}
		}
	}

	// The two halves of the screen stay on together: the directory on the left, the selected
	// person's page on the right. Clicking a row is meant to fill the right column, not to replace
	// the left one (the layout the user asked for), so only a genuinely narrow panel stacks them,
	// and then the page keeps the space while the list steps aside.
	RelationshipPanelWidth = RelationshipsDetailPanel
		&& RelationshipsDetailPanel->GetCachedGeometry().GetLocalSize().X > 0.f
		? RelationshipsDetailPanel->GetCachedGeometry().GetLocalSize().X
		: RelationshipPanelWidth;

	if (RelationshipsDetailPanel && RelationshipsDirectoryPanel)
	{
		const bool bReadingDetail = SelectedRelationshipSubject.IsValid() && !bRelationshipDetailDismissed;
		const bool bStacked = RelationshipPanelWidth > 0.f && RelationshipPanelWidth < 640.f;
		bNarrowRelationshipPanel = bStacked;

		RelationshipsDirectoryPanel->SetVisibility(bStacked && bReadingDetail
			? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
		RelationshipsDetailPanel->SetVisibility(bStacked && !bReadingDetail
			? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}

	if (RelStatusPill)
	{
		if (UVerticalBoxSlot* PillSlot = Cast<UVerticalBoxSlot>(RelStatusPill->Slot))
		{
			PillSlot->SetHorizontalAlignment(HAlign_Left);
			PillSlot->SetPadding(FMargin(0.f, 6.f, 0.f, 4.f));
		}
	}
}

UTerritoryRelationshipDetailWidget* UTerritoryDossierWidget::EnsureRelationshipDetailWidget()
{
	if (RelationshipDetailWidget)
	{
		return RelationshipDetailWidget;
	}

	if (!RelationshipsDetailStack)
	{
		return nullptr;
	}

	TSubclassOf<UTerritoryRelationshipDetailWidget> PageClass = RelationshipDetailWidgetClass;
	if (!PageClass)
	{
		PageClass = LoadClass<UTerritoryRelationshipDetailWidget>(
			nullptr, TEXT("/Game/TerritoryFramework/UI/WBP_RelationshipDetailPanel.WBP_RelationshipDetailPanel_C"));
	}

	if (!PageClass)
	{
		return nullptr;
	}

	RelationshipDetailWidget = CreateWidget<UTerritoryRelationshipDetailWidget>(this, PageClass);
	if (!RelationshipDetailWidget)
	{
		return nullptr;
	}

	RelationshipDetailWidget->OnBackRequested.AddUniqueDynamic(this, &UTerritoryDossierWidget::HandleRelationshipDetailWidgetBack);
	if (UVerticalBoxSlot* PageSlot = RelationshipsDetailStack->AddChildToVerticalBox(RelationshipDetailWidget))
	{
		PageSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		// The shell draws its own title row above this stack. A page that starts at y=0 prints the
		// person's name over that title, so the reading begins just below it.
		PageSlot->SetPadding(FMargin(0.f, 42.f, 0.f, 0.f));
	}

	// The page replaces the legacy flow entirely: every other child of the stack belongs to the
	// old detail nodes and would print its line twice next to the page.
	for (int32 ChildIndex = 0; ChildIndex < RelationshipsDetailStack->GetChildrenCount(); ++ChildIndex)
	{
		UWidget* Child = RelationshipsDetailStack->GetChildAt(ChildIndex);
		if (Child && Child != RelationshipDetailWidget)
		{
			Child->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	// The page replaces the legacy flow; leaving both visible would print every line twice.
	if (RelDetailScroll)
	{
		RelDetailScroll->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (RelAsideInlineRow)
	{
		RelAsideInlineRow->SetVisibility(ESlateVisibility::Collapsed);
	}

	return RelationshipDetailWidget;
}

void UTerritoryDossierWidget::HandleRelationshipDetailWidgetBack()
{
	HandleRelationshipDetailBackClicked();
}

void UTerritoryDossierWidget::RefreshRelationshipDetail()
{
	StyleRelationshipDetail();

	UpdateRelationshipCardSelection();

	const bool bHasSelection = SelectedRelationshipSubject.IsValid();

	if (RelationshipsDetailPanel)
	{
		RelationshipsDetailPanel->SetVisibility(bHasSelection ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	if (!bHasSelection)
	{
		if (RelationshipDetailWidget)
		{
			RelationshipDetailWidget->ShowRelationshipDetailPlaceholder();
		}
		return;
	}

	const TArray<FTerritoryRelationshipSubjectView> Rows = UTerritoryRelationshipLibrary::BuildSubjectRows(this);
	const FTerritoryRelationshipSubjectView* Found = Rows.FindByPredicate(
		[this](const FTerritoryRelationshipSubjectView& Row) { return Row.SubjectId == SelectedRelationshipSubject; });

	const TArray<FTerritoryRelationshipMemoryView> DetailMemories =
		UTerritoryRelationshipLibrary::BuildSubjectMemories(this, SelectedRelationshipSubject, 8);
	const TArray<FText> DetailConsequences = UTerritoryRelationshipLibrary::GetBandConsequences(
		this, Found ? Found->Band : ETerritoryRelationshipBand::Unrecorded);

	// The authored page carries the whole reading. The legacy nodes below keep working for
	// shells that have no page class wired, and collapse when the page is present.
	// One reading, one renderer. The authored page carries the whole detail; the legacy nodes
	// below exist only for shells authored without a page class. Exactly one of the two runs,
	// which is what the early return at the end of this block enforces.
	if (UTerritoryRelationshipDetailWidget* DetailPage = EnsureRelationshipDetailWidget())
	{
		DetailPage->SetRelationshipDetail(Found ? *Found : FTerritoryRelationshipSubjectView(), DetailMemories, DetailConsequences);
		DetailPage->ShowRelationshipDetail();

		// The legacy nodes stay in the tree for shells that carry no page class, but with the
		// page present they would draw a second, denser copy of the same reading underneath it:
		// two columns of the same text is exactly how a short panel ends up looking broken.
		if (RelationshipsDetailStack)
		{
			for (UWidget* Child : RelationshipsDetailStack->GetAllChildren())
			{
				if (Child && Child != DetailPage)
				{
					Child->SetVisibility(ESlateVisibility::Collapsed);
				}
			}
		}

		// The directory's summary line and its filter chips describe a list of people. While the
		// player is reading one of them they are noise on top of the reading, so they step aside.
		if (RelationshipsProgressText)
		{
			RelationshipsProgressText->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (RelationshipsChipRow)
		{
			RelationshipsChipRow->SetVisibility(ESlateVisibility::Collapsed);
		}
		if (StatusText)
		{
			// "0 facts recorded" is a fact about the ledger, not about the person being read.
			StatusText->SetVisibility(ESlateVisibility::Collapsed);
		}

		return;
	}

	// No page class wired: fall back to the legacy column, and put the directory header back.
	if (RelationshipsProgressText)
	{
		RelationshipsProgressText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (RelationshipsChipRow)
	{
		RelationshipsChipRow->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}
	if (StatusText)
	{
		StatusText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	if (RelDetailNameText)
	{
		RelDetailNameText->SetText(UTerritoryRelationshipLibrary::ResolveSubjectName(this, SelectedRelationshipSubject));
	}

	if (RelDetailRoleText)
	{
		const FText Role = Found ? Found->RoleText : FText::GetEmpty();
		RelDetailRoleText->SetText(Role);
		RelDetailRoleText->SetVisibility(Role.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}

	if (RelDetailProfileText)
	{
		// What the campaign knows about this person, in the player's words. The old line printed
		// internal asset names ("NPC_Hashir | dialogue DBP_Hahsir_C") - useful in an editor tool,
		// wrong on a page a player reads, so the profile bridge feeds the name and this line
		// carries the story instead.
		FText StoryLine;
		if (Found && Found->FactCount > 0)
		{
			StoryLine = FText::Format(
				LOCTEXT("RelationshipStoryLine", "You have crossed paths {0} time(s)  |  last recorded {1}"),
				FText::AsNumber(Found->FactCount),
				UTerritoryRelationshipLibrary::GetRelativeTimeText(this, Found->LastFactGameTimeSeconds));
		}

		RelDetailProfileText->SetText(StoryLine);
		RelDetailProfileText->SetVisibility(StoryLine.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}

	if (RelDetailBandText)
	{
		RelDetailBandText->SetText(Found && Found->bStandingKnown && !Found->BandText.IsEmpty()
			? Found->BandText
			: LOCTEXT("RelationshipBandUnknown", "No standing recorded yet"));
	}

	// The status reads as a pill: the band's colour, its icon and its word, because a page a
	// player scans should answer "how does this person feel about me?" in one glance.
	if (RelStatusPill || RelStatusIcon || RelStatusText)
	{
		const ETerritoryRelationshipBand Band = Found ? Found->Band : ETerritoryRelationshipBand::Unrecorded;
		const bool bBandKnown = Found && Found->bStandingKnown;
		const FLinearColor BandColor = UTerritoryRelationshipLibrary::GetBandColor(Band);

		if (RelStatusText)
		{
			RelStatusText->SetText(bBandKnown
				? UTerritoryRelationshipLibrary::GetBandDisplayText(Band)
				: LOCTEXT("RelationshipStatusUnknown", "Unknown"));
			RelStatusText->SetColorAndOpacity(FSlateColor(bBandKnown
				? BandColor
				: FLinearColor(0.541f, 0.565f, 0.549f, 1.f)));
		}

		if (RelStatusPill)
		{
			// A tinted plate, not a filled band: the pill sits beside the name and must not shout
			// louder than the portrait next to it.
			RelStatusPill->SetBrushColor(FLinearColor(BandColor.R, BandColor.G, BandColor.B, bBandKnown ? 0.16f : 0.08f));
			RelStatusPill->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}

		if (RelStatusIcon)
		{
			UTexture2D* StatusIcon = UTerritoryRelationshipLibrary::GetIconTexture(
				UTerritoryRelationshipLibrary::GetBandIconName(Band)).LoadSynchronous();
			if (StatusIcon && bBandKnown)
			{
				RelStatusIcon->SetBrushFromTexture(StatusIcon, true);
				RelStatusIcon->SetColorAndOpacity(BandColor);
				RelStatusIcon->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
			}
			else
			{
				RelStatusIcon->SetVisibility(ESlateVisibility::Collapsed);
			}
		}

		// The pill replaces the old plain band line; two statements of one band would only
		// give the page a chance to disagree with itself.
		if (RelStatusPill && RelDetailBandText)
		{
			RelDetailBandText->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (RelDetailStandingText)
	{
		RelDetailStandingText->SetText(Found && Found->bStandingKnown
			? FText::Format(LOCTEXT("RelationshipStandingValue", "{0} standing from {1} remembered choice(s)"),
				FText::AsNumber(Found->Standing), FText::AsNumber(Found->StandingChangeCount))
			: LOCTEXT("RelationshipStandingNone", "No recorded choice has moved this relationship."));
	}

	if (RelDetailStandingBar)
	{
		const bool bKnown = Found && Found->bStandingKnown;
		RelDetailStandingBar->SetPercent(bKnown ? FMath::Clamp(Found->StandingFraction, 0.f, 1.f) : 0.f);
		RelDetailStandingBar->SetVisibility(bKnown ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	if (RelDetailPortrait)
	{
		const TSoftObjectPtr<UTexture2D> Portrait =
			UTerritoryRelationshipLibrary::GetSubjectPortrait(this, SelectedRelationshipSubject);
		UTexture2D* Texture = Portrait.IsNull() ? nullptr : Portrait.LoadSynchronous();
		if (Texture)
		{
			RelDetailPortrait->SetBrushFromTexture(Texture, true);
		}

		// No portrait is a state, not an error: an empty frame would read as a broken image.
		RelDetailPortrait->SetVisibility(Texture ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	// The four dimensions stay separate on purpose: an NPC can fear the player and still not
	// trust them, and one bar would hide exactly the case this page exists to explain.
	if (RelDetailDimensionsBox)
	{
		RelDetailDimensionsBox->ClearChildren();

		const FTerritoryStandingDimensions Dimensions = Found ? Found->Dimensions : FTerritoryStandingDimensions();
		const FText Labels[] = {
			LOCTEXT("RelationshipDimensionTrust", "Trust"),
			LOCTEXT("RelationshipDimensionRespect", "Respect"),
			LOCTEXT("RelationshipDimensionFear", "Fear"),
			LOCTEXT("RelationshipDimensionAffinity", "Affinity") };
		const FText Hints[] = {
			LOCTEXT("RelationshipDimensionTrustHint", "Whether this person believes you keep your word."),
			LOCTEXT("RelationshipDimensionRespectHint", "Whether this person rates what you can do."),
			LOCTEXT("RelationshipDimensionFearHint", "Whether this person is wary of what you might do."),
			LOCTEXT("RelationshipDimensionAffinityHint", "Whether this person simply likes having you around.") };
		const int32 Values[] = { Dimensions.Trust, Dimensions.Respect, Dimensions.Fear, Dimensions.Affinity };

		TSubclassOf<UTerritoryRelationshipMeterWidget> MeterClass = RelationshipMeterWidgetClass;
		if (!MeterClass)
		{
			MeterClass = LoadClass<UTerritoryRelationshipMeterWidget>(nullptr,
				TEXT("/Game/TerritoryFramework/UI/WBP_RelationshipMeter.WBP_RelationshipMeter_C"));
		}

		APlayerController* MeterOwner = GetOwningPlayer();
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Values); ++Index)
		{
			// A meter reads faster than a signed number, and the four axes stay visibly apart: one
			// blended score would hide the case this page exists to explain.
			UTerritoryRelationshipMeterWidget* Meter = (MeterOwner && MeterClass)
				? CreateWidget<UTerritoryRelationshipMeterWidget>(MeterOwner, MeterClass)
				: nullptr;
			if (!Meter)
			{
				continue;
			}

			Meter->InitializeRelationshipMeter(Labels[Index], Values[Index], Dimensions.bRecorded, Hints[Index],
				UTerritoryRelationshipLibrary::GetDimensionIconName(Index));
			RelDetailDimensionsBox->AddChildToVerticalBox(Meter);
		}
	}

	// One read of the memory list feeds the timeline and the "last interaction" aside, so the
	// two can never disagree about when the player last met this person.
	const TArray<FTerritoryRelationshipMemoryView> Memories =
		UTerritoryRelationshipLibrary::BuildSubjectMemories(this, SelectedRelationshipSubject, 8);

	if (RelDetailMemoriesBox)
	{
		RelDetailMemoriesBox->ClearChildren();

		for (int32 MemoryIndex = 0; MemoryIndex < Memories.Num(); ++MemoryIndex)
		{
			const FTerritoryRelationshipMemoryView& Memory = Memories[MemoryIndex];
			// A remembered choice carries no ledger weight, so the meta line prints one only
			// when the row actually came from a weighed world fact.
			const FText Meta = Memory.Weight > 0
				? FText::Format(LOCTEXT("RelationshipMemoryMeta", "{0}  |  weight {1}"),
					Memory.RelativeTimeText, FText::AsNumber(Memory.Weight))
				: Memory.RelativeTimeText;

			// The authored entry draws the timeline dot and the metadata line; without one the
			// page still prints the memory as a plain row instead of dropping it.
			UWidget* Row = BuildRelationshipMemoryEntry(Memory, MemoryIndex == 0, MemoryIndex == Memories.Num() - 1);
			if (!Row)
			{
				Row = BuildStatisticRow(Memory.Headline, Meta);
			}
			if (Row)
			{
				RelDetailMemoriesBox->AddChildToVerticalBox(Row);
			}
		}

		if (RelDetailMemoriesEmptyText)
		{
			RelDetailMemoriesEmptyText->SetVisibility(
				Memories.Num() == 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		}
	}

	if (RelDetailConsequencesHeaderText)
	{
		// The audit was right about this list: it names effects the campaign has configured for
		// a band, and only the systems that own those effects can say whether one is live yet.
		RelDetailConsequencesHeaderText->SetText(LOCTEXT("RelationshipConsequencesHeading", "Consequences"));
	}

	if (RelDetailConsequencesBox)
	{
		RelDetailConsequencesBox->ClearChildren();

		const TArray<FText> Consequences = UTerritoryRelationshipLibrary::GetBandConsequences(
			this, Found ? Found->Band : ETerritoryRelationshipBand::Unrecorded);

		if (Consequences.Num() == 0)
		{
			// Saying nothing is better than promising a consequence the game does not have yet.
			UWidget* Row = BuildRelationshipConsequenceRow(
				LOCTEXT("RelationshipNoConsequences", "What this band means for you is not authored yet."), false);
			if (!Row)
			{
				Row = BuildStatisticRow(
					LOCTEXT("RelationshipNoConsequences", "What this band means for you is not authored yet."),
					FText::GetEmpty());
			}
			if (Row)
			{
				RelDetailConsequencesBox->AddChildToVerticalBox(Row);
			}
		}
		else
		{
			for (const FText& Line : Consequences)
			{
				UWidget* Row = BuildRelationshipConsequenceRow(Line, true);
				if (!Row)
				{
					Row = BuildStatisticRow(Line, FText::GetEmpty());
				}
				if (Row)
				{
					RelDetailConsequencesBox->AddChildToVerticalBox(Row);
				}
			}
		}
	}

	if (RelDetailFactionText)
	{
		if (Found && Found->FactionTag.IsValid() && !Found->FactionName.IsEmpty())
		{
			RelDetailFactionText->SetText(Found->bFactionReputationKnown
				? FText::Format(LOCTEXT("RelationshipFactionLine", "{0}  |  faction reputation {1}"),
					Found->FactionName, FText::AsNumber(Found->FactionReputation))
				: Found->FactionName);
			RelDetailFactionText->SetVisibility(ESlateVisibility::Visible);

			if (RelFactionIcon)
			{
				UTexture2D* FactionIcon = UTerritoryRelationshipLibrary::GetIconTexture(FName(TEXT("users"))).LoadSynchronous();
				if (FactionIcon)
				{
					RelFactionIcon->SetBrushFromTexture(FactionIcon, true);
					RelFactionIcon->SetColorAndOpacity(UTerritoryRelationshipLibrary::GetBandColor(Found->Band));
					RelFactionIcon->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
				}
				else
				{
					RelFactionIcon->SetVisibility(ESlateVisibility::Collapsed);
				}
			}
		}
		else
		{
			RelDetailFactionText->SetVisibility(ESlateVisibility::Collapsed);

			if (RelFactionIcon)
			{
				RelFactionIcon->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	}

	// "Last interaction" is the newest remembered moment, including a remembered choice: the
	// aside answers "when did we last meet?" without inventing a visit of its own.
	if (RelLastInteractionText || RelLastInteractionTimeText)
	{
		const bool bHasInteraction = Memories.Num() > 0;
		if (RelLastInteractionText)
		{
			RelLastInteractionText->SetText(bHasInteraction
				? Memories[0].Headline
				: LOCTEXT("RelationshipNoInteraction", "No meeting recorded yet"));
			RelLastInteractionText->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}

		if (RelLastInteractionTimeText)
		{
			RelLastInteractionTimeText->SetText(bHasInteraction
				? Memories[0].RelativeTimeText
				: FText::GetEmpty());
			RelLastInteractionTimeText->SetVisibility(bHasInteraction
				? ESlateVisibility::SelfHitTestInvisible
				: ESlateVisibility::Collapsed);
		}
	}
}

bool UTerritoryDossierWidget::MatchesRelationshipSearch(const FTerritoryRelationshipSubjectView& Row) const
{
	// The rule itself lives in the library so it can be tested without a world; this page only
	// remembers what the player typed.
	return UTerritoryRelationshipLibrary::SubjectMatchesSearch(Row, RelationshipSearchText);
}

void UTerritoryDossierWidget::SetRelationshipSearchText(const FText& SearchText)
{
	const FString Trimmed = SearchText.ToString().TrimStartAndEnd();
	if (RelationshipSearchText == Trimmed)
	{
		return;
	}

	RelationshipSearchText = Trimmed;
	RefreshRelationshipsPage();

	// Keep the authored field in step when the filter is driven from script or Blueprint. The
	// guard above stops this from bouncing back through OnTextChanged.
	if (RelationshipsSearchBox && !RelationshipsSearchBox->GetText().ToString().Equals(Trimmed))
	{
		RelationshipsSearchBox->SetText(FText::FromString(Trimmed));
	}
}

TArray<FTerritoryRelationshipSubjectView> UTerritoryDossierWidget::FilterRelationshipRowsBySearch(
	const TArray<FTerritoryRelationshipSubjectView>& Rows) const
{
	return UTerritoryRelationshipLibrary::FilterSubjectRowsBySearch(Rows, RelationshipSearchText);
}

void UTerritoryDossierWidget::HandleRelationshipSearchTextChanged(const FText& Text)
{
	RelationshipSearchText = Text.ToString().TrimStartAndEnd();
	RefreshRelationshipsPage();
}

void UTerritoryDossierWidget::HandleRelationshipSearchChanged(const FText& Text, ETextCommit::Type CommitMethod)
{
	RelationshipSearchText = Text.ToString().TrimStartAndEnd();
	RefreshRelationshipsPage();
}

void UTerritoryDossierWidget::CycleRelationshipFilter()
{
	const ETerritoryRelationshipFilter Next =
		RelationshipsFilter == ETerritoryRelationshipFilter::All ? ETerritoryRelationshipFilter::Allies
		: RelationshipsFilter == ETerritoryRelationshipFilter::Allies ? ETerritoryRelationshipFilter::Rivals
		: RelationshipsFilter == ETerritoryRelationshipFilter::Rivals ? ETerritoryRelationshipFilter::Trusted
		: ETerritoryRelationshipFilter::All;

	HandleRelationshipFilterClicked(Next);
}

FReply UTerritoryDossierWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();

	// Two keys the footer advertises, answered here so the footer never promises something the
	// page does not do. Esc stays with CommonUI's back path.
	if (Key == EKeys::R)
	{
		CycleRelationshipFilter();
		return FReply::Handled();
	}

	if (Key == EKeys::F && RelationshipsSearchBox)
	{
		RelationshipsSearchBox->SetKeyboardFocus();
		return FReply::Handled();
	}

	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

void UTerritoryDossierWidget::HandleRelationshipFilterClicked(ETerritoryRelationshipFilter Filter)
{
	RelationshipsFilter = Filter;
	RefreshRelationshipsPage();
}

void UTerritoryDossierWidget::HandleRelationshipCardSelected(FGuid SubjectId)
{
	// Picking somebody is the opposite of dismissing the panel.
	bRelationshipDetailDismissed = false;
	SelectedRelationshipSubject = SubjectId;
	RefreshRelationshipDetail();
}

void UTerritoryDossierWidget::HandleRelationshipDetailBackClicked()
{
	if (bNarrowRelationshipPanel && RelationshipsDirectoryPanel && RelationshipsDetailPanel)
	{
		RelationshipsDirectoryPanel->SetVisibility(ESlateVisibility::Visible);
		RelationshipsDetailPanel->SetVisibility(ESlateVisibility::Collapsed);
	}
	// Closing the panel is a decision, not a gap in the selection: without remembering it the
	// next refresh (a filter chip, a live standing change) would pick the first row again and the
	// panel would spring back open.
	bRelationshipDetailDismissed = true;
	SelectedRelationshipSubject.Invalidate();
	RefreshRelationshipDetail();
}

FText UTerritoryDossierWidget::GetRelationshipSummaryText(const FTerritoryRelationshipSummary& Summary)
{
	if (!Summary.bFactsKnown)
	{
		return LOCTEXT("RelationshipFactsUnknown",
			"This client has not received the campaign's recorded facts yet.");
	}

	// The standing half is its own authority, so it is only mentioned when the campaign's
	// choices have actually been received: an unloaded client must not read as "net zero".
	const FText StandingPart = Summary.bStandingKnown && Summary.TrackedSubjectCount > 0
		? FText::Format(LOCTEXT("RelationshipSummaryStanding", "  |  {0} person(s) with remembered choices, net standing {1}"),
			FText::AsNumber(Summary.TrackedSubjectCount),
			FText::AsNumber(Summary.TotalStandingDelta))
		: FText::GetEmpty();

	if (!Summary.bTreatyStateKnown)
	{
		return FText::Format(LOCTEXT("RelationshipSummaryNoSubject",
			"{0} faction(s) and {1} known person(s) recorded{2}  |  no campaign faction is chosen, so no treaty state is reported."),
			FText::AsNumber(Summary.FactionCount),
			FText::AsNumber(Summary.SubjectCount),
			StandingPart);
	}

	return FText::Format(LOCTEXT("RelationshipSummary",
		"{0} faction(s) and {1} known person(s) recorded{2}"),
		FText::AsNumber(Summary.FactionCount),
		FText::AsNumber(Summary.SubjectCount),
		StandingPart);
}

void UTerritoryDossierWidget::FillLoreList()
{
	if (!LoreEntries && !LoreProgressText)
	{
		return;
	}

	UTerritoryCollectibleSubsystem* Collectibles = GetCollectibleSubsystem(this);
	const FTerritoryCollectibleProgress Progress = GetCollectibleProgressSnapshot(this);
	const TArray<FTerritoryCollectibleView> Views = Collectibles ? Collectibles->BuildCollectibleViews() : TArray<FTerritoryCollectibleView>();

	int32 ReadingCount = 0;
	if (LoreEntries)
	{
		LoreEntries->ClearChildren();
		for (const FTerritoryCollectibleView& View : Views)
		{
			// A reading is something the campaign has actually found and that has text on it.
			// An unfound item, or one with no authored description, is not a note yet.
			if (!View.bFound || View.Description.IsEmpty())
			{
				continue;
			}

			const FText Detail = FText::FromString(FString::Printf(TEXT("%s  |  %s"),
				*View.Description.ToString(),
				*UTerritoryCollectibleTileWidget::GetCollectibleStatusText(View).ToString()));

			if (UWidget* Row = BuildTwoLineRow(UTerritoryCollectibleTileWidget::GetCollectibleNameText(View), Detail,
				FLinearColor(0.729f, 0.792f, 0.757f, 1.f)))
			{
				LoreEntries->AddChildToVerticalBox(Row);
				++ReadingCount;
			}
		}
	}
	else
	{
		for (const FTerritoryCollectibleView& View : Views)
		{
			if (View.bFound && !View.Description.IsEmpty())
			{
				++ReadingCount;
			}
		}
	}

	if (LoreProgressText)
	{
		LoreProgressText->SetText(GetLoreSummaryText(Progress, ReadingCount));
	}

	if (LorePlaceholderText)
	{
		LorePlaceholderText->SetVisibility(ReadingCount > 0
			? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}
}

FText UTerritoryDossierWidget::GetLoreSummaryText(const FTerritoryCollectibleProgress& Progress, int32 ReadingCount)
{
	if (!Progress.bProgressKnown)
	{
		return LOCTEXT("LoreProgressUnknown",
			"This client has not received the campaign's collectible record yet, so the notes cannot be listed.");
	}

	if (ReadingCount <= 0)
	{
		return LOCTEXT("LoreNoReadings",
			"No reading has been found yet. Items whose collectible carries a description become notes here.");
	}

	return FText::Format(LOCTEXT("LoreSummary", "{0} reading(s) found in this campaign"), FText::AsNumber(ReadingCount));
}

UWidget* UTerritoryDossierWidget::BuildTwoLineRow(const FText& Label, const FText& Detail, const FLinearColor& Accent)
{
	if (!WidgetTree)
	{
		return nullptr;
	}

	UVerticalBox* Row = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass());
	UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	UTextBlock* DetailText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	if (!Row || !LabelText || !DetailText)
	{
		return nullptr;
	}

	LabelText->SetText(Label);
	LabelText->SetColorAndOpacity(FSlateColor(Accent));
	DetailText->SetText(Detail);
	DetailText->SetAutoWrapText(true);
	DetailText->SetColorAndOpacity(FSlateColor(FLinearColor(0.784f, 0.835f, 0.800f, 1.f)));

	// The longest detail line is a sentence, so the row has to wrap inside whatever width
	// the authored page gives it rather than pushing the layout wider.
	if (RelationshipsProgressText)
	{
		LabelText->SetFont(RelationshipsProgressText->GetFont());
		DetailText->SetFont(RelationshipsProgressText->GetFont());
	}

	Row->AddChildToVerticalBox(LabelText);
	Row->AddChildToVerticalBox(DetailText);
	return Row;
}

UWidget* UTerritoryDossierWidget::BuildSubjectRow(const FText& Label, const FText& Detail,
	const TSoftObjectPtr<UTexture2D>& Portrait, const FLinearColor& Accent)
{
	UWidget* Lines = BuildTwoLineRow(Label, Detail, Accent);
	if (!Lines || !WidgetTree || Portrait.IsNull())
	{
		// No authored portrait means the row is the plain two-line shape: the page never
		// invents a face and never leaves an empty frame behind.
		return Lines;
	}

	UTexture2D* Texture = Portrait.Get();
	if (!Texture)
	{
		Texture = Portrait.LoadSynchronous();
	}

	if (!Texture)
	{
		return Lines;
	}

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	USizeBox* Frame = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass());
	UImage* PortraitImage = WidgetTree->ConstructWidget<UImage>(UImage::StaticClass());
	if (!Row || !Frame || !PortraitImage)
	{
		return Lines;
	}

	// A fixed frame keeps the column of names aligned no matter which portraits exist.
	Frame->SetWidthOverride(PortraitSize);
	Frame->SetHeightOverride(PortraitSize);

	// Draw the whole portrait inside the frame: a brush left at its texture size (256x256 here)
	// renders as a magnified corner of the face inside a 44 pixel box.
	PortraitImage->SetBrushFromTexture(Texture, false);
	PortraitImage->SetDesiredSizeOverride(FVector2D(PortraitSize, PortraitSize));
	PortraitImage->SetColorAndOpacity(FLinearColor(1.f, 1.f, 1.f, 1.f));

	Frame->AddChild(PortraitImage);
	if (UHorizontalBoxSlot* PortraitSlot = Row->AddChildToHorizontalBox(Frame))
	{
		PortraitSlot->SetPadding(FMargin(0.f, 0.f, 10.f, 0.f));
		PortraitSlot->SetVerticalAlignment(VAlign_Top);
	}
	if (UHorizontalBoxSlot* LineSlot = Row->AddChildToHorizontalBox(Lines))
	{
		LineSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	return Row;
}

UWidget* UTerritoryDossierWidget::BuildRelationshipMemoryEntry(
	const FTerritoryRelationshipMemoryView& Memory, bool bIsLatest, bool bIsLast)
{
	APlayerController* Owner = GetOwningPlayer();

	TSubclassOf<UTerritoryRelationshipMemoryEntryWidget> EntryClass = RelationshipMemoryEntryWidgetClass;
	if (!EntryClass)
	{
		EntryClass = LoadClass<UTerritoryRelationshipMemoryEntryWidget>(nullptr,
			TEXT("/Game/TerritoryFramework/UI/WBP_RelationshipMemoryEntry.WBP_RelationshipMemoryEntry_C"));
	}

	if (!Owner || !EntryClass)
	{
		return nullptr;
	}

	UTerritoryRelationshipMemoryEntryWidget* Entry =
		CreateWidget<UTerritoryRelationshipMemoryEntryWidget>(Owner, EntryClass);
	if (!Entry)
	{
		return nullptr;
	}

	// A remembered choice carries no ledger weight, so the meta line prints one only when the
	// row actually came from a weighed world fact.
	const FText Meta = Memory.Weight > 0
		? FText::Format(LOCTEXT("RelationshipMemoryMeta", "{0}  |  weight {1}"),
			Memory.RelativeTimeText, FText::AsNumber(Memory.Weight))
		: Memory.RelativeTimeText;

	Entry->InitializeMemoryEntry(Memory.Headline, Meta, bIsLatest, bIsLast);
	return Entry;
}

UWidget* UTerritoryDossierWidget::BuildRelationshipConsequenceRow(const FText& Line, bool bConfigured)
{
	APlayerController* Owner = GetOwningPlayer();

	TSubclassOf<UTerritoryRelationshipConsequenceRowWidget> RowClass = RelationshipConsequenceRowWidgetClass;
	if (!RowClass)
	{
		RowClass = LoadClass<UTerritoryRelationshipConsequenceRowWidget>(nullptr,
			TEXT("/Game/TerritoryFramework/UI/WBP_RelationshipConsequenceRow.WBP_RelationshipConsequenceRow_C"));
	}

	if (!Owner || !RowClass)
	{
		return nullptr;
	}

	UTerritoryRelationshipConsequenceRowWidget* Row =
		CreateWidget<UTerritoryRelationshipConsequenceRowWidget>(Owner, RowClass);
	if (!Row)
	{
		return nullptr;
	}

	Row->InitializeConsequenceRow(Line, bConfigured);
	return Row;
}

UWidget* UTerritoryDossierWidget::BuildStatisticRow(const FText& Label, const FText& Value)
{
	if (!WidgetTree)
	{
		return nullptr;
	}

	UHorizontalBox* Row = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass());
	UTextBlock* LabelText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	UTextBlock* ValueText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass());
	if (!Row || !LabelText || !ValueText)
	{
		return nullptr;
	}

	LabelText->SetText(Label);
	ValueText->SetText(Value);
	ValueText->SetJustification(ETextJustify::Right);
	if (StatisticsEmptyText)
	{
		LabelText->SetFont(StatisticsEmptyText->GetFont());
		ValueText->SetFont(StatisticsEmptyText->GetFont());
	}
	ValueText->SetColorAndOpacity(FSlateColor(FLinearColor(0.902f, 0.824f, 0.478f, 1.f)));

	// The label takes the leftover width so every value lands in one column: without it the numbers
	// sit wherever the label happens to end and the page cannot be scanned down the right edge.
	if (UHorizontalBoxSlot* LabelSlot = Row->AddChildToHorizontalBox(LabelText))
	{
		LabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
		LabelSlot->SetVerticalAlignment(VAlign_Center);
	}
	if (UHorizontalBoxSlot* ValueSlot = Row->AddChildToHorizontalBox(ValueText))
	{
		ValueSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
		ValueSlot->SetHorizontalAlignment(HAlign_Right);
		ValueSlot->SetVerticalAlignment(VAlign_Center);
	}
	return Row;
}

FText UTerritoryDossierWidget::GetHistoryEmptyStateText() const
{
	const FTerritoryDossierLedgerState State = GetDossierLedgerState();
	if (!State.bLedgerReady)
	{
		return LOCTEXT("DossierLedgerUnavailable",
			"Evidence for this campaign is not available on this machine yet.");
	}
	if (State.bHistoryTruncated && State.RetainedCount == 0)
	{
		return LOCTEXT("DossierHistoryTrimmed",
			"Every recorded fact has already been trimmed out of this campaign's history window.");
	}
	if (State.TotalRecordedCount == 0)
	{
		return LOCTEXT("DossierHistoryEmpty", "Nothing has been recorded in this campaign yet.");
	}
	return LOCTEXT("DossierHistoryFiltered", "No recorded fact matches the selected filter.");
}

ETerritoryDossierCategory UTerritoryDossierWidget::ResolveDossierCategory(FGameplayTag EvidenceTag)
{
	if (!EvidenceTag.IsValid())
	{
		return ETerritoryDossierCategory::All;
	}

	if (EvidenceTag.MatchesTag(DossierRequestTag(TEXT("Territory.Evidence.Capture"))))
	{
		return ETerritoryDossierCategory::Control;
	}
	if (EvidenceTag.MatchesTag(DossierRequestTag(TEXT("Territory.Evidence.Combat"))))
	{
		return ETerritoryDossierCategory::Conflict;
	}
	if (EvidenceTag.MatchesTag(DossierRequestTag(TEXT("Territory.Evidence.Stealth"))))
	{
		return ETerritoryDossierCategory::Stealth;
	}
	if (EvidenceTag.MatchesTag(DossierRequestTag(TEXT("Territory.Evidence.Treaty"))))
	{
		return ETerritoryDossierCategory::Diplomacy;
	}
	if (EvidenceTag.MatchesTag(DossierRequestTag(TEXT("Territory.Evidence.Tales"))))
	{
		return ETerritoryDossierCategory::Tales;
	}
	return ETerritoryDossierCategory::All;
}

bool UTerritoryDossierWidget::MatchesDossierFilter(ETerritoryDossierCategory Filter, ETerritoryDossierCategory Category)
{
	return Filter == ETerritoryDossierCategory::All || Filter == Category;
}

FText UTerritoryDossierWidget::GetDossierCategoryText(ETerritoryDossierCategory Category)
{
	switch (Category)
	{
	case ETerritoryDossierCategory::Control:
		return LOCTEXT("DossierCategoryControl", "Control");
	case ETerritoryDossierCategory::Conflict:
		return LOCTEXT("DossierCategoryConflict", "Conflict");
	case ETerritoryDossierCategory::Stealth:
		return LOCTEXT("DossierCategoryStealth", "Stealth");
	case ETerritoryDossierCategory::Diplomacy:
		return LOCTEXT("DossierCategoryDiplomacy", "Diplomacy");
	case ETerritoryDossierCategory::Tales:
		return LOCTEXT("DossierCategoryTales", "Tales");
	case ETerritoryDossierCategory::All:
	default:
		return LOCTEXT("DossierCategoryAll", "All");
	}
}

FText UTerritoryDossierWidget::GetEvidenceHeadlineText(const FTerritoryDossierRecordView& Record)
{
	const FGameplayTag Tag = Record.EvidenceTag;

	if (Tag.MatchesTagExact(DossierRequestTag(TEXT("Territory.Evidence.Capture.Committed"))))
	{
		return LOCTEXT("EvidenceCaptureCommitted", "Territory captured");
	}
	if (Tag.MatchesTagExact(DossierRequestTag(TEXT("Territory.Evidence.Capture.Lost"))))
	{
		return LOCTEXT("EvidenceCaptureLost", "Territory lost");
	}
	if (Tag.MatchesTagExact(DossierRequestTag(TEXT("Territory.Evidence.Combat.GuardKilled"))))
	{
		return LOCTEXT("EvidenceGuardKilled", "Guard killed in the defence");
	}
	if (Tag.MatchesTagExact(DossierRequestTag(TEXT("Territory.Evidence.Combat.AttackerKilled"))))
	{
		return LOCTEXT("EvidenceAttackerKilled", "Attacker killed by the defence");
	}
	if (Tag.MatchesTagExact(DossierRequestTag(TEXT("Territory.Evidence.Stealth.Exposed"))))
	{
		return LOCTEXT("EvidenceStealthExposed", "Exposed inside a Territory");
	}
	if (Tag.MatchesTagExact(DossierRequestTag(TEXT("Territory.Evidence.Stealth.DisguiseCompromised"))))
	{
		return LOCTEXT("EvidenceDisguiseCompromised", "Disguise compromised");
	}
	if (Tag.MatchesTagExact(DossierRequestTag(TEXT("Territory.Evidence.Treaty.Signed"))))
	{
		return LOCTEXT("EvidenceTreatySigned", "Treaty signed");
	}
	if (Tag.MatchesTagExact(DossierRequestTag(TEXT("Territory.Evidence.Treaty.Broken"))))
	{
		return LOCTEXT("EvidenceTreatyBroken", "Treaty broken");
	}
	if (Tag.MatchesTagExact(DossierRequestTag(TEXT("Territory.Evidence.Tales.QuestCompleted"))))
	{
		return LOCTEXT("EvidenceQuestCompleted", "Quest completed");
	}
	if (Tag.MatchesTagExact(DossierRequestTag(TEXT("Territory.Evidence.Tales.DialogueCompleted"))))
	{
		return LOCTEXT("EvidenceDialogueCompleted", "Conversation finished");
	}

	if (!Tag.IsValid())
	{
		return LOCTEXT("EvidenceUnknown", "Unrecorded fact");
	}

	// A tag this build does not know about still shows its own leaf name instead of a
	// generic label, so a newer producer is visible rather than silently flattened.
	return FText::FromString(DossierTagLeaf(Tag));
}

FText UTerritoryDossierWidget::GetEvidenceMetaText(const FTerritoryDossierRecordView& Record)
{
	TArray<FString> Parts;

	if (Record.InstigatorFaction.IsValid())
	{
		Parts.Add(DossierTagLeaf(Record.InstigatorFaction));
	}
	if (Record.SourceTerritory.IsValid())
	{
		Parts.Add(DossierTagLeaf(Record.SourceTerritory));
	}
	if (Record.SubjectId.IsValid())
	{
		Parts.Add(Record.SubjectId.ToString(EGuidFormats::Short));
	}
	Parts.Add(FString::Printf(TEXT("%.1f s"), Record.GameTimeSeconds));

	return FText::FromString(FString::Join(Parts, TEXT("  |  ")));
}

FText UTerritoryDossierWidget::GetEvidenceEntityText(const FTerritoryDossierRecordView& Record)
{
	// The ledger saves stable identities, never display names, so the honest player-facing line is
	// the place the fact happened plus a short token for the subject. The compact GUID form reads
	// as a random word, so it is shortened to hex and the full value stays in the ledger itself.
	FString Entity;
	if (Record.SourceTerritory.IsValid())
	{
		Entity = DossierTagLeaf(Record.SourceTerritory);
	}

	if (Record.SubjectId.IsValid())
	{
		const FString Subject = FString::Printf(TEXT("subject %s"),
			*Record.SubjectId.ToString(EGuidFormats::Digits).Left(8).ToUpper());
		Entity = Entity.IsEmpty() ? Subject : FString::Printf(TEXT("%s  |  %s"), *Entity, *Subject);
	}

	if (Entity.IsEmpty())
	{
		// A producer may record a fact about no particular subject (a treaty, a wave). Saying so is
		// honest; printing an empty identifier would read as corrupted data.
		return LOCTEXT("EvidenceNoSubject", "No subject");
	}

	return FText::FromString(Entity);
}

FText UTerritoryDossierWidget::GetEvidenceTimeText(const FTerritoryDossierRecordView& Record)
{
	// Campaign time, never wall-clock: a save that is reloaded months later must still read in the
	// order the campaign happened (AGENTS.md §7 — saved state, not real time).
	return FText::FromString(FString::Printf(TEXT("T+%.0f s"), Record.GameTimeSeconds));
}

void UTerritoryDossierWidget::HandleHistoryRowFocusRequested(FGameplayTag TerritoryTag)
{
	// The Dossier owns no map or selection state; the screen hosting it decides what focusing a
	// Territory means.
	OnTerritoryFocusRequested.Broadcast(TerritoryTag);
}

#undef LOCTEXT_NAMESPACE


void UTerritoryDossierWidget::BindAuthorityDelegates()
{
	if (bBoundToAuthorities)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (UTerritoryEvidenceLedgerSubsystem* Ledger = World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>())
	{
		Ledger->OnEvidenceRecorded.AddDynamic(this, &UTerritoryDossierWidget::HandleEvidenceRecordedLive);
		bBoundToAuthorities = true;
	}

	if (UTerritoryRelationshipSubsystem* Relationships = World->GetSubsystem<UTerritoryRelationshipSubsystem>())
	{
		Relationships->OnStandingChanged.AddDynamic(this, &UTerritoryDossierWidget::HandleStandingChangedLive);
		bBoundToAuthorities = true;
	}
}

void UTerritoryDossierWidget::UnbindAuthorityDelegates()
{
	if (!bBoundToAuthorities)
	{
		return;
	}

	UWorld* World = GetWorld();
	if (World)
	{
		if (UTerritoryEvidenceLedgerSubsystem* Ledger = World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>())
		{
			Ledger->OnEvidenceRecorded.RemoveDynamic(this, &UTerritoryDossierWidget::HandleEvidenceRecordedLive);
		}

		if (UTerritoryRelationshipSubsystem* Relationships = World->GetSubsystem<UTerritoryRelationshipSubsystem>())
		{
			Relationships->OnStandingChanged.RemoveDynamic(this, &UTerritoryDossierWidget::HandleStandingChangedLive);
		}
	}

	bBoundToAuthorities = false;
}

void UTerritoryDossierWidget::HandleEvidenceRecordedLive(const FTerritoryEvidenceRecord& Record)
{
	// A fact can arrive for a page that is not open. Only the page on screen is rebuilt: the
	// counters and the dashboard previews read every authority anyway, so they follow.
	SetDossierDrawer(SelectedDrawer);
	RefreshDashboardPreviews();
}

void UTerritoryDossierWidget::HandleStandingChangedLive(const FTerritoryStandingChange& Change)
{
	if (SelectedDrawer == ETerritoryDossierDrawer::Relationships)
	{
		RefreshRelationshipsPage();
	}

	RefreshDashboardPreviews();
}

void UTerritoryDossierWidget::UpdateRelationshipCardSelection()
{
	// A virtualized directory keeps its own widgets: ask the list for the entry that is standing
	// for each row instead of keeping a second array of cards in sync with it.
	if (RelationshipsDirectoryList)
	{
		for (UObject* Item : RelationshipsDirectoryList->GetListItems())
		{
			UTerritoryRelationshipCardWidget* Card =
				RelationshipsDirectoryList->GetEntryWidgetFromItem<UTerritoryRelationshipCardWidget>(Item);
			if (Card)
			{
				// The list owns these entry widgets, so the click has to be bound here: a card the
				// list created never passes through the wrap box path that binds it, which is why
				// tapping a row in the directory did nothing. AddUniqueDynamic keeps a recycled
				// card from stacking duplicate subscriptions.
				Card->OnRelationshipSelected.AddUniqueDynamic(this, &UTerritoryDossierWidget::HandleRelationshipCardSelected);
				Card->SetRelationshipCardSelected(Card->GetRelationshipCard().SubjectId == SelectedRelationshipSubject);
			}
		}
	}

	// One pass over the cards already on screen; the detail panel is the source of truth for
	// which subject is selected, so this only mirrors it back onto the cards.
	for (const TObjectPtr<UTerritoryRelationshipCardWidget>& Card : RelationshipCards)
	{
		if (Card)
		{
			Card->SetRelationshipCardSelected(Card->GetRelationshipCard().SubjectId == SelectedRelationshipSubject);
		}
	}
}
