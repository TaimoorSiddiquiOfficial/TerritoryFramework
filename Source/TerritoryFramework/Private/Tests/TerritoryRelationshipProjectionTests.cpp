#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Core/TerritoryStandingTypes.h"
#include "Core/TerritoryWorldState.h"
#include "Engine/Engine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Subsystems/TerritoryRelationshipSubsystem.h"
#include "UObject/UnrealType.h"

/**
 * Friend seam declared by ATerritoryWorldState. It lets this suite replay what a server
 * would have sent over the wire without a second machine: the replicated window and its
 * readiness flag are protected because nothing in the game may write them by hand.
 */
class FTFStandingProjection
{
public:
	static void SetReplicatedWindow(ATerritoryWorldState& State, const TArray<FTerritoryStandingChange>& Rows)
	{
		State.ReplicatedStandingChanges = Rows;
	}

	static void SetPublished(ATerritoryWorldState& State, const bool bPublished)
	{
		State.bRelationshipStandingsPublished = bPublished;
	}

	static void SetWorldStateGuid(ATerritoryWorldState& State, const FGuid& Guid)
	{
		State.WorldStateGUID = Guid;
	}

	static int32 SaveMirrorCount(const ATerritoryWorldState& State)
	{
		return State.SavedStandingChanges.Num();
	}

	static int32 ReplicatedCount(const ATerritoryWorldState& State)
	{
		return State.ReplicatedStandingChanges.Num();
	}

	static bool IsPublished(const ATerritoryWorldState& State)
	{
		return State.bRelationshipStandingsPublished;
	}

	static void DeliverReplication(ATerritoryWorldState& State)
	{
		State.OnRep_RelationshipStandingState();
	}
};

/**
 * Remembered relationship choices have exactly one owner of their durable window (the
 * server-side UTerritoryRelationshipSubsystem) and one projection to clients
 * (ATerritoryWorldState). These cases prove the contracts that projection claims:
 *
 *   1. A committed choice reaches the replicated read model, and a live push does not
 *      move the save mirror (that belongs to the save boundary).
 *   2. An explicit publish seeds the window a restored campaign never broadcasts.
 *   3. A client replica stays "unknown" until the window arrives, and hydrating it is
 *      what turns an empty standing read into a real answer (AGENTS.md §4.2).
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTFRelationshipStandingProjectionTest,
	"TerritoryFramework.WorldState.Relationships.ProjectionAndReadiness",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTFRelationshipStandingProjectionTest::RunTest(const FString& Parameters)
{
	// Same fixture as the evidence and collectible projections: a registered world context,
	// actors initialized for play, then BeginPlay. The WorldState subscribes to live updates
	// from its own BeginPlay, so a world that never begins is not the world this projection
	// runs in, and a hand-made binding would not be the one that ships.
	FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Relationship projection world exists"), World))
	{
		GEngine->DestroyWorldContext(World);
		return false;
	}
	WorldContext.SetCurrentWorld(World);

	auto Teardown = [World]()
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	UTerritoryRelationshipSubsystem* Relationships = World->GetSubsystem<UTerritoryRelationshipSubsystem>();
	FActorSpawnParameters SpawnParams;
	SpawnParams.ObjectFlags |= RF_Transient;
	ATerritoryWorldState* State = World->SpawnActor<ATerritoryWorldState>(
		ATerritoryWorldState::StaticClass(), FTransform::Identity, SpawnParams);
	if (!TestNotNull(TEXT("The relationship authority is created with its world"), Relationships)
		|| !TestNotNull(TEXT("A WorldState snapshot exists"), State))
	{
		Teardown();
		return false;
	}

	State->SetRole(ROLE_Authority);
	// Authored identity, as the placed actor carries in a real level: without it the snapshot
	// reports that its save/load is disabled at Error level, which the automation framework
	// records as a failed test.
	FTFStandingProjection::SetWorldStateGuid(*State, FGuid(31, 32, 33, 34));
	World->InitializeActorsForPlay(FURL());
	World->BeginPlay();
	State->DispatchBeginPlay();

	// The live push depends on the production subscription, so assert the link itself: a bare
	// "no rows" failure would not name the broken part.
	TestTrue(TEXT("The WorldState bound the standing delegate in BeginPlay"),
		Relationships->OnStandingChanged.Contains(State, TEXT("OnStandingChangedLive")));
	TestNotNull(TEXT("The live handler is reflectively callable"),
		State->FindFunction(TEXT("OnStandingChangedLive")));

	// Client parity: before the window arrives an empty read is unknown, not "nobody moved".
	// The authority's own BeginPlay already published (that is the seeding path this suite
	// asserts below), so the flag is cleared here to model a replica that has not received
	// anything yet — the state a freshly connected client is actually in.
	FTFStandingProjection::SetPublished(*State, false);
	State->SetRole(ROLE_SimulatedProxy);
	TestFalse(TEXT("An unknown client does not believe the standing read"),
		State->IsRelationshipReadModelReady());
	TestEqual(TEXT("An unknown client exposes no rows"), State->GetRelationshipStandings().Num(), 0);
	State->SetRole(ROLE_Authority);

	// A committed choice is authority state and must reach the read model immediately.
	const FGuid Subject = FGuid::NewDeterministicGuid(TEXT("TerritoryFramework.Test.StandingSubject"));
	const FTerritoryStandingMutationResult First = Relationships->AdjustStanding(
		Subject, 25, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("ProjectionFirst")),
		NSLOCTEXT("TerritoryTests", "ProjectionFirstReason", "The player kept their word."),
		FTerritoryStandingDimensions());
	TestTrue(TEXT("The choice commits on the server"), First.bSuccess);
	TestEqual(TEXT("A committed choice reaches the replicated read model"),
		State->GetRelationshipStandings().Num(), 1);
	// The save mirror belongs to the save boundary, not to a live change: this actor defines
	// SavedStandingChanges as "the state at the last publish/export", so a live push must not
	// move it, or a choice made after the last save would survive a load.
	TestEqual(TEXT("A live choice does not move the save mirror"),
		FTFStandingProjection::SaveMirrorCount(*State), 0);
	TestTrue(TEXT("A live push marks the projection publishable"),
		FTFStandingProjection::IsPublished(*State));

	// The seeding path is independent of the live delegate: actor BeginPlay and the save
	// export both call the publisher, and a campaign restored from disk broadcasts nothing.
	State->PublishRelationshipStandings();
	TestEqual(TEXT("Publishing moves the save mirror to the published window"),
		FTFStandingProjection::SaveMirrorCount(*State), 1);
	TestEqual(TEXT("The published window matches the authority it mirrors"),
		FTFStandingProjection::ReplicatedCount(*State), Relationships->GetStandingEntries().Num());

	// A second choice proves the live path keeps working after a publish.
	const FTerritoryStandingMutationResult Second = Relationships->AdjustStanding(
		Subject, -5, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("ProjectionSecond")),
		NSLOCTEXT("TerritoryTests", "ProjectionSecondReason", "The player walked away."),
		FTerritoryStandingDimensions());
	TestTrue(TEXT("A second choice commits"), Second.bSuccess);
	TestEqual(TEXT("Every committed choice is pushed live"), State->GetRelationshipStandings().Num(), 2);
	// One row, from the explicit publish before the second choice: neither the live push nor
	// the second choice moved the save boundary again.
	TestEqual(TEXT("A later live change still does not move the save mirror"),
		FTFStandingProjection::SaveMirrorCount(*State), 1);
	TestTrue(TEXT("A server treats its own read as an answer"), State->IsRelationshipReadModelReady());

	// Replication arrival: the window lands, the replica hydrates, readiness flips. This is
	// what makes the Dossier's standing lines real on a client instead of silently blank.
	const TArray<FTerritoryStandingChange> Window = State->GetRelationshipStandings();
	Relationships->RestorePersistentState(TArray<FTerritoryStandingChange>());
	TestEqual(TEXT("An empty window hydrates to an empty but known read"),
		Relationships->GetStandingEntries().Num(), 0);
	TestTrue(TEXT("An empty restored window still counts as knowledge"),
		Relationships->IsRelationshipLedgerReady());

	FTFStandingProjection::SetReplicatedWindow(*State, Window);
	FTFStandingProjection::SetPublished(*State, false);
	State->SetRole(ROLE_SimulatedProxy);
	TestFalse(TEXT("A fresh client replica is unknown again"),
		State->IsRelationshipReadModelReady());

	FTFStandingProjection::SetPublished(*State, true);
	FTFStandingProjection::DeliverReplication(*State);
	TestTrue(TEXT("A hydrated client can trust the standing read"), State->IsRelationshipReadModelReady());
	TestTrue(TEXT("A hydrated client authority reports the window as known"),
		Relationships->IsRelationshipLedgerReady());
	// The window is one row per change while the authority's entries are one per subject, so
	// the row count is what has to match here.
	TestEqual(TEXT("Hydration restores every change row the window carried"),
		Relationships->GetRecordedChangeCount(), Window.Num());
	TestEqual(TEXT("Hydration rebuilds one entry for the subject the choices belong to"),
		Relationships->GetStandingEntries().Num(), 1);

	FTerritoryStandingEntry Hydrated;
	if (TestTrue(TEXT("The hydrated window remembers the subject"),
		Relationships->GetStandingEntry(Subject, Hydrated)))
	{
		TestEqual(TEXT("Hydration rebuilds the standing the choices produced"), Hydrated.Standing, 20);
		TestEqual(TEXT("Hydration rebuilds the change count"), Hydrated.ChangeCount, 2);
	}

	// Reflection contract: the projection is replicated, and the readiness flag stays declared
	// after the rows it describes so a client cannot report readiness before they arrive.
	const FProperty* RowsProperty = ATerritoryWorldState::StaticClass()->FindPropertyByName(
		TEXT("ReplicatedStandingChanges"));
	const FProperty* FlagProperty = ATerritoryWorldState::StaticClass()->FindPropertyByName(
		TEXT("bRelationshipStandingsPublished"));
	if (TestNotNull(TEXT("The standing rows property is reflected"), RowsProperty)
		&& TestNotNull(TEXT("The standing readiness flag is reflected"), FlagProperty))
	{
		// GetIndexInOwner() lives behind WITH_EDITORONLY_DATA, and this module has to compile in a
		// non-editor game target too, so the declaration order is read by walking the property
		// list: that order is the rule under test.
		int32 RowsIndex = INDEX_NONE;
		int32 FlagIndex = INDEX_NONE;
		int32 DeclarationIndex = 0;
		for (TFieldIterator<FProperty> It(ATerritoryWorldState::StaticClass()); It; ++It, ++DeclarationIndex)
		{
			if (*It == RowsProperty)
			{
				RowsIndex = DeclarationIndex;
			}
			else if (*It == FlagProperty)
			{
				FlagIndex = DeclarationIndex;
			}
		}

		TestTrue(TEXT("Both properties are found while walking the class layout"),
			RowsIndex != INDEX_NONE && FlagIndex != INDEX_NONE);
		TestTrue(TEXT("The readiness flag is declared after its rows (RepIndex rule)"),
			FlagIndex > RowsIndex);
	}

	Teardown();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
