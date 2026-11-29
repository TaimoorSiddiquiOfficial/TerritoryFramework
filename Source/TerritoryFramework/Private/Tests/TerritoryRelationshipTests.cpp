// Copyright HOP TRENDY. All rights reserved.

#include "UI/TerritoryRelationshipLibrary.h"

#include "Core/TerritoryEvidenceTypes.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Subsystems/TerritoryDiplomacySubsystem.h"
#include "Subsystems/TerritoryEvidenceLedgerSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace TerritoryRelationshipTests
{
	/**
	 * The page reads two subsystems, and both only become readable once the world has
	 * begun play: the ledger marks itself ready there, which is also when it starts
	 * accepting facts. A world that skipped BeginPlay would make the page look broken
	 * rather than empty.
	 */
	UWorld* CreateStartedWorld(bool bAsClient)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!World)
		{
			return nullptr;
		}

		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);

		if (bAsClient)
		{
			World->NextURL = TEXT("127.0.0.1:7777");
		}

		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();
		return World;
	}

	void DestroyStartedWorld(UWorld* World)
	{
		if (!World)
		{
			return;
		}

		if (GEngine)
		{
			GEngine->DestroyWorldContext(World);
		}
		World->DestroyWorld(false);
	}

	/** One fact, recorded exactly the way a producer does. */
	void RecordFact(UWorld* World, const FGameplayTag& EvidenceTag, const FGameplayTag& Faction,
		const FGameplayTag& Territory, const FGuid& Subject, double GameTime)
	{
		if (UTerritoryEvidenceLedgerSubsystem* Ledger = World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>())
		{
			FTerritoryEvidenceRecord Record;
			Record.EvidenceTag = EvidenceTag;
			Record.InstigatorFaction = Faction;
			Record.SourceTerritory = Territory;
			Record.SubjectId = Subject;
			Record.ContextId = UTerritoryEvidenceLedgerSubsystem::MakeEvidenceContextId(
				FString::Printf(TEXT("RelationshipTest|%s|%.1f"), *EvidenceTag.ToString(), GameTime));
			Record.Weight = 10;
			Record.GameTimeSeconds = GameTime;
			Ledger->RecordEvidenceRecord(Record);
		}
	}
}

/** Faction rows and subject rows both come from state some other system owns. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRelationshipRowsTest,
	"TerritoryFramework.Relationships.Behavior.FactionsAndSubjectsComeFromRecordedState",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryRelationshipRowsTest::RunTest(const FString& Parameters)
{
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(false);
	if (!TestNotNull(TEXT("A started world can be created"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World); };

	const FGameplayTag Heroes = FGameplayTag::RequestGameplayTag(TEXT("Narrative.Factions.Heroes"));
	const FGameplayTag Bandits = FGameplayTag::RequestGameplayTag(TEXT("Narrative.Factions.Bandits"));
	const FGameplayTag MarketSquare = FGameplayTag::RequestGameplayTag(TEXT("Territory.HavenReach.MarketSquare"));
	const FGameplayTag GuardKilled = FGameplayTag::RequestGameplayTag(TEXT("Territory.Evidence.Combat.GuardKilled"));
	const FGameplayTag CaptureCommitted = FGameplayTag::RequestGameplayTag(TEXT("Territory.Evidence.Capture.Committed"));
	const FGameplayTag StealthExposed = FGameplayTag::RequestGameplayTag(TEXT("Territory.Evidence.Stealth.Exposed"));
	if (!TestTrue(TEXT("The fixture tags exist"),
		Heroes.IsValid() && Bandits.IsValid() && MarketSquare.IsValid()
			&& GuardKilled.IsValid() && CaptureCommitted.IsValid() && StealthExposed.IsValid()))
	{
		return false;
	}

	const FGuid GuardId = FGuid::NewGuid();
	const FGuid OtherSubjectId = FGuid::NewGuid();
	TerritoryRelationshipTests::RecordFact(World, GuardKilled, Bandits, MarketSquare, GuardId, 100.0);
	TerritoryRelationshipTests::RecordFact(World, GuardKilled, Bandits, MarketSquare, GuardId, 140.0);
	// One fact the campaign could not attribute to anybody: it must be counted, not blamed.
	TerritoryRelationshipTests::RecordFact(World, CaptureCommitted, Heroes, MarketSquare, FGuid(), 160.0);
	TerritoryRelationshipTests::RecordFact(World, StealthExposed, Heroes, MarketSquare, OtherSubjectId, 180.0);

	const TArray<FTerritoryRelationshipFactionView> Factions =
		UTerritoryRelationshipLibrary::BuildFactionRows(World);
	TestEqual(TEXT("One row per faction the campaign instigated facts for"), Factions.Num(), 2);

	const FTerritoryRelationshipFactionView* HeroesRow = Factions.FindByPredicate(
		[&Heroes](const FTerritoryRelationshipFactionView& Row) { return Row.FactionTag == Heroes; });
	const FTerritoryRelationshipFactionView* BanditsRow = Factions.FindByPredicate(
		[&Bandits](const FTerritoryRelationshipFactionView& Row) { return Row.FactionTag == Bandits; });
	if (!TestNotNull(TEXT("The Heroes faction has a row"), HeroesRow)
		|| !TestNotNull(TEXT("The Bandits faction has a row"), BanditsRow))
	{
		return false;
	}

	TestEqual(TEXT("The Heroes row counts its own facts"), HeroesRow->FactCount, 2);
	TestEqual(TEXT("The Bandits row counts its own facts"), BanditsRow->FactCount, 2);
	TestTrue(TEXT("The row name is the tag's last segment"),
		HeroesRow->FactionName.ToString() == TEXT("Heroes"));
	TestTrue(TEXT("Reputation is reported as known when the authority answers"), HeroesRow->bReputationKnown);
	TestEqual(TEXT("The row reports the authority's own reputation value"),
		HeroesRow->Reputation, World->GetSubsystem<UTerritoryDiplomacySubsystem>()->GetReputation(Heroes));

	const TArray<FTerritoryRelationshipSubjectView> Subjects =
		UTerritoryRelationshipLibrary::BuildSubjectRowsForPolicy(World, ETerritoryUnnamedSubjectPolicy::ShowAll);
	TestEqual(TEXT("One row per subject identity"), Subjects.Num(), 2);

	const FTerritoryRelationshipSubjectView* GuardRow = Subjects.FindByPredicate(
		[&GuardId](const FTerritoryRelationshipSubjectView& Row) { return Row.SubjectId == GuardId; });
	if (!TestNotNull(TEXT("The guard has a row"), GuardRow))
	{
		return false;
	}
	TestEqual(TEXT("Both facts about the guard are counted"), GuardRow->FactCount, 2);
	TestTrue(TEXT("The newest fact is the one shown"),
		FMath::IsNearlyEqual(GuardRow->LastFactGameTimeSeconds, 140.0, 0.01));
	TestTrue(TEXT("The row keeps the evidence tag for tracing"), GuardRow->LastFactTag.IsValid());

	const FTerritoryRelationshipSummary Summary = UTerritoryRelationshipLibrary::GetSummary(World);
	TestTrue(TEXT("The page knows the facts when the ledger is loaded"), Summary.bFactsKnown);
	TestEqual(TEXT("The summary counts the faction rows"), Summary.FactionCount, 2);
	TestEqual(TEXT("The summary counts the subject rows"), Summary.SubjectCount, 2);
	TestEqual(TEXT("The unattributed fact is counted, not blamed on somebody"),
		Summary.UnknownSubjectFactCount, 1);

	return true;
}

/** A treaty state needs two factions, so the page refuses to guess one. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRelationshipStateTest,
	"TerritoryFramework.Relationships.Behavior.TreatyStateNeedsAChosenCampaignFaction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryRelationshipStateTest::RunTest(const FString& Parameters)
{
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(false);
	if (!TestNotNull(TEXT("A started world can be created"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World); };

	UTerritoryDiplomacySubsystem* Diplomacy = World->GetSubsystem<UTerritoryDiplomacySubsystem>();
	if (!TestNotNull(TEXT("The diplomacy authority exists"), Diplomacy))
	{
		return false;
	}

	const FGameplayTag Heroes = FGameplayTag::RequestGameplayTag(TEXT("Narrative.Factions.Heroes"));
	const FGameplayTag Bandits = FGameplayTag::RequestGameplayTag(TEXT("Narrative.Factions.Bandits"));
	Diplomacy->SetReputation(Heroes, 12);
	Diplomacy->SetReputation(Bandits, -20);

	TerritoryRelationshipTests::RecordFact(World, FGameplayTag::RequestGameplayTag(TEXT("Territory.Evidence.Capture.Committed")),
		Heroes, FGameplayTag(), FGuid::NewGuid(), 50.0);

	// With no chosen campaign faction the page cannot name a treaty partner, and it says so
	// instead of printing Neutral against everybody.
	TArray<FTerritoryRelationshipFactionView> Rows = UTerritoryRelationshipLibrary::BuildFactionRows(World);
	TestTrue(TEXT("Rows exist before a subject faction is chosen"), Rows.Num() >= 2);
	for (const FTerritoryRelationshipFactionView& Row : Rows)
	{
		TestFalse(TEXT("No treaty state is claimed without a chosen faction"), Row.bStateKnown);
	}

	Diplomacy->SetReputationSubjectFaction(Heroes);

	Rows = UTerritoryRelationshipLibrary::BuildFactionRows(World);
	const FTerritoryRelationshipFactionView* BanditsRow = Rows.FindByPredicate(
		[&Bandits](const FTerritoryRelationshipFactionView& Row) { return Row.FactionTag == Bandits; });
	const FTerritoryRelationshipFactionView* HeroesRow = Rows.FindByPredicate(
		[&Heroes](const FTerritoryRelationshipFactionView& Row) { return Row.FactionTag == Heroes; });
	if (!TestNotNull(TEXT("The Bandits faction has a row"), BanditsRow)
		|| !TestNotNull(TEXT("The Heroes faction has a row"), HeroesRow))
	{
		return false;
	}

	TestTrue(TEXT("The other faction now reports a treaty state"), BanditsRow->bStateKnown);
	TestFalse(TEXT("A faction never reports a treaty against itself"), HeroesRow->bStateKnown);
	TestTrue(TEXT("The treaty state has readable text"), !BanditsRow->StateText.IsEmpty());
	TestEqual(TEXT("The reputation the page shows is the authority's value"), BanditsRow->Reputation, -20);

	const FTerritoryRelationshipSummary Summary = UTerritoryRelationshipLibrary::GetSummary(World);
	TestTrue(TEXT("The summary knows a treaty state once a faction is chosen"), Summary.bTreatyStateKnown);

	return true;
}

/** On a client without the ledger, the page says it does not know rather than "nobody". */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRelationshipClientTest,
	"TerritoryFramework.Relationships.Authority.ClientReportsUnknownNotEmpty",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryRelationshipClientTest::RunTest(const FString& Parameters)
{
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(true);
	if (!TestNotNull(TEXT("A started client world can be created"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World); };

	TestEqual(TEXT("The fixture world is a client"), static_cast<int32>(World->GetNetMode()),
		static_cast<int32>(NM_Client));

	TestEqual(TEXT("A client builds no faction rows it cannot vouch for"),
		UTerritoryRelationshipLibrary::BuildFactionRows(World).Num(), 0);
	TestEqual(TEXT("A client builds no subject rows it cannot vouch for"),
		UTerritoryRelationshipLibrary::BuildSubjectRows(World).Num(), 0);

	const FTerritoryRelationshipSummary Summary = UTerritoryRelationshipLibrary::GetSummary(World);
	TestFalse(TEXT("The summary reports the facts as unknown"), Summary.bFactsKnown);
	TestEqual(TEXT("Unknown is not zero rows of a known ledger"), Summary.FactionCount, 0);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
