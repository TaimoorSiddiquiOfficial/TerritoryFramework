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
		FText::FromString(TEXT("Kept their word")));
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
		FText::FromString(TEXT("Kept their word")));
	TestTrue(TEXT("A repeat is reported as already applied"), Repeat.bAlreadyApplied);
	TestEqual(TEXT("A repeat does not move standing"), Relationships->GetStanding(Subject), 20);
	TestEqual(TEXT("A repeat records no second change"), Relationships->GetRecordedChangeCount(), 1);

	// A genuinely different choice counts, and a negative one moves the other way.
	const FGuid SecondChoice = UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("TestChoice|Second"));
	TestTrue(TEXT("A second choice is accepted"),
		Relationships->AdjustStanding(Subject, -5, SecondChoice, FText::GetEmpty()).bSuccess);
	TestEqual(TEXT("The second choice moved standing back"), Relationships->GetStanding(Subject), 15);
	TestEqual(TEXT("Two changes are on the record"), Relationships->GetRecordedChangeCount(), 2);

	// Guards that keep a broken call from inventing a person.
	TestFalse(TEXT("A change with no subject is refused"),
		Relationships->AdjustStanding(FGuid(), 10, FGuid::NewGuid(), FText::GetEmpty()).bSuccess);
	TestFalse(TEXT("A change of zero is refused"),
		Relationships->AdjustStanding(Subject, 0, FGuid::NewGuid(), FText::GetEmpty()).bSuccess);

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
			FText::GetEmpty()).bSuccess);
	TestEqual(TEXT("Standing stops at the configured limit"), Relationships->GetStanding(Subject), 25);

	const FTerritoryStandingMutationResult Refused =
		Relationships->AdjustStanding(Subject, 10, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Clamp|Two")),
			FText::GetEmpty());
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

		Relationships->AdjustStanding(SubjectA, 12, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Save|A1")), FText::FromString(TEXT("Helped")));
		Relationships->AdjustStanding(SubjectA, 3, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Save|A2")), FText::FromString(TEXT("Helped again")));
		Relationships->AdjustStanding(SubjectB, -8, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Save|B1")), FText::FromString(TEXT("Robbed")));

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
		Restored->AdjustStanding(SubjectA, 12, UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Save|A1")), FText::GetEmpty());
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
		UTerritoryRelationshipSubsystem::MakeStandingContextId(TEXT("Client|Choice")), FText::GetEmpty());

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

#endif // WITH_DEV_AUTOMATION_TESTS
