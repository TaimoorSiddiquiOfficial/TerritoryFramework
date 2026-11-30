// Copyright (c) TerritoryFramework. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Core/TerritorySubjectDefinition.h"
#include "GameFramework/Actor.h"
#include "Misc/ScopeExit.h"
#include "Subsystems/TerritoryDiplomacySubsystem.h"
#include "Subsystems/TerritoryRelationshipSubsystem.h"
#include "Tales/TerritoryStoryConditions.h"
#include "Tales/TerritoryStoryEvents.h"
#include "Subsystems/TerritoryEvidenceLedgerSubsystem.h"
#include "UI/TerritoryRelationshipLibrary.h"
#include "Tales/TerritoryTalesUtilities.h"

namespace TerritoryRelationshipTests
{
	/**
	 * A started game world. `BeginPlay` matters: the relationship window is only known to
	 * the server once the world has begun play, and a client world only becomes NM_Client
	 * when the net mode is derived during that same call.
	 */
	UWorld* CreateStartedWorld(FWorldContext& Context, const bool bAsClient)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!World)
		{
			return nullptr;
		}

		FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
		WorldContext.SetCurrentWorld(World);
		Context = WorldContext;

		if (bAsClient)
		{
			World->NextURL = TEXT("127.0.0.1:7777");
		}

		World->InitializeActorsForPlay(FURL());
		World->BeginPlay();

		return World;
	}

	void DestroyStartedWorld(UWorld* World, FWorldContext& Context)
	{
		if (World)
		{
			World->DestroyWorld(false);
		}
		GEngine->DestroyWorldContext(World ? World : Context.World());
	}

	UTerritoryRelationshipSubsystem* GetRelationships(UWorld* World)
	{
		return World ? World->GetSubsystem<UTerritoryRelationshipSubsystem>() : nullptr;
	}

	/** A valid subject id; the value only has to be stable and distinct. */
	FGuid MakeSubject(const TCHAR* Seed)
	{
		return FGuid::NewDeterministicGuid(FString(TEXT("TerritoryFramework.TestSubject|")) + Seed);
	}
}

/** A choice moves standing once, remembers it, and a repeat of the same context changes nothing. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryStandingChoiceTest,
	"TerritoryFramework.Relationships.Standing.ChoicesMoveStandingAndRepeatOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryStandingChoiceTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(Context, false);
	if (!TestNotNull(TEXT("A server world can be created"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World, Context); };

	UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipTests::GetRelationships(World);
	if (!TestNotNull(TEXT("The relationship authority exists"), Relationships))
	{
		return false;
	}

	const FGuid Subject = TerritoryRelationshipTests::MakeSubject(TEXT("Hashir"));
	const FGuid FirstChoice = UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("TestChoice|First"));

	TestTrue(TEXT("The server knows the campaign's standing"), Relationships->IsRelationshipLedgerReady());
	TestEqual(TEXT("Nothing has moved this person yet"), Relationships->GetStanding(Subject), 0);

	const FTerritoryStandingMutationResult First = Relationships->AdjustStanding(Subject, 20, FirstChoice,
		FText::FromString(TEXT("Kept their word")), FTerritoryStandingDimensions());
	TestTrue(TEXT("The first choice is accepted"), First.bSuccess);
	TestFalse(TEXT("The first choice is not a repeat"), First.bAlreadyApplied);
	TestEqual(TEXT("Standing moved by the choice"), Relationships->GetStanding(Subject), 20);
	TestEqual(TEXT("One change is on the record"), Relationships->GetRecordedChangeCount(), 1);

	FTerritoryStandingEntry Entry;
	TestTrue(TEXT("The subject has an entry"), Relationships->GetStandingEntry(Subject, Entry));
	TestEqual(TEXT("The entry counts one change"), Entry.ChangeCount, 1);
	TestTrue(TEXT("The entry keeps the reason"), Entry.LastReason.ToString().Contains(TEXT("Kept their word")));

	// The same choice replayed (a save restore, a re-fired dialogue node) must not move again.
	const FTerritoryStandingMutationResult Repeat = Relationships->AdjustStanding(Subject, 20, FirstChoice,
		FText::FromString(TEXT("Kept their word")), FTerritoryStandingDimensions());
	TestTrue(TEXT("A repeat is reported as already applied"), Repeat.bAlreadyApplied);
	TestEqual(TEXT("A repeat does not move standing"), Relationships->GetStanding(Subject), 20);
	TestEqual(TEXT("A repeat records no second change"), Relationships->GetRecordedChangeCount(), 1);

	// A genuinely different choice counts, and a negative one moves the other way.
	const FGuid SecondChoice = UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("TestChoice|Second"));
	TestTrue(TEXT("A second choice is accepted"),
		Relationships->AdjustStanding(Subject, -5, SecondChoice, FText::GetEmpty(), FTerritoryStandingDimensions()).bSuccess);
	TestEqual(TEXT("The second choice moved standing back"), Relationships->GetStanding(Subject), 15);
	TestEqual(TEXT("Two changes are on the record"), Relationships->GetRecordedChangeCount(), 2);

	// Guards that keep a broken call from inventing a person.
	TestFalse(TEXT("A change with no subject is refused"),
		Relationships->AdjustStanding(FGuid(), 10, FGuid::NewGuid(), FText::GetEmpty(), FTerritoryStandingDimensions()).bSuccess);
	TestFalse(TEXT("A change of zero is refused"),
		Relationships->AdjustStanding(Subject, 0, FGuid::NewGuid(), FText::GetEmpty(), FTerritoryStandingDimensions()).bSuccess);

	return true;
}

/**
 * The replay guard has to outlive the change window. A once-per-campaign choice whose row was
 * evicted must still refuse to pay a second time after the campaign is saved and reloaded;
 * before the guard was mirrored, the evicted row let the choice pay again.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryStandingReplayGuardPersistenceTest,
	"TerritoryFramework.Relationships.Standing.ReplayGuardSurvivesTheChangeWindow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryStandingReplayGuardPersistenceTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(Context, false);
	if (!TestNotNull(TEXT("A server world can be created"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World, Context); };

	UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipTests::GetRelationships(World);
	if (!TestNotNull(TEXT("The relationship authority exists"), Relationships))
	{
		return false;
	}

	// A small window makes eviction reachable in a test.
	Relationships->MaxStandingChanges = 8;

	const FGuid Subject = TerritoryRelationshipTests::MakeSubject(TEXT("Hashir"));
	const FGuid OncePerCampaign = UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Guard|Once"));

	TestTrue(TEXT("The once-per-campaign choice is accepted"),
		Relationships->AdjustStanding(Subject, 25, OncePerCampaign,
			FText::FromString(TEXT("Kept their word")), FTerritoryStandingDimensions()).bSuccess);
	TestTrue(TEXT("The choice is remembered as a replay guard"),
		Relationships->GetRememberedContexts().Contains(OncePerCampaign));

	// Push the choice out of the change window: the guard has to survive on its own.
	for (int32 Index = 0; Index < Relationships->MaxStandingChanges + 4; ++Index)
	{
		Relationships->AdjustStanding(TerritoryRelationshipTests::MakeSubject(*FString::Printf(TEXT("Filler%d"), Index)),
			1, UTerritoryRelationshipSubsystem::MakeStandingContextId(*FString::Printf(TEXT("Filler|%d"), Index)),
			FText::GetEmpty(), FTerritoryStandingDimensions());
	}

	const TArray<FTerritoryStandingChange> Window = Relationships->GetPersistentState();
	TestFalse(TEXT("The choice's row really left the window"),
		Window.ContainsByPredicate([&OncePerCampaign](const FTerritoryStandingChange& Change)
			{ return Change.ContextId == OncePerCampaign; }));

	const TArray<FGuid> SavedGuards = Relationships->GetRememberedContexts();
	TestTrue(TEXT("The guard outlived its row"), SavedGuards.Contains(OncePerCampaign));

	// Save and load: a fresh world gets the window and the guards, exactly as the save mirror does.
	FWorldContext RestoredContext;
	UWorld* RestoredWorld = TerritoryRelationshipTests::CreateStartedWorld(RestoredContext, false);
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(RestoredWorld, RestoredContext); };

	UTerritoryRelationshipSubsystem* Restored = TerritoryRelationshipTests::GetRelationships(RestoredWorld);
	if (!TestNotNull(TEXT("A restored world has a relationship authority"), Restored))
	{
		return false;
	}

	Restored->RestorePersistentState(Window);
	Restored->RestoreRememberedContexts(SavedGuards);

	const int32 StandingBefore = Restored->GetStanding(Subject);
	const int32 RecordedBefore = Restored->GetRecordedChangeCount();

	const FTerritoryStandingMutationResult Replay = Restored->AdjustStanding(Subject, 25, OncePerCampaign,
		FText::FromString(TEXT("Kept their word")), FTerritoryStandingDimensions());

	// A replay is reported as handled (the caller's request was answered) but flagged, and the
	// two assertions that matter are the effects: nothing moves and nothing is recorded.
	TestTrue(TEXT("The replayed once-per-campaign choice is refused as already applied"), Replay.bAlreadyApplied);
	TestEqual(TEXT("The replay does not move standing"), Restored->GetStanding(Subject), StandingBefore);
	TestEqual(TEXT("The replay records no change"), Restored->GetRecordedChangeCount(), RecordedBefore);

	return true;
}

/** Standing is clamped, and a clamped no-op is refused instead of recorded as a change. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryStandingClampTest,
	"TerritoryFramework.Relationships.Standing.ClampsAtTheConfiguredLimit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryStandingClampTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(Context, false);
	if (!World)
	{
		AddError(TEXT("The fixture world could not be created"));
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World, Context); };

	UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipTests::GetRelationships(World);
	if (!Relationships)
	{
		AddError(TEXT("The relationship authority is missing"));
		return false;
	}

	Relationships->MaximumStanding = 25;

	const FGuid Subject = TerritoryRelationshipTests::MakeSubject(TEXT("Clamped"));
	TestTrue(TEXT("A large gain is accepted"),
		Relationships->AdjustStanding(Subject, 100, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Clamp|One")),
			FText::GetEmpty(), FTerritoryStandingDimensions()).bSuccess);
	TestEqual(TEXT("Standing stops at the configured limit"), Relationships->GetStanding(Subject), 25);

	const FTerritoryStandingMutationResult Refused =
		Relationships->AdjustStanding(Subject, 10, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Clamp|Two")),
			FText::GetEmpty(), FTerritoryStandingDimensions());
	TestFalse(TEXT("A change with no room left is refused"), Refused.bSuccess);
	TestTrue(TEXT("The refusal says why"), Refused.FailureReason.ToString().Contains(TEXT("limit")));
	TestEqual(TEXT("The refusal recorded nothing"), Relationships->GetRecordedChangeCount(), 1);

	return true;
}

/** The saved window rebuilds the same standings and change counts. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryStandingPersistenceTest,
	"TerritoryFramework.Relationships.Standing.SaveRoundTrips",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryStandingPersistenceTest::RunTest(const FString& Parameters)
{
	const FGuid SubjectA = TerritoryRelationshipTests::MakeSubject(TEXT("SavedA"));
	const FGuid SubjectB = TerritoryRelationshipTests::MakeSubject(TEXT("SavedB"));

	TArray<FTerritoryStandingChange> SavedState;

	{
		FWorldContext Context;
		UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(Context, false);
		if (!World)
		{
			AddError(TEXT("The fixture world could not be created"));
			return false;
		}
		ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World, Context); };

		UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipTests::GetRelationships(World);
		if (!Relationships)
		{
			AddError(TEXT("The relationship authority is missing"));
			return false;
		}

		Relationships->AdjustStanding(SubjectA, 12, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Save|A1")), FText::FromString(TEXT("Helped")), FTerritoryStandingDimensions());
		Relationships->AdjustStanding(SubjectA, 3, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Save|A2")), FText::FromString(TEXT("Helped again")), FTerritoryStandingDimensions());
		Relationships->AdjustStanding(SubjectB, -8, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Save|B1")), FText::FromString(TEXT("Robbed")), FTerritoryStandingDimensions());

		SavedState = Relationships->GetPersistentState();
		TestEqual(TEXT("Three changes were recorded"), SavedState.Num(), 3);
	}

	FWorldContext Context;
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(Context, false);
	if (!World)
	{
		AddError(TEXT("The second fixture world could not be created"));
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World, Context); };

	UTerritoryRelationshipSubsystem* Restored = TerritoryRelationshipTests::GetRelationships(World);
	if (!Restored)
	{
		AddError(TEXT("The restored world has no relationship authority"));
		return false;
	}

	Restored->RestorePersistentState(SavedState);

	TestTrue(TEXT("A restored window counts as known"), Restored->IsRelationshipLedgerReady());
	TestEqual(TEXT("The first subject's standing survived"), Restored->GetStanding(SubjectA), 15);
	TestEqual(TEXT("The second subject's standing survived"), Restored->GetStanding(SubjectB), -8);
	TestEqual(TEXT("Two subjects are tracked"), Restored->GetTrackedSubjectCount(), 2);

	FTerritoryStandingEntry EntryA;
	TestTrue(TEXT("The first subject still has an entry"), Restored->GetStandingEntry(SubjectA, EntryA));
	TestEqual(TEXT("The first subject counts both changes"), EntryA.ChangeCount, 2);
	TestTrue(TEXT("The newest reason is the last one"), EntryA.LastReason.ToString().Contains(TEXT("Helped again")));

	const FTerritoryStandingSummary Summary = Restored->GetSummary();
	TestTrue(TEXT("The summary knows the standing"), Summary.bStandingKnown);
	TestEqual(TEXT("The summary sums the deltas"), Summary.TotalDelta, 7);

	// A restored choice context is still a guard: the same choice cannot be applied twice
	// just because the campaign was reloaded.
	const FTerritoryStandingMutationResult Replayed =
		Restored->AdjustStanding(SubjectA, 12, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Save|A1")), FText::GetEmpty(), FTerritoryStandingDimensions());
	TestTrue(TEXT("A restored context is a repeat"), Replayed.bAlreadyApplied);
	TestEqual(TEXT("The repeat did not move standing"), Restored->GetStanding(SubjectA), 15);

	return true;
}

/** A client cannot move standing, and says so instead of silently recording nothing. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryStandingAuthorityTest,
	"TerritoryFramework.Relationships.Standing.ClientCannotMoveStanding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryStandingAuthorityTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(Context, true);
	if (!World)
	{
		AddError(TEXT("The client fixture world could not be created"));
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World, Context); };

	TestEqual(TEXT("The fixture world is a client"), static_cast<int32>(World->GetNetMode()), static_cast<int32>(NM_Client));

	UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipTests::GetRelationships(World);
	if (!Relationships)
	{
		AddError(TEXT("The client world has no relationship authority"));
		return false;
	}

	TestFalse(TEXT("A client does not know the standing window"), Relationships->IsRelationshipLedgerReady());

	const FTerritoryStandingMutationResult Result = Relationships->AdjustStanding(
		TerritoryRelationshipTests::MakeSubject(TEXT("Client")), 25,
		UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Client|Choice")), FText::GetEmpty(), FTerritoryStandingDimensions());

	TestFalse(TEXT("A client cannot move standing"), Result.bSuccess);
	TestFalse(TEXT("The refusal explains itself"), Result.FailureReason.IsEmpty());
	TestEqual(TEXT("The client recorded nothing"), Relationships->GetRecordedChangeCount(), 0);

	return true;
}

/** The authored event moves standing and routes the faction half to the diplomacy authority. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRelationshipChoiceEventTest,
	"TerritoryFramework.Relationships.Narrative.ChoiceEventMovesStandingAndReputation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryRelationshipChoiceEventTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(Context, false);
	if (!World)
	{
		AddError(TEXT("The fixture world could not be created"));
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World, Context); };

	UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipTests::GetRelationships(World);
	UTerritoryDiplomacySubsystem* Diplomacy = World->GetSubsystem<UTerritoryDiplomacySubsystem>();
	if (!Relationships || !Diplomacy)
	{
		AddError(TEXT("The fixture world is missing a relationship or diplomacy authority"));
		return false;
	}

	// The event resolves its world from its outer, so it has to live on something in the world.
	AActor* Anchor = World->SpawnActor<AActor>();
	if (!Anchor)
	{
		AddError(TEXT("The fixture could not spawn an anchor actor"));
		return false;
	}

	const FGameplayTag Faction = FGameplayTag::RequestGameplayTag(TEXT("Narrative.Factions.Heroes"), false);
	if (!Faction.IsValid())
	{
		AddError(TEXT("The Heroes faction tag is not registered in this project"));
		return false;
	}

	const FGuid Subject = TerritoryRelationshipTests::MakeSubject(TEXT("EventSubject"));
	const int32 ReputationBefore = Diplomacy->GetReputation(Faction);

	UTerritoryRelationshipChoiceEvent* Event = NewObject<UTerritoryRelationshipChoiceEvent>(Anchor);
	Event->SubjectId = Subject;
	Event->StandingDelta = 15;
	Event->FactionTag = Faction;
	Event->FactionReputationDelta = 5;
	Event->Reason = FText::FromString(TEXT("Stood up for them in public"));

	Event->ExecuteEventInContext(nullptr, nullptr, nullptr);

	TestEqual(TEXT("The event moved the subject's standing"), Relationships->GetStanding(Subject), 15);
	TestEqual(TEXT("The event recorded one change"), Relationships->GetRecordedChangeCount(), 1);
	TestEqual(TEXT("The faction half went through the diplomacy authority"),
		Diplomacy->GetReputation(Faction), ReputationBefore + 5);

	FTerritoryStandingEntry Entry;
	TestTrue(TEXT("The subject has an entry after the event"), Relationships->GetStandingEntry(Subject, Entry));
	TestTrue(TEXT("The entry keeps the authored reason"), Entry.LastReason.ToString().Contains(TEXT("Stood up")));

	// The authored condition is how the story notices the result.
	const FGameplayTagContainer NoTags;
	UTerritoryRelationshipCondition* Condition = NewObject<UTerritoryRelationshipCondition>(Anchor);
	Condition->Query = ETerritoryRelationshipQuery::Standing;
	Condition->SubjectId = Subject;
	Condition->Comparison = ETerritoryIntegerComparison::AtLeast;
	Condition->Value = 10;
	TestTrue(TEXT("Standing of 15 passes 'at least 10'"),
		Condition->CheckConditionInContext(nullptr, nullptr, nullptr));

	Condition->Value = 20;
	TestFalse(TEXT("Standing of 15 fails 'at least 20'"),
		Condition->CheckConditionInContext(nullptr, nullptr, nullptr));

	// The inherited Not option is applied by the framework's condition pass, which is the
	// path a dialogue node actually takes.
	Condition->bNot = true;
	TestTrue(TEXT("bNot inverts the result on the framework's path"),
		TerritoryTales::DoesConditionPass(Condition, nullptr, nullptr, nullptr));
	Condition->bNot = false;

	// The faction query reads the reputation the same event moved.
	UTerritoryRelationshipCondition* ReputationCondition = NewObject<UTerritoryRelationshipCondition>(Anchor);
	ReputationCondition->Query = ETerritoryRelationshipQuery::FactionReputation;
	ReputationCondition->FactionTag = Faction;
	ReputationCondition->Comparison = ETerritoryIntegerComparison::AtLeast;
	ReputationCondition->Value = ReputationBefore + 5;
	TestTrue(TEXT("The faction query sees the moved reputation"),
		ReputationCondition->CheckConditionInContext(nullptr, nullptr, nullptr));

	return true;
}

/** A once-per-campaign choice ignores the campaign clock; a repeatable one uses it. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRelationshipContextIdTest,
	"TerritoryFramework.Relationships.Narrative.ContextIdIsStablePerChoice",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryRelationshipContextIdTest::RunTest(const FString& Parameters)
{
	UTerritoryRelationshipChoiceEvent* Event = NewObject<UTerritoryRelationshipChoiceEvent>();
	Event->SubjectId = FGuid::NewDeterministicGuid(TEXT("TerritoryFramework.TestSubject|Stable"));

	Event->bOncePerCampaign = true;
	const FGuid Once = Event->ResolveContextId(10);
	TestEqual(TEXT("A once-per-campaign choice ignores the clock"), Event->ResolveContextId(999), Once);

	Event->bOncePerCampaign = false;
	TestEqual(TEXT("A repeatable choice is stable at the same campaign moment"),
		Event->ResolveContextId(42), Event->ResolveContextId(42));
	TestTrue(TEXT("A repeatable choice differs at a later moment"),
		Event->ResolveContextId(42) != Event->ResolveContextId(43));
	TestTrue(TEXT("Unlike the once-per-campaign choice, the clock matters"),
		Event->ResolveContextId(42) != Once);

	return true;
}

/**
 * The designer-facing picker: naming a subject asset instead of pasting a GUID. The asset wins over
 * a typed id (so a stale paste cannot split the choice from the condition that reads it), and the
 * choice's context key follows the resolved character so already-recorded choices stay recorded.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRelationshipSubjectAssetTest,
	"TerritoryFramework.Relationships.Narrative.SubjectAssetPicksTheCharacter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryRelationshipSubjectAssetTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(Context, false);
	if (!World)
	{
		AddError(TEXT("The fixture world could not be created"));
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World, Context); };

	UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipTests::GetRelationships(World);
	if (!Relationships)
	{
		AddError(TEXT("The fixture world is missing the relationship authority"));
		return false;
	}

	AActor* Anchor = World->SpawnActor<AActor>();
	if (!Anchor)
	{
		AddError(TEXT("The fixture could not spawn an anchor actor"));
		return false;
	}

	UTerritorySubjectDefinition* Definition = NewObject<UTerritorySubjectDefinition>(Anchor);
	Definition->SubjectId = TerritoryRelationshipTests::MakeSubject(TEXT("AuthoredCaptain"));
	Definition->DisplayName = FText::FromString(TEXT("Captain Riaz"));

	const FGuid UnrelatedId = TerritoryRelationshipTests::MakeSubject(TEXT("SomeoneElse"));

	UTerritoryRelationshipChoiceEvent* Event = NewObject<UTerritoryRelationshipChoiceEvent>(Anchor);
	Event->Subject = Definition;
	Event->StandingDelta = 12;
	Event->Reason = FText::FromString(TEXT("Backed the captain in the market"));

	TestEqual(TEXT("The event resolves the character from the authored subject asset"),
		Event->ResolveSubjectId(), Definition->SubjectId);

	Event->ExecuteEventInContext(nullptr, nullptr, nullptr);
	TestEqual(TEXT("The choice moved the asset's character"),
		Relationships->GetStanding(Definition->SubjectId), 12);
	TestEqual(TEXT("Nothing was recorded against the empty typed id"),
		Relationships->GetStanding(FGuid()), 0);

	Event->SubjectId = UnrelatedId;
	TestEqual(TEXT("The authored subject wins over a hand-typed id"),
		Event->ResolveSubjectId(), Definition->SubjectId);
	TestEqual(TEXT("The context key follows the resolved character"),
		Event->ResolveContextId(7),
		UTerritoryRelationshipSubsystem::MakeStandingContextId(FString::Printf(TEXT("%s|%s|%d"),
			*Event->GetPathName(), *Definition->SubjectId.ToString(EGuidFormats::Digits), 7)));

	UTerritoryRelationshipCondition* Condition = NewObject<UTerritoryRelationshipCondition>(Anchor);
	Condition->Query = ETerritoryRelationshipQuery::Standing;
	Condition->Subject = Definition;
	Condition->Comparison = ETerritoryIntegerComparison::AtLeast;
	Condition->Value = 10;
	TestTrue(TEXT("The condition passes on the standing the choice moved"),
		Condition->CheckConditionInContext(nullptr, nullptr, nullptr));

	UTerritoryRelationshipCondition* Stranger = NewObject<UTerritoryRelationshipCondition>(Anchor);
	Stranger->Query = ETerritoryRelationshipQuery::Standing;
	Stranger->SubjectId = UnrelatedId;
	Stranger->Comparison = ETerritoryIntegerComparison::AtLeast;
	Stranger->Value = 10;
	TestFalse(TEXT("A condition for a character with no standing does not pass"),
		Stranger->CheckConditionInContext(nullptr, nullptr, nullptr));

	return true;
}

/**
 * The axes stay separate from the headline number: a choice can raise respect without moving
 * standing, the dimensions survive a save, and a page must be able to tell "never measured"
 * from "measured at zero".
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryStandingDimensionsStaySeparateTest,
	"TerritoryFramework.Relationships.Standing.DimensionsStaySeparate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryStandingDimensionsStaySeparateTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(Context, false);
	if (!TestNotNull(TEXT("A server world can be created"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World, Context); };

	UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipTests::GetRelationships(World);
	if (!TestNotNull(TEXT("The world has a relationship authority"), Relationships))
	{
		return false;
	}

	const FGuid Subject = TerritoryRelationshipTests::MakeSubject(TEXT("Dimensions"));

	// A choice that only moves an axis is a real memory, and it must not be thrown away for
	// having a zero headline delta.
	FTerritoryStandingDimensions RespectOnly;
	RespectOnly.Respect = 20;
	RespectOnly.bRecorded = true;

	const FTerritoryStandingMutationResult AxisOnly = Relationships->AdjustStanding(Subject, 0,
		UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Dimensions|RespectOnly")),
		FText::FromString(TEXT("Won the fight they watched")), RespectOnly);
	TestTrue(TEXT("A choice that only moves an axis is accepted"), AxisOnly.bSuccess);
	TestEqual(TEXT("The headline standing did not move"), Relationships->GetStanding(Subject), 0);
	TestEqual(TEXT("The axis recorded the change"), Relationships->GetStandingDimensions(Subject).Respect, 20);
	TestTrue(TEXT("The dimensions report themselves as recorded"), Relationships->GetStandingDimensions(Subject).bRecorded);
	TestEqual(TEXT("The change is on the record"), Relationships->GetRecordedChangeCount(), 1);

	// The old guard still holds: nothing moved and nothing recorded.
	TestFalse(TEXT("A change with no delta and no axis is refused"),
		Relationships->AdjustStanding(Subject, 0, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Dimensions|Nothing")),
			FText::GetEmpty(), FTerritoryStandingDimensions()).bSuccess);

	// A later choice can move both, and the earlier axis survives.
	FTerritoryStandingDimensions Both;
	Both.Trust = 10;
	Both.bRecorded = true;

	const FTerritoryStandingMutationResult Combined = Relationships->AdjustStanding(Subject, 30,
		UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Dimensions|Combined")),
		FText::FromString(TEXT("Kept their word")), Both);
	TestTrue(TEXT("A choice that moves standing and an axis is accepted"), Combined.bSuccess);
	TestEqual(TEXT("Standing moved"), Relationships->GetStanding(Subject), 30);
	TestEqual(TEXT("Trust moved with it"), Relationships->GetStandingDimensions(Subject).Trust, 10);
	TestEqual(TEXT("The earlier axis is kept"), Relationships->GetStandingDimensions(Subject).Respect, 20);
	TestEqual(TEXT("Two changes are on the record"), Relationships->GetRecordedChangeCount(), 2);

	// The window is the only record, so a restored campaign must read the same axes.
	const TArray<FTerritoryStandingChange> Window = Relationships->GetPersistentState();
	FWorldContext RestoredContext;
	UWorld* RestoredWorld = TerritoryRelationshipTests::CreateStartedWorld(RestoredContext, false);
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(RestoredWorld, RestoredContext); };

	UTerritoryRelationshipSubsystem* Restored = TerritoryRelationshipTests::GetRelationships(RestoredWorld);
	if (!TestNotNull(TEXT("A restored world has a relationship authority"), Restored))
	{
		return false;
	}

	Restored->RestorePersistentState(Window);
	const FTerritoryStandingDimensions RestoredDimensions = Restored->GetStandingDimensions(Subject);
	TestEqual(TEXT("Restore keeps trust"), RestoredDimensions.Trust, 10);
	TestEqual(TEXT("Restore keeps respect"), RestoredDimensions.Respect, 20);
	TestTrue(TEXT("Restore keeps the recorded flag"), RestoredDimensions.bRecorded);
	TestEqual(TEXT("Restore keeps the headline standing"), Restored->GetStanding(Subject), 30);

	return true;
}

/**
 * The directory read model: the counters a designer sees above the list, and the memories the
 * detail panel lists. Both are readings of the ledger, so they must not invent rows and must
 * say "unknown" instead of zero when the reader has not received the window.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRelationshipDirectoryReadModelTest,
	"TerritoryFramework.Relationships.ReadModel.DirectoryCountsAndMemories",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryRelationshipDirectoryReadModelTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(Context, false);
	if (!TestNotNull(TEXT("A server world can be created"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World, Context); };

	UTerritoryEvidenceLedgerSubsystem* Ledger = World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>();
	UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipTests::GetRelationships(World);
	if (!TestNotNull(TEXT("The world has an evidence ledger"), Ledger)
		|| !TestNotNull(TEXT("The world has a relationship authority"), Relationships))
	{
		return false;
	}

	const FGuid Trusted = TerritoryRelationshipTests::MakeSubject(TEXT("ReadModel|Trusted"));
	const FGuid Rival = TerritoryRelationshipTests::MakeSubject(TEXT("ReadModel|Rival"));
	const FGuid Stranger = TerritoryRelationshipTests::MakeSubject(TEXT("ReadModel|Stranger"));

	const FGameplayTag FactTag = FGameplayTag::RequestGameplayTag(TEXT("Territory.Evidence.Tales.DialogueCompleted"));
	TestTrue(TEXT("The evidence tag exists"), FactTag.IsValid());

	// Two facts for the trusted character, one for the rival, one for the stranger who has no
	// recorded choice at all.
	TestTrue(TEXT("First fact recorded"), Ledger->RecordEvidence(FactTag, Trusted, FGameplayTag(), FGameplayTag(),
		FGuid::NewGuid(), 10).bSuccess);
	TestTrue(TEXT("Second fact recorded"), Ledger->RecordEvidence(FactTag, Trusted, FGameplayTag(), FGameplayTag(),
		FGuid::NewGuid(), 20).bSuccess);
	TestTrue(TEXT("Rival fact recorded"), Ledger->RecordEvidence(FactTag, Rival, FGameplayTag(), FGameplayTag(),
		FGuid::NewGuid(), 10).bSuccess);
	TestTrue(TEXT("Stranger fact recorded"), Ledger->RecordEvidence(FactTag, Stranger, FGameplayTag(), FGameplayTag(),
		FGuid::NewGuid(), 10).bSuccess);

	TestTrue(TEXT("The trusted choice is accepted"), Relationships->AdjustStanding(Trusted, 60,
		UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("ReadModel|TrustedChoice")),
		FText::FromString(TEXT("Helped the watch")), FTerritoryStandingDimensions()).bSuccess);
	TestTrue(TEXT("The hostile choice is accepted"), Relationships->AdjustStanding(Rival, -20,
		UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("ReadModel|RivalChoice")),
		FText::FromString(TEXT("Robbed the stall")), FTerritoryStandingDimensions()).bSuccess);

	const FTerritoryRelationshipDirectorySummary Summary =
		UTerritoryRelationshipLibrary::BuildDirectorySummaryForPolicy(World, ETerritoryUnnamedSubjectPolicy::ShowAll);
	TestTrue(TEXT("The reader can answer"), Summary.bKnown);
	TestEqual(TEXT("Three people are known"), Summary.KnownCount, 3);
	TestEqual(TEXT("One of them is at the trusted cut"), Summary.TrustedCount, 1);
	TestEqual(TEXT("Nobody friendly yet"), Summary.FriendlyCount, 0);
	TestEqual(TEXT("One of them is a rival"), Summary.RivalCount, 1);
	TestEqual(TEXT("One has facts but no recorded choice"), Summary.UnrecordedCount, 1);

	const TArray<FTerritoryRelationshipSubjectView> Rows = UTerritoryRelationshipLibrary::BuildSubjectRowsForPolicy(World, ETerritoryUnnamedSubjectPolicy::ShowAll);
	TestEqual(TEXT("One row per person"), Rows.Num(), 3);
	for (const FTerritoryRelationshipSubjectView& Row : Rows)
	{
		TestFalse(TEXT("Every row carries the band's word"), Row.BandText.IsEmpty());
		TestTrue(TEXT("Every row's bar is inside 0..1"), Row.StandingFraction >= 0.f && Row.StandingFraction <= 1.f);
	}

	// The memories are the world's rows and the person's own remembered choices, merged newest
	// first with a relative stamp: three facts here, two from the ledger and one standing move.
	const TArray<FTerritoryRelationshipMemoryView> Memories =
		UTerritoryRelationshipLibrary::BuildSubjectMemories(World, Trusted, 0);
	TestEqual(TEXT("Two facts and one remembered choice are listed"), Memories.Num(), 3);
	for (const FTerritoryRelationshipMemoryView& Memory : Memories)
	{
		TestFalse(TEXT("A memory has a headline"), Memory.Headline.IsEmpty());
		TestFalse(TEXT("A memory has a relative stamp"), Memory.RelativeTimeText.IsEmpty());
	}
	for (int32 Index = 1; Index < Memories.Num(); ++Index)
	{
		TestTrue(TEXT("The newest memory is listed first"),
			Memories[Index - 1].GameTimeSeconds >= Memories[Index].GameTimeSeconds);
	}

	// The remembered choice carries no evidence weight: it is the person's memory of a choice,
	// not a fact that happened in the world. Which index it lands on depends on the campaign
	// clock the fixture writes at, so the test finds it by what it is rather than by position.
	int32 ChoiceIndex = INDEX_NONE;
	int32 FactCount = 0;
	for (int32 Index = 0; Index < Memories.Num(); ++Index)
	{
		if (Memories[Index].Weight == 0)
		{
			ChoiceIndex = Index;
		}
		else
		{
			++FactCount;
		}
	}

	TestEqual(TEXT("One memory is the remembered choice"), ChoiceIndex == INDEX_NONE ? 0 : 1, 1);
	TestEqual(TEXT("Two memories are facts from the world"), FactCount, 2);
	if (ChoiceIndex != INDEX_NONE)
	{
		TestTrue(TEXT("The remembered choice says why it was recorded"),
			Memories[ChoiceIndex].Headline.ToString().Contains(TEXT("Helped the watch")));
	}

	TestEqual(TEXT("A person with no fact has no memories"),
		UTerritoryRelationshipLibrary::BuildSubjectMemories(World, FGuid::NewGuid(), 0).Num(), 0);

	return true;
}

/**
 * A repeated dialogue choice must pay its faction reputation exactly once.
 *
 * The standing window already refuses a repeated context id; the composed choice used to walk
 * past that refusal straight into the diplomacy authority, so a conversation the player could
 * replay handed out reputation every time. This test pins the composed half of the rule.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryRepeatedChoicePaysReputationOnceTest,
	"TerritoryFramework.Relationships.Standing.RepeatedChoicePaysReputationOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryRepeatedChoicePaysReputationOnceTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryRelationshipTests::CreateStartedWorld(Context, false);
	if (!TestNotNull(TEXT("A server world can be created"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { TerritoryRelationshipTests::DestroyStartedWorld(World, Context); };

	UTerritoryRelationshipSubsystem* Relationships = TerritoryRelationshipTests::GetRelationships(World);
	if (!TestNotNull(TEXT("The world has a relationship authority"), Relationships))
	{
		return false;
	}

	UTerritoryDiplomacySubsystem* Diplomacy = World->GetSubsystem<UTerritoryDiplomacySubsystem>();
	if (!TestNotNull(TEXT("The world has a diplomacy authority"), Diplomacy))
	{
		return false;
	}

	const FGameplayTag Faction = FGameplayTag::RequestGameplayTag(TEXT("Narrative.Factions.Heroes"), false);
	if (!TestTrue(TEXT("The Heroes faction tag exists"), Faction.IsValid()))
	{
		return false;
	}

	const FGuid Subject = FGuid::NewGuid();
	const FGuid Choice = UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("P0|Replay"));
	const FTerritoryStandingDimensions Dimensions;
	const FText Reason = FText::FromString(TEXT("Kept her promise"));

	const int32 Before = Diplomacy->GetReputation(Faction);

	const FTerritoryStandingMutationResult First = Relationships->ApplyRelationshipChoice(
		Subject, 20, Dimensions, Faction, 15, Choice, Reason);
	TestTrue(TEXT("The first choice is accepted"), First.bSuccess);
	TestFalse(TEXT("The first choice is new"), First.bAlreadyApplied);

	const int32 AfterFirst = Diplomacy->GetReputation(Faction);
	TestEqual(TEXT("The first choice pays its reputation once"), AfterFirst - Before, 15);

	const FTerritoryStandingMutationResult Repeat = Relationships->ApplyRelationshipChoice(
		Subject, 20, Dimensions, Faction, 15, Choice, Reason);
	TestTrue(TEXT("A repeated choice still reports success"), Repeat.bSuccess);
	TestTrue(TEXT("A repeated choice is reported as already applied"), Repeat.bAlreadyApplied);
	TestEqual(TEXT("A repeated choice never pays reputation twice"),
		Diplomacy->GetReputation(Faction) - AfterFirst, 0);
	TestEqual(TEXT("A repeated choice never moves standing twice"), Repeat.Entry.Standing, 20);
	TestEqual(TEXT("A repeated choice is not counted twice"), Repeat.Entry.ChangeCount, 1);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
