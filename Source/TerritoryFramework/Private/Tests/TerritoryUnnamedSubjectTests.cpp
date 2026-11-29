// Copyright HOP TRENDY. All rights reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#include "AI/NPCDefinition.h"
#include "Core/TerritoryEvidenceTags.h"
#include "Core/TerritorySubjectDefinition.h"
#include "Core/TerritorySubjectLibrary.h"
#include "NativeGameplayTags.h"
#include "Subsystems/TerritoryEvidenceLedgerSubsystem.h"
#include "Subsystems/TerritoryRelationshipSubsystem.h"
#include "UI/TerritoryRelationshipLibrary.h"
#include "UI/TerritoryRelationshipTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace TerritoryUnnamedSubjectTests
{
	UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_UnnamedGuardKilled, "Territory.Evidence.Test.GuardKilled");

	/** A started world with the ledger and the relationship authority, and the fact-writing helper. */
	struct FFixture
	{
		UWorld* World = nullptr;
		FWorldContext* Context = nullptr;
		UTerritoryEvidenceLedgerSubsystem* Ledger = nullptr;
		UTerritoryRelationshipSubsystem* Relationships = nullptr;

		bool Create()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			if (!World)
			{
				return false;
			}

			FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
			WorldContext.SetCurrentWorld(World);
			Context = &WorldContext;

			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();

			Ledger = World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>();
			Relationships = World->GetSubsystem<UTerritoryRelationshipSubsystem>();
			return Ledger != nullptr && Relationships != nullptr;
		}

		void Destroy()
		{
			if (World)
			{
				GEngine->DestroyWorldContext(World);
				World->DestroyWorld(false);
				World = nullptr;
			}
		}

		bool RecordFact(const FGuid& SubjectId, const FGameplayTag& EvidenceTag, double GameTimeSeconds)
		{
			if (!Ledger || !SubjectId.IsValid())
			{
				return false;
			}

			FTerritoryEvidenceRecord Record;
			Record.EvidenceTag = EvidenceTag;
			Record.SubjectId = SubjectId;
			Record.ContextId = UTerritoryEvidenceLedgerSubsystem::MakeEvidenceContextId(
				FString::Printf(TEXT("UnnamedPolicy|%s|%.2f"),
					*SubjectId.ToString(EGuidFormats::Digits), GameTimeSeconds));
			Record.Weight = 5;
			Record.GameTimeSeconds = GameTimeSeconds;
			return Ledger->RecordEvidenceRecord(Record).bSuccess;
		}
	};

	UTerritorySubjectDefinition* MakeSubject(UObject* Outer, const FGuid& SubjectId, const FString& DisplayName,
		UNPCDefinition* Profile = nullptr)
	{
		UTerritorySubjectDefinition* Subject = NewObject<UTerritorySubjectDefinition>(Outer);
		Subject->SubjectId = SubjectId;
		Subject->DisplayName = FText::FromString(DisplayName);
		if (Profile)
		{
			Subject->NPCProfile = Profile;
		}
		return Subject;
	}

	UTerritorySubjectRegistry* MakeRegistry(UObject* Outer, const TArray<UTerritorySubjectDefinition*>& Subjects)
	{
		UTerritorySubjectRegistry* Registry = NewObject<UTerritorySubjectRegistry>(Outer);
		for (UTerritorySubjectDefinition* Subject : Subjects)
		{
			Registry->Subjects.Add(Subject);
		}
		return Registry;
	}

	int32 CountRows(const TArray<FTerritoryRelationshipSubjectView>& Rows, bool bAuthored, int32* OutRolledUpPeople = nullptr)
	{
		int32 Count = 0;
		for (const FTerritoryRelationshipSubjectView& Row : Rows)
		{
			if (Row.bAuthored == bAuthored)
			{
				++Count;
				if (OutRolledUpPeople && Row.bRolledUp)
				{
					*OutRolledUpPeople += Row.RolledUpSubjectCount;
				}
			}
		}
		return Count;
	}
}

/**
 * The directory a designer sees after a guard skirmish: people the campaign authored stay people,
 * and the sixteen guards nobody named are one line, or nothing at all.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryUnnamedSubjectPolicyTest,
	"TerritoryFramework.Subjects.Policy.HidesUnnamedPeopleByDefault",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryUnnamedSubjectPolicyTest::RunTest(const FString& Parameters)
{
	TerritoryUnnamedSubjectTests::FFixture Fixture;
	if (!TestTrue(TEXT("A world with the ledger and the relationship authority starts"), Fixture.Create()))
	{
		return false;
	}

	const FGuid AuthoredId = FGuid::NewDeterministicGuid(TEXT("UnnamedPolicy.Authored"));
	const FGuid StrangerId = FGuid::NewDeterministicGuid(TEXT("UnnamedPolicy.Stranger"));
	UTerritorySubjectRegistry* Registry = TerritoryUnnamedSubjectTests::MakeRegistry(GetTransientPackage(),
		{ TerritoryUnnamedSubjectTests::MakeSubject(GetTransientPackage(), AuthoredId, TEXT("Captain Riaz")) });
	UTerritorySubjectLibrary::SetSubjectRegistryOverride(Registry);

	TestTrue(TEXT("The authored person's fact is recorded"), Fixture.RecordFact(AuthoredId,
		TerritoryEvidenceTags::GuardKilled.GetTag(), 10.0));
	TestTrue(TEXT("The stranger's fact is recorded"), Fixture.RecordFact(StrangerId,
		TerritoryEvidenceTags::GuardKilled.GetTag(), 11.0));

	const TArray<FTerritoryRelationshipSubjectView> Hidden = UTerritoryRelationshipLibrary::BuildSubjectRowsForPolicy(Fixture.World, ETerritoryUnnamedSubjectPolicy::Hide);
	TestEqual(TEXT("Hide lists only the person the campaign authored"),
		TerritoryUnnamedSubjectTests::CountRows(Hidden, true), 1);
	TestEqual(TEXT("Hide lists no unnamed row"), Hidden.Num(), 1);
	TestEqual(TEXT("The named row resolves the authored name"), Hidden[0].SubjectName.ToString(),
		FString(TEXT("Captain Riaz")));

	const TArray<FTerritoryRelationshipSubjectView> All = UTerritoryRelationshipLibrary::BuildSubjectRowsForPolicy(Fixture.World, ETerritoryUnnamedSubjectPolicy::ShowAll);
	TestEqual(TEXT("ShowAll lists both people"), All.Num(), 2);
	TestEqual(TEXT("ShowAll still classifies the stranger as unnamed"),
		TerritoryUnnamedSubjectTests::CountRows(All, false), 1);

	const TArray<FTerritoryRelationshipSubjectView> Rolled = UTerritoryRelationshipLibrary::BuildSubjectRowsForPolicy(Fixture.World, ETerritoryUnnamedSubjectPolicy::RollUp);
	TestEqual(TEXT("RollUp keeps one row per unnamed person when their facts differ in kind only by subject"),
		Rolled.Num(), 2);
	int32 RolledPeople = 0;
	const int32 RolledRows = TerritoryUnnamedSubjectTests::CountRows(Rolled, false, &RolledPeople);
	TestEqual(TEXT("RollUp collapses the unnamed people into one row"), RolledRows, 1);
	TestEqual(TEXT("The rolled-up row counts the people it stands for"), RolledPeople, 1);

	for (const FTerritoryRelationshipSubjectView& Row : Rolled)
	{
		if (Row.bRolledUp)
		{
			TestFalse(TEXT("A rolled-up row cannot pretend to be one person's id"), Row.SubjectId.IsValid());
			TestFalse(TEXT("A rolled-up row cannot pretend to have one relationship"), Row.bStandingKnown);
			TestTrue(TEXT("A rolled-up row says how many people it stands for"), Row.SubjectName.ToString().Contains(TEXT("unnamed people")));
		}
	}

	UTerritorySubjectLibrary::SetSubjectRegistryOverride(nullptr);
	Fixture.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryUnnamedRollUpTest,
	"TerritoryFramework.Subjects.Policy.RollsUpRecurringUnnamedPeople",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryUnnamedRollUpTest::RunTest(const FString& Parameters)
{
	TerritoryUnnamedSubjectTests::FFixture Fixture;
	if (!TestTrue(TEXT("A world starts"), Fixture.Create()))
	{
		return false;
	}

	UTerritorySubjectLibrary::SetSubjectRegistryOverride(
		TerritoryUnnamedSubjectTests::MakeRegistry(GetTransientPackage(), {}));

	// What a district fight actually leaves behind: one fact per guard, each with its own actor id.
	const FGameplayTag GuardKilled = TerritoryEvidenceTags::GuardKilled.GetTag();
	for (int32 Index = 0; Index < 16; ++Index)
	{
		Fixture.RecordFact(FGuid::NewDeterministicGuid(FString::Printf(TEXT("UnnamedPolicy.Guard%d"), Index)),
			GuardKilled, 20.0 + Index);
	}

	const TArray<FTerritoryRelationshipSubjectView> Rolled = UTerritoryRelationshipLibrary::BuildSubjectRowsForPolicy(Fixture.World, ETerritoryUnnamedSubjectPolicy::RollUp);
	TestEqual(TEXT("Sixteen guards nobody named are one row"), Rolled.Num(), 1);
	if (Rolled.Num() == 1)
	{
		TestTrue(TEXT("The single row is a roll-up"), Rolled[0].bRolledUp);
		TestEqual(TEXT("The roll-up counts every guard"), Rolled[0].RolledUpSubjectCount, 16);
		TestEqual(TEXT("The roll-up carries their combined facts"), Rolled[0].FactCount, 16);
	}

	const TArray<FTerritoryRelationshipSubjectView> Hidden = UTerritoryRelationshipLibrary::BuildSubjectRowsForPolicy(Fixture.World, ETerritoryUnnamedSubjectPolicy::Hide);
	TestEqual(TEXT("Hide draws nothing for a fight nobody was named in"), Hidden.Num(), 0);

	const TArray<FTerritoryRelationshipSubjectView> All = UTerritoryRelationshipLibrary::BuildSubjectRowsForPolicy(Fixture.World, ETerritoryUnnamedSubjectPolicy::ShowAll);
	TestEqual(TEXT("ShowAll keeps every guard visible for debugging"), All.Num(), 16);

	UTerritorySubjectLibrary::SetSubjectRegistryOverride(nullptr);
	Fixture.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryUnnamedSummaryTest,
	"TerritoryFramework.Subjects.Policy.CountsNamedAndUnnamedPeople",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryUnnamedSummaryTest::RunTest(const FString& Parameters)
{
	TerritoryUnnamedSubjectTests::FFixture Fixture;
	if (!TestTrue(TEXT("A world starts"), Fixture.Create()))
	{
		return false;
	}

	const FGuid AuthoredId = FGuid::NewDeterministicGuid(TEXT("UnnamedPolicy.Summary.Authored"));
	UTerritorySubjectLibrary::SetSubjectRegistryOverride(TerritoryUnnamedSubjectTests::MakeRegistry(
		GetTransientPackage(), { TerritoryUnnamedSubjectTests::MakeSubject(GetTransientPackage(), AuthoredId,
			TEXT("Hashir")) }));

	Fixture.RecordFact(AuthoredId, TerritoryEvidenceTags::GuardKilled.GetTag(), 30.0);
	Fixture.RecordFact(FGuid::NewDeterministicGuid(TEXT("UnnamedPolicy.Summary.GuardA")),
		TerritoryEvidenceTags::GuardKilled.GetTag(), 31.0);
	Fixture.RecordFact(FGuid::NewDeterministicGuid(TEXT("UnnamedPolicy.Summary.GuardB")),
		TerritoryEvidenceTags::GuardKilled.GetTag(), 32.0);

	const FTerritoryRelationshipDirectorySummary Hidden = UTerritoryRelationshipLibrary::BuildDirectorySummaryForPolicy(Fixture.World, ETerritoryUnnamedSubjectPolicy::Hide);
	TestTrue(TEXT("The summary is known once the ledger is ready"), Hidden.bKnown);
	TestEqual(TEXT("Hide still knows three people were met"), Hidden.KnownCount, 3);
	TestEqual(TEXT("One of them was authored"), Hidden.NamedCount, 1);
	TestEqual(TEXT("Two of them were not"), Hidden.UnnamedCount, 2);

	const FTerritoryRelationshipDirectorySummary All = UTerritoryRelationshipLibrary::BuildDirectorySummaryForPolicy(Fixture.World, ETerritoryUnnamedSubjectPolicy::ShowAll);
	TestEqual(TEXT("ShowAll knows the same people"), All.KnownCount, 3);
	TestEqual(TEXT("The named split does not depend on the policy"), All.NamedCount, 1);
	TestEqual(TEXT("The unnamed split does not depend on the policy either"), All.UnnamedCount, 2);

	UTerritorySubjectLibrary::SetSubjectRegistryOverride(nullptr);
	Fixture.Destroy();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritorySubjectIdentityTest,
	"TerritoryFramework.Subjects.Identity.ResolvesTheIdForAProfile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritorySubjectIdentityTest::RunTest(const FString& Parameters)
{
	UNPCDefinition* HashirProfile = NewObject<UNPCDefinition>(GetTransientPackage());
	UNPCDefinition* SomeoneElse = NewObject<UNPCDefinition>(GetTransientPackage());

	const FGuid AuthoredId = FGuid::NewDeterministicGuid(TEXT("UnnamedPolicy.Identity.Hashir"));
	UTerritorySubjectRegistry* Registry = TerritoryUnnamedSubjectTests::MakeRegistry(GetTransientPackage(),
		{ TerritoryUnnamedSubjectTests::MakeSubject(GetTransientPackage(), AuthoredId, TEXT("Hashir"), HashirProfile) });
	UTerritorySubjectLibrary::SetSubjectRegistryOverride(Registry);

	TestEqual(TEXT("The profile resolves to the authored subject id"),
		Registry->ResolveSubjectIdForProfile(HashirProfile), AuthoredId);
	TestTrue(TEXT("The reverse lookup finds the same person"),
		Registry->FindSubjectByProfile(HashirProfile) == Registry->Subjects[0].Get());
	TestFalse(TEXT("A profile nobody authored resolves to no id"),
		Registry->ResolveSubjectIdForProfile(SomeoneElse).IsValid());
	TestNull(TEXT("A profile nobody authored has no subject"),
		static_cast<UObject*>(Registry->FindSubjectByProfile(SomeoneElse)));
	TestTrue(TEXT("An authored id is recognised"),
		UTerritorySubjectLibrary::IsAuthoredSubject(nullptr, AuthoredId));
	TestFalse(TEXT("A guard's id is not"),
		UTerritorySubjectLibrary::IsAuthoredSubject(nullptr, FGuid::NewDeterministicGuid(TEXT("UnnamedPolicy.Identity.Guard"))));

	// A non-NPC actor has no profile and therefore no authored subject: the honest answer, not a guess.
	AActor* PlainActor = NewObject<AActor>(GetTransientPackage());
	TestFalse(TEXT("A plain actor resolves to no authored subject"),
		UTerritorySubjectLibrary::ResolveAuthoredSubjectId(nullptr, PlainActor).IsValid());
	TestFalse(TEXT("A null actor resolves to no authored subject"),
		UTerritorySubjectLibrary::ResolveAuthoredSubjectId(nullptr, nullptr).IsValid());

	UTerritorySubjectLibrary::SetSubjectRegistryOverride(nullptr);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
