// Copyright (c) Territory Framework. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Core/TerritorySubjectDefinition.h"
#include "Internationalization/Text.h"
#include "UI/TerritoryRelationshipLibrary.h"

// Tests for the subject registry: the optional asset that turns the ids the campaign records
// into names a player can read.
//
// The registry is deliberately not an authority. Standing lives in
// UTerritoryRelationshipSubsystem and treaty state in UTerritoryDiplomacySubsystem; this asset
// only names the people those systems already track, and the page falls back to printing the id
// when nobody has authored one.

namespace TerritorySubjectRegistryTests
{
	/** One authored subject with the fields the tests care about. */
	static UTerritorySubjectDefinition* MakeSubject(
		const FGuid& SubjectId,
		const TCHAR* DisplayName)
	{
		// An automation test is not a UObject, so the transient package owns the fixture.
		UTerritorySubjectDefinition* Subject = NewObject<UTerritorySubjectDefinition>(GetTransientPackage());
		Subject->SubjectId = SubjectId;
		Subject->DisplayName = FText::FromString(DisplayName);
		return Subject;
	}

	/** One registry holding the given subjects in order. */
	static UTerritorySubjectRegistry* MakeRegistry(
		const TArray<UTerritorySubjectDefinition*>& Subjects)
	{
		UTerritorySubjectRegistry* Registry = NewObject<UTerritorySubjectRegistry>(GetTransientPackage());
		Registry->RegistryDisplayName = FText::FromString(TEXT("Test Registry"));

		for (UTerritorySubjectDefinition* Subject : Subjects)
		{
			if (Subject)
			{
				Registry->Subjects.Add(Subject);
			}
		}

		return Registry;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerritorySubjectRegistryResolvesNamesTest,
	"TerritoryFramework.Subjects.RegistryResolvesAuthoredNames",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritorySubjectRegistryResolvesNamesTest::RunTest(const FString& Parameters)
{
	using namespace TerritorySubjectRegistryTests;

	const FGuid CaptainId = FGuid::NewDeterministicGuid(TEXT("Subject.Captain"));
	const FGuid InformantId = FGuid::NewDeterministicGuid(TEXT("Subject.Informant"));

	UTerritorySubjectRegistry* Registry = MakeRegistry({
		MakeSubject(CaptainId, TEXT("Captain Riaz")),
		MakeSubject(InformantId, TEXT("The Informant")),
	});

	TArray<UTerritorySubjectDefinition*> Loaded;
	TestEqual(
		TEXT("The registry loads every authored subject"),
		Registry->LoadSubjects(Loaded),
		2);

	TestEqual(
		TEXT("The registry reports the same count through its pure query"),
		Registry->GetKnownSubjectCount(),
		2);

	UTerritorySubjectDefinition* Found = Registry->FindSubject(CaptainId);
	TestNotNull(TEXT("An authored id resolves to its subject"), Found);
	if (Found)
	{
		TestEqual(TEXT("The resolved subject is the authored one"), Found->DisplayName.ToString(), TEXT("Captain Riaz"));
	}

	const FGuid UnknownId = FGuid::NewDeterministicGuid(TEXT("Subject.Nobody"));
	TestNull(TEXT("An id nobody authored resolves to nothing"), Registry->FindSubject(UnknownId));
	TestNull(TEXT("The zero id resolves to nothing"), Registry->FindSubject(FGuid()));

	// A registry that names nobody is not a registry: the page must be able to tell the
	// difference between "no registry is configured" and "the registry is empty".
	UTerritorySubjectRegistry* Empty = MakeRegistry({});
	TestEqual(TEXT("An empty registry knows nobody"), Empty->GetKnownSubjectCount(), 0);

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerritorySubjectNameFallsBackToTheIdTest,
	"TerritoryFramework.Subjects.AuthoredNameWinsAndTheIdIsTheFallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritorySubjectNameFallsBackToTheIdTest::RunTest(const FString& Parameters)
{
	using namespace TerritorySubjectRegistryTests;

	const FGuid KnownId = FGuid::NewDeterministicGuid(TEXT("Subject.Known"));
	const FGuid UnknownId = FGuid::NewDeterministicGuid(TEXT("Subject.Unknown"));

	UTerritorySubjectRegistry* Registry = MakeRegistry({
		MakeSubject(KnownId, TEXT("Captain Riaz")),
	});

	TestEqual(
		TEXT("An authored name is what the page prints"),
		UTerritoryRelationshipLibrary::GetSubjectNameText(Registry, KnownId).ToString(),
		TEXT("Captain Riaz"));

	// The fallback is the same shape the page printed before the registry existed, so a project
	// that authors no registry loses no information: it keeps naming subjects by their id.
	const FString UnknownLabel = UTerritoryRelationshipLibrary::GetSubjectNameText(Registry, UnknownId).ToString();
	TestEqual(TEXT("An unknown id keeps the id-derived label"), UnknownLabel.Len(), 8);
	TestTrue(
		TEXT("The id-derived label is the compact uppercase subject id"),
		UnknownLabel == UnknownId.ToString(EGuidFormats::Digits).Left(8).ToUpper());

	const FString NoRegistryLabel = UTerritoryRelationshipLibrary::GetSubjectNameText(nullptr, KnownId).ToString();
	TestTrue(
		TEXT("Without a registry the page still names the subject"),
		!NoRegistryLabel.IsEmpty() && NoRegistryLabel != TEXT("Captain Riaz"));

	// An invalid id is not a subject; printing a zero guid would look like data rather than a
	// missing key, so the helper says so instead.
	TestEqual(
		TEXT("An invalid id is reported as 'no subject' rather than as a zero guid"),
		UTerritoryRelationshipLibrary::GetSubjectNameText(Registry, FGuid()).ToString(),
		TEXT("No subject"));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerritorySubjectRegistryDropsUnusableEntriesTest,
	"TerritoryFramework.Subjects.DuplicatesAndUnusableEntriesAreDropped",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritorySubjectRegistryDropsUnusableEntriesTest::RunTest(const FString& Parameters)
{
	using namespace TerritorySubjectRegistryTests;

	const FGuid DuplicatedId = FGuid::NewDeterministicGuid(TEXT("Subject.Duplicated"));

	UTerritorySubjectDefinition* First = MakeSubject(DuplicatedId, TEXT("First Winner"));
	UTerritorySubjectDefinition* Second = MakeSubject(DuplicatedId, TEXT("Second Loser"));
	UTerritorySubjectDefinition* WithoutId = MakeSubject(FGuid(), TEXT("Nobody"));

	UTerritorySubjectRegistry* Registry = MakeRegistry({ First, Second, WithoutId });

	TArray<UTerritorySubjectDefinition*> Loaded;
	TestEqual(
		TEXT("A duplicate id is dropped and an id-less entry is not a subject at all"),
		Registry->LoadSubjects(Loaded),
		1);

	UTerritorySubjectDefinition* Found = Registry->FindSubject(DuplicatedId);
	TestNotNull(TEXT("The surviving duplicate still resolves"), Found);
	if (Found)
	{
		TestEqual(
			TEXT("The first authored asset wins the duplicate"),
			Found->DisplayName.ToString(),
			TEXT("First Winner"));
	}

	TestNull(
		TEXT("An entry with no id cannot be looked up after all"),
		Registry->FindSubject(FGuid()));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerritorySubjectDefinitionUsabilityTest,
	"TerritoryFramework.Subjects.DefinitionUsabilityIsExplicit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritorySubjectDefinitionUsabilityTest::RunTest(const FString& Parameters)
{
	using namespace TerritorySubjectRegistryTests;

	const FGuid SubjectId = FGuid::NewDeterministicGuid(TEXT("Subject.Usability"));

	UTerritorySubjectDefinition* Complete = MakeSubject(SubjectId, TEXT("Complete"));
	UTerritorySubjectDefinition* WithoutName = MakeSubject(SubjectId, TEXT(""));
	UTerritorySubjectDefinition* WithoutId = MakeSubject(FGuid(), TEXT("Without Id"));

	TestTrue(TEXT("An id and a name make a usable subject"), Complete->IsUsable());
	TestFalse(TEXT("A subject with no name is not usable"), WithoutName->IsUsable());
	TestFalse(TEXT("A subject with no id is not usable"), WithoutId->IsUsable());

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
