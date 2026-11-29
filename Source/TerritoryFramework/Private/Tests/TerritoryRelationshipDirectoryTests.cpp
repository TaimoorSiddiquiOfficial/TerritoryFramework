// Copyright HOP TRENDY. All rights reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#include "UI/TerritoryDossierWidget.h"
#include "UI/TerritoryRelationshipCardWidget.h"
#include "UI/TerritoryRelationshipLibrary.h"
#include "UI/TerritoryRelationshipTypes.h"

#include "Tests/TerritoryRelationshipProbeObject.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace TerritoryRelationshipDirectoryTests
{
	FTerritoryRelationshipSubjectView MakeSubject(const FGuid& SubjectId, int32 Standing, FText Name)
	{
		FTerritoryRelationshipSubjectView View;
		View.SubjectId = SubjectId;
		View.Standing = Standing;
		View.Band = ETerritoryRelationshipBand::Friendly;
		View.SubjectName = Name;
		View.bStandingKnown = true;
		return View;
	}
}

/**
 * The virtualized directory path and the portrait request, both of which the audit called out:
 * the cards must be drivable by a recycling list, and a portrait must not be loaded on the game
 * thread while the player scrolls.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRelationshipCardItemTest,
	"TerritoryFramework.Relationships.Directory.CardItemCarriesTheRow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryRelationshipCardItemTest::RunTest(const FString& Parameters)
{
	const FGuid SubjectId = FGuid::NewDeterministicGuid(TEXT("Directory.CardItem"));
	const FTerritoryRelationshipSubjectView Row =
		TerritoryRelationshipDirectoryTests::MakeSubject(SubjectId, 42, FText::FromString(TEXT("Captain Riaz")));

	UTerritoryRelationshipCardObject* Item = NewObject<UTerritoryRelationshipCardObject>(GetTransientPackage());
	TestNotNull(TEXT("A list item can be created for the directory"), Item);
	Item->SetRelationshipView(Row);

	const FTerritoryRelationshipSubjectView& ReadBack = Item->GetRelationshipView();
	TestTrue(TEXT("The item hands the row back to the entry widget"),
		ReadBack.SubjectId == SubjectId && ReadBack.Standing == 42);
	TestEqual(TEXT("The name travels with the row"), ReadBack.SubjectName.ToString(), FString(TEXT("Captain Riaz")));
	TestTrue(TEXT("An item nobody filled reports an invalid subject rather than a borrowed one"),
		NewObject<UTerritoryRelationshipCardObject>(GetTransientPackage())->GetRelationshipView().SubjectId.IsValid() == false);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRelationshipCardEntryTest,
	"TerritoryFramework.Relationships.Directory.CardEntryClearsOnAnEmptyItem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryRelationshipCardEntryTest::RunTest(const FString& Parameters)
{
	const FGuid SubjectId = FGuid::NewDeterministicGuid(TEXT("Directory.CardEntry"));

	// A card with no authored widget tree: every binding is optional, so RefreshCard only formats.
	UTerritoryRelationshipCardWidget* Card = NewObject<UTerritoryRelationshipCardWidget>(GetTransientPackage());
	TestNotNull(TEXT("A card can be built for the test"), Card);

	Card->InitializeRelationshipCard(
		TerritoryRelationshipDirectoryTests::MakeSubject(SubjectId, 42, FText::FromString(TEXT("Captain Riaz"))));
	TestTrue(TEXT("The card holds the row it was initialised with"),
		Card->GetRelationshipCard().SubjectId == SubjectId && Card->GetRelationshipCard().Standing == 42);

	// A recycling list calls this with no item when a slot is empty; the card must not keep
	// showing the person it previously stood for.
	Card->NativeOnListItemObjectSet(nullptr);
	TestFalse(TEXT("An empty list item clears the card's subject"),
		Card->GetRelationshipCard().SubjectId.IsValid());
	TestEqual(TEXT("An empty list item clears the standing too"), Card->GetRelationshipCard().Standing, 0);

	// A real item sets it again, which is the other half of recycling a card for a new person.
	UTerritoryRelationshipCardObject* Item = NewObject<UTerritoryRelationshipCardObject>(GetTransientPackage());
	const FGuid OtherId = FGuid::NewDeterministicGuid(TEXT("Directory.CardEntry.Other"));
	Item->SetRelationshipView(
		TerritoryRelationshipDirectoryTests::MakeSubject(OtherId, -20, FText::FromString(TEXT("The Informant"))));
	Card->NativeOnListItemObjectSet(Item);
	TestTrue(TEXT("A recycled card shows the person the new item carries"),
		Card->GetRelationshipCard().SubjectId == OtherId && Card->GetRelationshipCard().Standing == -20);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRelationshipPortraitRequestTest,
	"TerritoryFramework.Relationships.Directory.PortraitLookupStaysSoft",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryRelationshipPortraitRequestTest::RunTest(const FString& Parameters)
{
	// The lookup answers with a reference, never with a loaded texture: the card decides when the
	// bytes are wanted, and it asks the streamable manager for them off the game thread's back.
	const TSoftObjectPtr<UTexture2D> Unknown = UTerritoryRelationshipLibrary::GetSubjectPortrait(
		nullptr, FGuid::NewDeterministicGuid(TEXT("Directory.Portrait.Unknown")));
	TestTrue(TEXT("A subject nobody authored answers with an empty reference"), Unknown.IsNull());
	TestNull(TEXT("The lookup does not resolve a texture for an unknown subject"), Unknown.Get());

	const TSoftObjectPtr<UTexture2D> ZeroId = UTerritoryRelationshipLibrary::GetSubjectPortrait(nullptr, FGuid());
	TestTrue(TEXT("The zero id answers with an empty reference as well"), ZeroId.IsNull());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRelationshipCardClickTest,
	"TerritoryFramework.Relationships.Directory.CardClickReachesTheListener",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryRelationshipCardClickTest::RunTest(const FString& Parameters)
{
	// Regression guard for the reported defect: a card the virtualized directory drew did nothing
	// when the player clicked it, because the list owns those entry widgets and the click was only
	// bound on the wrap box path. Whoever binds the delegate must hear the choice.
	FTerritoryRelationshipSubjectView Row;
	Row.SubjectId = FGuid::NewDeterministicGuid(TEXT("Directory.CardClick.Subject"));
	Row.SubjectName = FText::FromString(TEXT("Captain Riaz"));
	Row.BandText = FText::FromString(TEXT("Friendly"));
	Row.Standing = 25;

	UTerritoryRelationshipCardObject* Item = NewObject<UTerritoryRelationshipCardObject>(GetTransientPackage());
	Item->SetRelationshipView(Row);
	TestTrue(TEXT("The list item carries the row it stands for"),
		Item->GetRelationshipView().SubjectId == Row.SubjectId);

	// The delegate is dynamic, so the listener has to be a UObject with a matching UFUNCTION.
	UTerritoryRelationshipProbeObject* Probe = NewObject<UTerritoryRelationshipProbeObject>(GetTransientPackage());
	UTerritoryRelationshipCardWidget* Card = NewObject<UTerritoryRelationshipCardWidget>(GetTransientPackage());
	Card->OnRelationshipSelected.AddDynamic(Probe, &UTerritoryRelationshipProbeObject::HandleRelationshipSelected);

	Card->InitializeRelationshipCard(Item->GetRelationshipView());
	TestTrue(TEXT("The card remembers the row it was given"),
		Card->GetRelationshipCard().SubjectId == Row.SubjectId);

	Card->RequestRelationshipSelection();

	TestEqual(TEXT("One click publishes one selection"), Probe->SelectionCount, 1);
	TestTrue(TEXT("The click publishes the row's subject"), Probe->LastSubject == Row.SubjectId);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRelationshipCardHandlerReflectionTest,
	"TerritoryFramework.Relationships.Directory.CardSelectionHandlerIsReflected",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerritoryRelationshipCardHandlerReflectionTest::RunTest(const FString& Parameters)
{
	// The card reports through a dynamic multicast delegate. Those only accept reflected functions, so a handler
	// declared without UFUNCTION() binds nothing, raises an ensure on every click, and leaves the panel shut.
	// Asserting the reflection contract here is what keeps that from coming back silently.
	const UClass* DossierClass = UTerritoryDossierWidget::StaticClass();
	TestNotNull(TEXT("The dossier widget class is available"), DossierClass);
	if (!DossierClass)
	{
		return false;
	}

	const UFunction* Handler = DossierClass->FindFunctionByName(FName(TEXT("HandleRelationshipCardSelected")));
	TestNotNull(TEXT("The dossier exposes HandleRelationshipCardSelected as a UFunction"), Handler);
	if (Handler)
	{
		TestEqual(TEXT("The handler takes exactly one parameter"), static_cast<int32>(Handler->NumParms), 1);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
