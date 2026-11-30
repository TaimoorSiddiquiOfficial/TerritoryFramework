// Copyright (c) TerritoryFramework. All Rights Reserved.

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Blueprint/WidgetBlueprintGeneratedClass.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/ProgressBar.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/Widget.h"
#include "Misc/AutomationTest.h"
#include "UI/TerritoryRelationshipDetailWidget.h"
#include "UI/TerritoryDossierWidget.h"
#include "Widgets/NarrativeCommonButtonBase.h"

/**
 * The authored contract of the relationship detail page.
 *
 * The page binds its widgets with BindWidgetOptional, which means a wrong name or a wrong class
 * is silent at runtime: the widget compiles, the binding never resolves, and the row simply
 * draws nothing. These tests read the authored tree back off the widget class and pin the whole
 * contract, including the one structural rule the layout depends on - the reading region is a
 * ScrollBox in a Fill slot, so it scrolls instead of squeezing its rows into each other.
 */
namespace TerritoryRelationshipDetailAssetTests
{
	static const TCHAR* PageClassPath =
		TEXT("/Game/TerritoryFramework/UI/WBP_RelationshipDetailPanel.WBP_RelationshipDetailPanel_C");
	static const TCHAR* ShellClassPath =
		TEXT("/Game/TerritoryFramework/UI/WBP_HopDossier.WBP_HopDossier_C");

	UWidgetBlueprintGeneratedClass* LoadWidgetClass(FAutomationTestBase& Test, const TCHAR* ClassPath)
	{
		UWidgetBlueprintGeneratedClass* WidgetClass =
			LoadObject<UWidgetBlueprintGeneratedClass>(nullptr, ClassPath);
		Test.TestNotNull(FString::Printf(TEXT("widget class %s loads"), ClassPath), WidgetClass);
		return WidgetClass;
	}

	UWidgetTree* LoadTree(FAutomationTestBase& Test, const TCHAR* ClassPath)
	{
		UWidgetBlueprintGeneratedClass* WidgetClass = LoadWidgetClass(Test, ClassPath);
		if (!WidgetClass)
		{
			return nullptr;
		}
		UWidgetTree* Tree = WidgetClass->GetWidgetTreeArchetype();
		Test.TestNotNull(FString::Printf(TEXT("widget tree for %s"), ClassPath), Tree);
		return Tree;
	}

	template <typename TWidget>
	TWidget* FindAs(FAutomationTestBase& Test, UWidgetTree* Tree, const TCHAR* Name)
	{
		if (!Tree)
		{
			return nullptr;
		}
		TWidget* Found = Cast<TWidget>(Tree->FindWidget(FName(Name)));
		Test.TestNotNull(FString::Printf(TEXT("authored widget %s exists as %s"), Name, *TWidget::StaticClass()->GetName()), Found);
		return Found;
	}

	/** True when Child sits anywhere below Parent in the authored hierarchy. */
	bool IsDescendantOf(const UWidget* Child, const UWidget* Parent)
	{
		for (const UWidget* Walk = Child ? Child->GetParent() : nullptr; Walk; Walk = Walk->GetParent())
		{
			if (Walk == Parent)
			{
				return true;
			}
		}
		return false;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTFRelationshipDetailPageContractTest,
	"TerritoryFramework.Dossier.Contract.RelationshipDetailPanelBindsEveryWidgetItReads",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTFRelationshipDetailPageContractTest::RunTest(const FString& Parameters)
{
	using namespace TerritoryRelationshipDetailAssetTests;

	UWidgetBlueprintGeneratedClass* PageClass = LoadWidgetClass(*this, PageClassPath);
	if (!PageClass)
	{
		return false;
	}

	TestTrue(TEXT("the page derives from the relationship detail widget"),
		PageClass->GetSuperClass() != nullptr
			&& PageClass->IsChildOf(UTerritoryRelationshipDetailWidget::StaticClass()));

	UWidgetTree* Tree = LoadTree(*this, PageClassPath);
	if (!Tree)
	{
		return false;
	}

	// Identity: what the player reads first.
	FindAs<UImage>(*this, Tree, TEXT("Portrait"));
	FindAs<UTextBlock>(*this, Tree, TEXT("NameText"));
	FindAs<UTextBlock>(*this, Tree, TEXT("RoleText"));
	FindAs<UTextBlock>(*this, Tree, TEXT("StoryText"));
	FindAs<UBorder>(*this, Tree, TEXT("StatusPill"));
	FindAs<UImage>(*this, Tree, TEXT("StatusIcon"));
	FindAs<UTextBlock>(*this, Tree, TEXT("StatusText"));

	// The reading region and the sections it holds.
	FindAs<UProgressBar>(*this, Tree, TEXT("StandingBar"));
	FindAs<UTextBlock>(*this, Tree, TEXT("StandingText"));
	FindAs<UVerticalBox>(*this, Tree, TEXT("DimensionsBox"));
	FindAs<UTextBlock>(*this, Tree, TEXT("FactionCaptionText"));
	FindAs<UImage>(*this, Tree, TEXT("FactionIcon"));
	FindAs<UTextBlock>(*this, Tree, TEXT("FactionText"));
	FindAs<UTextBlock>(*this, Tree, TEXT("LastCaptionText"));
	FindAs<UTextBlock>(*this, Tree, TEXT("LastText"));
	FindAs<UTextBlock>(*this, Tree, TEXT("LastTimeText"));
	FindAs<UVerticalBox>(*this, Tree, TEXT("MemoriesPanel"));
	FindAs<UTextBlock>(*this, Tree, TEXT("MemoriesHeaderText"));
	FindAs<UVerticalBox>(*this, Tree, TEXT("MemoriesBox"));
	FindAs<UTextBlock>(*this, Tree, TEXT("MemoriesEmptyText"));
	FindAs<UVerticalBox>(*this, Tree, TEXT("ConsequencesPanel"));
	FindAs<UTextBlock>(*this, Tree, TEXT("ConsequencesHeaderText"));
	FindAs<UVerticalBox>(*this, Tree, TEXT("ConsequencesBox"));
	FindAs<UTextBlock>(*this, Tree, TEXT("ConsequencesEmptyText"));
	FindAs<UScrollBox>(*this, Tree, TEXT("DetailScroll"));
	FindAs<UVerticalBox>(*this, Tree, TEXT("DetailSectionsBox"));
	FindAs<UHorizontalBox>(*this, Tree, TEXT("DetailSectionsRow"));
	// The page is filled by selecting a person in the directory, so no Back control is authored
	// (the layout guide asks for it to be gone). Look it up without asserting it exists.
	(void)Tree->FindWidget(TEXT("BackButton"));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTFRelationshipDetailScrollContractTest,
	"TerritoryFramework.Dossier.Contract.RelationshipDetailPageScrollsInsideABoundedSlot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTFRelationshipDetailScrollContractTest::RunTest(const FString& Parameters)
{
	using namespace TerritoryRelationshipDetailAssetTests;

	UWidgetTree* Tree = LoadTree(*this, PageClassPath);
	if (!Tree)
	{
		return false;
	}

	UScrollBox* Scroll = FindAs<UScrollBox>(*this, Tree, TEXT("DetailScroll"));
	UVerticalBox* Sections = FindAs<UVerticalBox>(*this, Tree, TEXT("DetailSectionsBox"));
	UNarrativeCommonButtonBase* Back = Cast<UNarrativeCommonButtonBase>(Tree->FindWidget(TEXT("BackButton")));
	if (!Scroll || !Sections)
	{
		return false;
	}

	// The scroll box owns the reading content: without this, "scrollable" is a claim, not a structure.
	TestTrue(TEXT("the sections live inside the scroll box"), IsDescendantOf(Sections, Scroll));

	// Fill is what gives it a bounded height. An Automatic slot lets the content push the panel
	// open instead, which is exactly how the rows ended up printed over each other.
	if (const UVerticalBoxSlot* ScrollSlot = Cast<UVerticalBoxSlot>(Scroll->Slot))
	{
		TestTrue(TEXT("the scroll box is given a Fill slot rather than an automatic one"),
			ScrollSlot->GetSize().SizeRule == ESlateSizeRule::Fill);
	}
	else
	{
		AddError(TEXT("the scroll box is not in a vertical box slot, so nothing bounds its height"));
	}

	// If a page chooses to author a Back control, it must never scroll away with the content.
	// It is optional: the directory + page pair is meant to be read side by side.
	if (Back)
	{
		TestFalse(TEXT("the Back button sits outside the scrolling region"), IsDescendantOf(Back, Scroll));
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTFRelationshipDetailSingleImplementationTest,
	"TerritoryFramework.Dossier.Contract.OnlyOneRelationshipDetailImplementationIsAuthored",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTFRelationshipDetailSingleImplementationTest::RunTest(const FString& Parameters)
{
	using namespace TerritoryRelationshipDetailAssetTests;

	UWidgetTree* ShellTree = LoadTree(*this, ShellClassPath);
	if (!ShellTree)
	{
		return false;
	}

	// The shell used to carry a whole second detail column next to the page. Both painted the
	// same person, which is how a page ends up looking like two pages arguing. The legacy nodes
	// are gone from the authored tree on purpose; this test keeps them gone.
	const TCHAR* LegacyNames[] = {
		TEXT("RelDetailDimensionsBox"),
		TEXT("RelDetailMemoriesBox"),
		TEXT("RelDetailConsequencesBox"),
		TEXT("RelDetailStandingRow"),
		TEXT("RelAsideInlineRow"),
		TEXT("Btn_RelDetailBack"),
	};

	for (const TCHAR* Name : LegacyNames)
	{
		TestNull(FString::Printf(TEXT("legacy node %s is no longer authored in the shell"), Name),
			ShellTree->FindWidget(FName(Name)));
	}

	// The host the page is placed into still exists, or the page would have nowhere to live.
	TestNotNull(TEXT("the shell still authors the stack the detail page is placed into"),
		ShellTree->FindWidget(TEXT("RelationshipsDetailStack")));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
