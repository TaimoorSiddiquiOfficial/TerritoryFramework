// Copyright (c) TerritoryFramework. All Rights Reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/ListView.h"
#include "Components/TextBlock.h"
#include "Components/TileView.h"
#include "Components/VerticalBox.h"
#include "Components/WidgetSwitcher.h"
#include "Misc/AutomationTest.h"
#include "UI/TerritoryAchievementTileWidget.h"
#include "UI/TerritoryCollectibleTileWidget.h"
#include "UI/TerritoryDossierRowWidget.h"
#include "UI/TerritoryDossierWidget.h"
#include "Widgets/NarrativeCommonButtonBase.h"

/**
 * Verifies the authored Dossier widgets match the C++ binding contract.
 *
 * The Dossier screen binds its widgets with BindWidgetOptional, so a mismatched name or
 * class stays silent at runtime: the widget compiles, the binding simply never resolves.
 * These tests read the authored trees back off the widget classes
 * (UWidgetBlueprintGeneratedClass::GetWidgetTreeArchetype) and pin every bound name and
 * class, the switcher page count against the drawer enum, and the row class default the
 * shell instantiates its rows from.
 */
namespace TerritoryDossierWidgetAssetTests
{
	static const TCHAR* ShellClassPath =
		TEXT("/Game/TerritoryFramework/UI/WBP_HopDossier.WBP_HopDossier_C");
	static const TCHAR* RowClassPath =
		TEXT("/Game/TerritoryFramework/UI/WBP_DossierRecordRow.WBP_DossierRecordRow_C");
	static const TCHAR* CardClassPath =
		TEXT("/Game/TerritoryFramework/UI/WBP_EventCard.WBP_EventCard_C");
	static const TCHAR* TileClassPath =
		TEXT("/Game/TerritoryFramework/UI/WBP_CollectibleTile.WBP_CollectibleTile_C");

	UWidgetBlueprintGeneratedClass* LoadWidgetClass(FAutomationTestBase& Test, const TCHAR* ClassPath)
	{
		UWidgetBlueprintGeneratedClass* WidgetClass =
			LoadObject<UWidgetBlueprintGeneratedClass>(nullptr, ClassPath);
		Test.TestNotNull(
			FString::Printf(TEXT("The authored widget class %s exists"), ClassPath),
			WidgetClass);
		return WidgetClass;
	}

	UWidgetTree* LoadAuthoredTree(FAutomationTestBase& Test, UWidgetBlueprintGeneratedClass* WidgetClass)
	{
		if (!WidgetClass)
		{
			return nullptr;
		}

		UWidgetTree* Tree = WidgetClass->GetWidgetTreeArchetype();
		Test.TestNotNull(
			FString::Printf(TEXT("%s exposes its authored widget tree"), *WidgetClass->GetName()),
			Tree);
		return Tree;
	}

	template <typename WidgetType>
	void ExpectBoundWidget(FAutomationTestBase& Test, UWidgetTree* Tree, const TCHAR* WidgetName)
	{
		if (!Tree)
		{
			Test.AddError(FString::Printf(
				TEXT("Cannot verify '%s': the authored widget tree is missing."), WidgetName));
			return;
		}

		UWidget* Found = Tree->FindWidget(FName(WidgetName));
		Test.TestNotNull(
			FString::Printf(
				TEXT("The authored tree exposes a widget named '%s' for the C++ binding"), WidgetName),
			Found);

		if (Found && !Found->IsA<WidgetType>())
		{
			Test.AddError(FString::Printf(
				TEXT("'%s' is a %s, but the C++ binding expects a %s, so the binding never resolves."),
				WidgetName,
				*Found->GetClass()->GetName(),
				*WidgetType::StaticClass()->GetName()));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTFDossierRowWidgetContract,
	"TerritoryFramework.Dossier.Contract.AuthoredRowWidgetBindsItsTextsAndButton",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTFDossierRowWidgetContract::RunTest(const FString& Parameters)
{
	using namespace TerritoryDossierWidgetAssetTests;

	UWidgetBlueprintGeneratedClass* RowClass = LoadWidgetClass(*this, RowClassPath);
	UWidgetTree* RowTree = LoadAuthoredTree(*this, RowClass);

	ExpectBoundWidget<UTextBlock>(*this, RowTree, TEXT("HeadlineText"));
	ExpectBoundWidget<UTextBlock>(*this, RowTree, TEXT("MetaText"));
	ExpectBoundWidget<UTextBlock>(*this, RowTree, TEXT("WeightText"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, RowTree, TEXT("FocusButton"));

	if (RowClass)
	{
		const UClass* ParentClass = RowClass->GetSuperClass();
		TestEqual(
			TEXT("The authored row derives from the Territory dossier row widget"),
			ParentClass ? ParentClass->GetName() : FString(),
			FString(UTerritoryDossierRowWidget::StaticClass()->GetName()));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTFDossierShellWidgetContract,
	"TerritoryFramework.Dossier.Contract.AuthoredShellWidgetBindsItsTabsSwitcherAndRowClass",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTFDossierShellWidgetContract::RunTest(const FString& Parameters)
{
	using namespace TerritoryDossierWidgetAssetTests;

	UWidgetBlueprintGeneratedClass* ShellClass = LoadWidgetClass(*this, ShellClassPath);
	UWidgetTree* ShellTree = LoadAuthoredTree(*this, ShellClass);

	ExpectBoundWidget<UWidgetSwitcher>(*this, ShellTree, TEXT("DossierSwitcher"));
	ExpectBoundWidget<UVerticalBox>(*this, ShellTree, TEXT("HistoryEntries"));
	ExpectBoundWidget<UTextBlock>(*this, ShellTree, TEXT("HistoryEmptyText"));
	ExpectBoundWidget<UVerticalBox>(*this, ShellTree, TEXT("LogsEntries"));
	ExpectBoundWidget<UTextBlock>(*this, ShellTree, TEXT("LogsEmptyText"));
	ExpectBoundWidget<UVerticalBox>(*this, ShellTree, TEXT("StatisticsEntries"));
	ExpectBoundWidget<UTextBlock>(*this, ShellTree, TEXT("StatisticsEmptyText"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_HistoryTab"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_CollectiblesTab"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_RelationshipsTab"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_LogsTab"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_StatisticsTab"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_AchievementsTab"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_LoreTab"));
	ExpectBoundWidget<UListView>(*this, ShellTree, TEXT("HistoryList"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_FilterAll"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_FilterControl"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_FilterConflict"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_FilterStealth"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_FilterDiplomacy"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, ShellTree, TEXT("Btn_FilterTales"));

	if (ShellClass)
	{
		const UClass* ParentClass = ShellClass->GetSuperClass();
		TestEqual(
			TEXT("The authored shell derives from the Territory dossier widget"),
			ParentClass ? ParentClass->GetName() : FString(),
			FString(UTerritoryDossierWidget::StaticClass()->GetName()));
	}

	// The switcher pages must be ordered exactly like ETerritoryDossierDrawer, because
	// SetDossierDrawer maps the drawer straight onto the switcher index.
	if (UWidgetSwitcher* Switcher = ShellTree
		? Cast<UWidgetSwitcher>(ShellTree->FindWidget(TEXT("DossierSwitcher")))
		: nullptr)
	{
		TestEqual(
			TEXT("The switcher carries one page per dossier drawer"),
			Switcher->GetChildrenCount(),
			static_cast<int32>(ETerritoryDossierDrawer::Lore) + 1);
	}

	// A ListView renders nothing without an entry widget class, and the class default is the
	// only place the designer sets it (UListViewBase keeps the property protected, so C++ cannot
	// repair it at runtime). An empty or wrong value leaves the History drawer silently blank.
	UWidgetBlueprintGeneratedClass* CardClass = LoadWidgetClass(*this, CardClassPath);

	if (UListView* HistoryList = ShellTree
		? Cast<UListView>(ShellTree->FindWidget(TEXT("HistoryList")))
		: nullptr)
	{
		if (const FObjectPropertyBase* EntryClassProperty =
			FindFProperty<FObjectPropertyBase>(UListView::StaticClass(), TEXT("EntryWidgetClass")))
		{
			const UClass* EntryClass =
				Cast<UClass>(EntryClassProperty->GetObjectPropertyValue_InContainer(HistoryList));
			TestNotNull(TEXT("The authored history list names an entry widget class"), EntryClass);
			TestEqual(
				TEXT("The authored history list instantiates the authored event card"),
				EntryClass ? EntryClass->GetName() : FString(),
				CardClass ? CardClass->GetName() : FString());
		}
		else
		{
			AddError(TEXT("UListViewBase no longer exposes EntryWidgetClass."));
		}
	}

	// The Collectibles drawer renders a TileView instead of hand-built rows, so the authored
	// grid, its progress line and the entry widget class are one contract: the two names must
	// bind and the tile class must be named, or the page renders the progress line over a grid
	// that never instantiates a tile.
	ExpectBoundWidget<UTileView>(*this, ShellTree, TEXT("CollectiblesGrid"));
	ExpectBoundWidget<UTextBlock>(*this, ShellTree, TEXT("CollectiblesProgressText"));
	ExpectBoundWidget<UTileView>(*this, ShellTree, TEXT("AchievementsGrid"));
	ExpectBoundWidget<UTextBlock>(*this, ShellTree, TEXT("AchievementsProgressText"));

	// The two read-model pages build their rows at runtime, so they need a box to add them to
	// and a line that says what the campaign knows. Both are optional in C++, but the shipped
	// shell is expected to provide them.
	ExpectBoundWidget<UVerticalBox>(*this, ShellTree, TEXT("RelationshipsEntries"));
	ExpectBoundWidget<UTextBlock>(*this, ShellTree, TEXT("RelationshipsProgressText"));
	ExpectBoundWidget<UVerticalBox>(*this, ShellTree, TEXT("LoreEntries"));
	ExpectBoundWidget<UTextBlock>(*this, ShellTree, TEXT("LoreProgressText"));

	UWidgetBlueprintGeneratedClass* TileClass = LoadWidgetClass(*this, TileClassPath);

	if (UTileView* CollectiblesGrid = ShellTree
		? Cast<UTileView>(ShellTree->FindWidget(TEXT("CollectiblesGrid")))
		: nullptr)
	{
		if (const FObjectPropertyBase* EntryClassProperty =
			FindFProperty<FObjectPropertyBase>(UTileView::StaticClass(), TEXT("EntryWidgetClass")))
		{
			const UClass* EntryClass =
				Cast<UClass>(EntryClassProperty->GetObjectPropertyValue_InContainer(CollectiblesGrid));
			TestNotNull(TEXT("The authored collectibles grid names an entry widget class"), EntryClass);
			TestEqual(
				TEXT("The authored collectibles grid instantiates the authored collectible tile"),
				EntryClass ? EntryClass->GetName() : FString(),
				TileClass ? TileClass->GetName() : FString());
		}
		else
		{
			AddError(TEXT("UListViewBase no longer exposes EntryWidgetClass."));
		}
	}

	// A grid renders nothing without an entry widget class, and C++ cannot repair it at
	// runtime: the shell has to name the authored tile.
	const TCHAR* AchievementTileClassPath = TEXT("/Game/TerritoryFramework/UI/WBP_AchievementTile.WBP_AchievementTile_C");
	UWidgetBlueprintGeneratedClass* AchievementTileClass = LoadWidgetClass(*this, AchievementTileClassPath);

	if (UTileView* AchievementsGrid = ShellTree
		? Cast<UTileView>(ShellTree->FindWidget(TEXT("AchievementsGrid")))
		: nullptr)
	{
		if (const FObjectPropertyBase* EntryClassProperty =
			FindFProperty<FObjectPropertyBase>(UTileView::StaticClass(), TEXT("EntryWidgetClass")))
		{
			const UClass* EntryClass =
				Cast<UClass>(EntryClassProperty->GetObjectPropertyValue_InContainer(AchievementsGrid));
			TestNotNull(TEXT("The authored achievements grid names an entry widget class"), EntryClass);
			TestEqual(
				TEXT("The authored achievements grid instantiates the authored achievement tile"),
				EntryClass ? EntryClass->GetName() : FString(),
				AchievementTileClass ? AchievementTileClass->GetName() : FString());
		}
		else
		{
			AddError(TEXT("UListViewBase no longer exposes EntryWidgetClass."));
		}
	}

	// The shell instantiates its rows from this class default, so an empty value would
	// leave the History drawer permanently blank without any compile error.
	UWidgetBlueprintGeneratedClass* RowClass = LoadWidgetClass(*this, RowClassPath);
	const UUserWidget* ShellDefaults = ShellClass ? ShellClass->GetDefaultObject<UUserWidget>() : nullptr;
	TestNotNull(TEXT("The authored shell has a class default object"), ShellDefaults);

	if (ShellDefaults)
	{
		if (const FObjectPropertyBase* RowClassProperty =
			FindFProperty<FObjectPropertyBase>(
				UTerritoryDossierWidget::StaticClass(), TEXT("RecordRowWidgetClass")))
		{
			const UClass* AuthoredRowClass =
				Cast<UClass>(RowClassProperty->GetObjectPropertyValue_InContainer(ShellDefaults));
			TestNotNull(TEXT("The authored shell names a record row widget class"), AuthoredRowClass);
			TestEqual(
				TEXT("The authored shell instantiates the authored row widget class"),
				AuthoredRowClass ? AuthoredRowClass->GetName() : FString(),
				RowClass ? RowClass->GetName() : FString());
		}
		else
		{
			AddError(TEXT("UTerritoryDossierWidget no longer exposes RecordRowWidgetClass."));
		}
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTFDossierEventCardContract,
	"TerritoryFramework.Dossier.Contract.AuthoredEventCardBindsItsBadgesAndButton",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTFDossierEventCardContract::RunTest(const FString& Parameters)
{
	using namespace TerritoryDossierWidgetAssetTests;

	UWidgetBlueprintGeneratedClass* CardClass = LoadWidgetClass(*this, CardClassPath);
	UWidgetTree* CardTree = LoadAuthoredTree(*this, CardClass);

	// Every text the row widget fills must be bindable by name, otherwise the card compiles
	// and simply never shows that field.
	ExpectBoundWidget<UTextBlock>(*this, CardTree, TEXT("HeadlineText"));
	ExpectBoundWidget<UTextBlock>(*this, CardTree, TEXT("MetaText"));
	ExpectBoundWidget<UTextBlock>(*this, CardTree, TEXT("WeightText"));
	ExpectBoundWidget<UTextBlock>(*this, CardTree, TEXT("CategoryText"));
	ExpectBoundWidget<UTextBlock>(*this, CardTree, TEXT("EntityText"));
	ExpectBoundWidget<UTextBlock>(*this, CardTree, TEXT("TimeText"));
	ExpectBoundWidget<UNarrativeCommonButtonBase>(*this, CardTree, TEXT("FocusButton"));

	if (CardClass)
	{
		const UClass* ParentClass = CardClass->GetSuperClass();
		TestEqual(
			TEXT("The authored event card derives from the Territory dossier row widget"),
			ParentClass ? ParentClass->GetName() : FString(),
			FString(UTerritoryDossierRowWidget::StaticClass()->GetName()));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTFDossierCollectibleTileContract,
	"TerritoryFramework.Dossier.Contract.AuthoredCollectibleTileBindsItsIconAndTexts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTFDossierCollectibleTileContract::RunTest(const FString& Parameters)
{
	using namespace TerritoryDossierWidgetAssetTests;

	UWidgetBlueprintGeneratedClass* TileClass = LoadWidgetClass(*this, TileClassPath);
	UWidgetTree* TileTree = LoadAuthoredTree(*this, TileClass);

	// Every field the tile widget writes must be bindable by name. A tile that binds nothing
	// still compiles and renders an empty frame for every authored collectible.
	ExpectBoundWidget<UTextBlock>(*this, TileTree, TEXT("NameText"));
	ExpectBoundWidget<UTextBlock>(*this, TileTree, TEXT("CategoryText"));
	ExpectBoundWidget<UTextBlock>(*this, TileTree, TEXT("StatusText"));
	ExpectBoundWidget<UTextBlock>(*this, TileTree, TEXT("DescriptionText"));
	ExpectBoundWidget<UImage>(*this, TileTree, TEXT("IconImage"));
	ExpectBoundWidget<UBorder>(*this, TileTree, TEXT("TileSurface"));
	ExpectBoundWidget<UBorder>(*this, TileTree, TEXT("HiddenOverlay"));

	if (TileClass)
	{
		const UClass* ParentClass = TileClass->GetSuperClass();
		TestEqual(
			TEXT("The authored collectible tile derives from the Territory collectible tile widget"),
			ParentClass ? ParentClass->GetName() : FString(),
			FString(UTerritoryCollectibleTileWidget::StaticClass()->GetName()));
	}

	return true;
}

// The achievement tile is the only surface that says what the campaign earned, so its
// bindings are part of the shipped contract rather than a styling detail.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTFDossierAchievementTileContract,
	"TerritoryFramework.Dossier.Contract.AuthoredAchievementTileBindsItsIconAndTexts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTFDossierAchievementTileContract::RunTest(const FString& Parameters)
{
	using namespace TerritoryDossierWidgetAssetTests;

	UWidgetBlueprintGeneratedClass* TileClass = LoadWidgetClass(*this,
		TEXT("/Game/TerritoryFramework/UI/WBP_AchievementTile.WBP_AchievementTile_C"));
	UWidgetTree* TileTree = LoadAuthoredTree(*this, TileClass);

	ExpectBoundWidget<UTextBlock>(*this, TileTree, TEXT("NameText"));
	ExpectBoundWidget<UTextBlock>(*this, TileTree, TEXT("StatusText"));
	ExpectBoundWidget<UTextBlock>(*this, TileTree, TEXT("DescriptionText"));
	ExpectBoundWidget<UImage>(*this, TileTree, TEXT("IconImage"));
	ExpectBoundWidget<UBorder>(*this, TileTree, TEXT("TileSurface"));
	ExpectBoundWidget<UBorder>(*this, TileTree, TEXT("LockedOverlay"));

	if (TileClass)
	{
		const UClass* ParentClass = TileClass->GetSuperClass();
		TestEqual(
			TEXT("The authored achievement tile derives from the Territory achievement tile widget"),
			ParentClass ? ParentClass->GetName() : FString(),
			FString(UTerritoryAchievementTileWidget::StaticClass()->GetName()));
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
