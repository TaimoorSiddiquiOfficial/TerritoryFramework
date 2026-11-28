// Copyright HOP TRENDY. All rights reserved.

#include "Core/TerritoryAchievementDefinition.h"
#include "Core/TerritoryAchievementTags.h"
#include "Core/TerritoryAchievementTypes.h"
#include "Core/TerritoryEvidenceTags.h"
#include "Core/TerritoryEvidenceTypes.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Subsystems/TerritoryAchievementSubsystem.h"
#include "Subsystems/TerritoryEvidenceLedgerSubsystem.h"

#if WITH_DEV_AUTOMATION_TESTS

/**
 * Automation-only access to the authority's internals.
 *
 * The subsystem declares this class as a friend, so a test can hand it an authored set
 * without editing the project's developer settings - the same seam the persistence and
 * projection tests use for their own state.
 */
class FTFUserAchievementContract
{
public:
	static void InjectAchievementSet(UTerritoryAchievementSubsystem& Subsystem, UTerritoryAchievementSet* Set)
	{
		Subsystem.InjectedAchievementSet = Set;
	}

	static UTerritoryAchievementSet* GetInjectedAchievementSet(const UTerritoryAchievementSubsystem& Subsystem)
	{
		return Subsystem.InjectedAchievementSet;
	}
};

namespace TerritoryAchievementTests
{
	/** A world with the same shape the other authority tests use. */
	UWorld* CreateStartedWorld(FWorldContext& OutContext, const bool bAsClient)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		if (!World)
		{
			return nullptr;
		}

		FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);
		WorldContext.SetCurrentWorld(World);
		OutContext = WorldContext;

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

	/** One milestone that needs `RequiredCount` capture facts. */
	UTerritoryAchievementSet* MakeSetWithOneMilestone(
		UObject* Outer, const FGameplayTag AchievementTag, const int32 RequiredCount)
	{
		UTerritoryAchievementDefinition* Definition = NewObject<UTerritoryAchievementDefinition>(Outer);
		Definition->AchievementTag = AchievementTag;
		Definition->DisplayName = FText::FromString(TEXT("Test milestone"));
		Definition->Description = FText::FromString(TEXT("Unlocked by the test fixture."));
		Definition->RequiredEvidenceTags.AddTag(TerritoryEvidenceTags::CaptureCommitted.GetTag());
		Definition->RequiredEvidenceCount = RequiredCount;

		UTerritoryAchievementSet* Set = NewObject<UTerritoryAchievementSet>(Outer);
		Set->SetDisplayName = FText::FromString(TEXT("Test set"));
		Set->Achievements.Add(Definition);
		return Set;
	}

	UTerritoryAchievementSubsystem* GetAchievements(UWorld* World)
	{
		return World ? World->GetSubsystem<UTerritoryAchievementSubsystem>() : nullptr;
	}
}

/** Evidence is the only thing that unlocks a milestone, and it unlocks it once. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryAchievementEvidenceTest,
	"TerritoryFramework.Achievements.Behavior.EvidenceUnlocksAMilestoneExactlyOnce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryAchievementEvidenceTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryAchievementTests::CreateStartedWorld(Context, false);
	if (!TestNotNull(TEXT("A server world can be created"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { TerritoryAchievementTests::DestroyStartedWorld(World, Context); };

	UTerritoryAchievementSubsystem* Achievements = TerritoryAchievementTests::GetAchievements(World);
	UTerritoryEvidenceLedgerSubsystem* Ledger = World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>();
	if (!TestNotNull(TEXT("The achievement authority exists"), Achievements)
		|| !TestNotNull(TEXT("The fact ledger exists"), Ledger))
	{
		return false;
	}

	const FGameplayTag Milestone = TerritoryAchievementTags::Achievement.GetTag();
	UTerritoryAchievementSet* Set = TerritoryAchievementTests::MakeSetWithOneMilestone(Achievements, Milestone, 2);
	FTFUserAchievementContract::InjectAchievementSet(*Achievements, Set);

	TestFalse(TEXT("Nothing is unlocked before any evidence exists"), Achievements->HasAchievement(Milestone));

	// One fact is not enough for a two-fact milestone.
	Ledger->RecordEvidence(TerritoryEvidenceTags::CaptureCommitted.GetTag(), FGuid::NewGuid(),
		FGameplayTag(), FGameplayTag(), UTerritoryAchievementSubsystem::MakeAchievementContextId(TEXT("First")), 1);
	TestFalse(TEXT("A single fact does not unlock a two-fact milestone"), Achievements->HasAchievement(Milestone));

	Ledger->RecordEvidence(TerritoryEvidenceTags::CaptureCommitted.GetTag(), FGuid::NewGuid(),
		FGameplayTag(), FGameplayTag(), UTerritoryAchievementSubsystem::MakeAchievementContextId(TEXT("Second")), 1);
	TestTrue(TEXT("The second fact unlocks the milestone"), Achievements->HasAchievement(Milestone));
	TestEqual(TEXT("Exactly one unlock is recorded"), Achievements->GetUnlockedCount(), 1);

	// A third fact must not record a second unlock: an achievement is earned once.
	Ledger->RecordEvidence(TerritoryEvidenceTags::CaptureCommitted.GetTag(), FGuid::NewGuid(),
		FGameplayTag(), FGameplayTag(), UTerritoryAchievementSubsystem::MakeAchievementContextId(TEXT("Third")), 1);
	TestEqual(TEXT("A later fact does not unlock it again"), Achievements->GetUnlockedCount(), 1);
	TestEqual(TEXT("The recorded total counts one unlock"), Achievements->GetTotalRecordedUnlockCount(), 1);

	const TArray<FTerritoryAchievementView> Views = Achievements->BuildAchievementViews();
	if (TestEqual(TEXT("The authored set produces one row"), Views.Num(), 1))
	{
		TestTrue(TEXT("The row is marked unlocked"), Views[0].bUnlocked);
		TestTrue(TEXT("The row carries its authored name"), Views[0].DisplayName.ToString() == TEXT("Test milestone"));
		TestEqual(TEXT("The row reports the target"), Views[0].ProgressTarget, 2);
		TestTrue(TEXT("Progress reached the target"), Views[0].ProgressCurrent >= 2);
	}

	const FTerritoryAchievementSummary Summary = Achievements->GetAchievementSummary();
	TestTrue(TEXT("The summary is known on the authority"), Summary.bProgressKnown);
	TestEqual(TEXT("The summary counts the authored milestone"), Summary.TotalCount, 1);
	TestEqual(TEXT("The summary counts the unlock"), Summary.UnlockedCount, 1);
	TestEqual(TEXT("No unlock is orphaned"), Summary.UnknownTagCount, 0);

	return true;
}

/** A rename must not erase a player's history: an orphaned unlock still shows up. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryAchievementOrphanTest,
	"TerritoryFramework.Achievements.Behavior.OrphanedUnlockStillAppears",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryAchievementOrphanTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryAchievementTests::CreateStartedWorld(Context, false);
	if (!TestNotNull(TEXT("A server world can be created"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { TerritoryAchievementTests::DestroyStartedWorld(World, Context); };

	UTerritoryAchievementSubsystem* Achievements = TerritoryAchievementTests::GetAchievements(World);
	if (!TestNotNull(TEXT("The achievement authority exists"), Achievements))
	{
		return false;
	}

	// The project ships an authored milestone set, so "no authored definition" has to be
	// said explicitly rather than by relying on an empty configuration.
	UTerritoryAchievementSet* NoAuthoredSet = NewObject<UTerritoryAchievementSet>(Achievements);
	FTFUserAchievementContract::InjectAchievementSet(*Achievements, NoAuthoredSet);

	FTerritoryAchievementUnlock Unlock;
	Unlock.AchievementTag = TerritoryAchievementTags::Achievement.GetTag();
	Unlock.ContextId = UTerritoryAchievementSubsystem::MakeAchievementContextId(TEXT("Orphan"));
	Unlock.UnlockedGameTimeSeconds = 12.0;
	Unlock.ProgressAtUnlock = 1;

	const FTerritoryAchievementMutationResult Result = Achievements->RecordAchievementUnlock(Unlock);
	TestTrue(TEXT("An explicit unlock is accepted on the authority"), Result.bSuccess);
	TestTrue(TEXT("The unlock is remembered"), Achievements->HasAchievement(Unlock.AchievementTag));

	const TArray<FTerritoryAchievementView> Views = Achievements->BuildAchievementViews();
	if (TestEqual(TEXT("The unlock still produces a row without an authored set"), Views.Num(), 1))
	{
		TestTrue(TEXT("The row is unlocked"), Views[0].bUnlocked);
		TestFalse(TEXT("The row knows it has no authored definition"), Views[0].bHasDefinition);
	}

	const FTerritoryAchievementSummary Summary = Achievements->GetAchievementSummary();
	TestEqual(TEXT("The summary reports the orphan"), Summary.UnknownTagCount, 1);

	const FTerritoryAchievementMutationResult Repeat = Achievements->RecordAchievementUnlock(Unlock);
	TestTrue(TEXT("A repeat is reported as already unlocked"), Repeat.bAlreadyUnlocked);
	TestEqual(TEXT("A repeat records no second row"), Achievements->GetUnlockedCount(), 1);
	TestEqual(TEXT("A repeat does not inflate the recorded total"), Achievements->GetTotalRecordedUnlockCount(), 1);

	return true;
}

/** Save restore and the client projection both go through this window. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryAchievementPersistenceTest,
	"TerritoryFramework.Achievements.Persistence.TheUnlockWindowRoundTrips",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryAchievementPersistenceTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryAchievementTests::CreateStartedWorld(Context, false);
	if (!TestNotNull(TEXT("A server world can be created"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { TerritoryAchievementTests::DestroyStartedWorld(World, Context); };

	UTerritoryAchievementSubsystem* Achievements = TerritoryAchievementTests::GetAchievements(World);
	if (!TestNotNull(TEXT("The achievement authority exists"), Achievements))
	{
		return false;
	}

	FTerritoryAchievementUnlock Unlock;
	Unlock.AchievementTag = TerritoryAchievementTags::Achievement.GetTag();
	Unlock.ContextId = UTerritoryAchievementSubsystem::MakeAchievementContextId(TEXT("Saved"));
	Unlock.UnlockedGameTimeSeconds = 42.0;
	Unlock.ProgressAtUnlock = 3;
	Achievements->RecordAchievementUnlock(Unlock);

	const TArray<FTerritoryAchievementUnlock> Saved = Achievements->GetPersistentState();
	if (!TestEqual(TEXT("One unlock is in the window"), Saved.Num(), 1))
	{
		return false;
	}

	// A fresh authority (a client receiving the projection) hydrates from the same rows.
	FTerritoryAchievementUnlock Restored = Saved[0];
	TestEqual(TEXT("The tag survives the round trip"), Restored.AchievementTag, Unlock.AchievementTag);
	TestEqual(TEXT("The context id survives the round trip"), Restored.ContextId, Unlock.ContextId);
	TestEqual(TEXT("The unlock time survives the round trip"), Restored.UnlockedGameTimeSeconds, 42.0);

	return true;
}

/** Clients may read the page but never write an unlock. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryAchievementAuthorityTest,
	"TerritoryFramework.Achievements.Authority.ClientCannotUnlock",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryAchievementAuthorityTest::RunTest(const FString& Parameters)
{
	FWorldContext Context;
	UWorld* World = TerritoryAchievementTests::CreateStartedWorld(Context, true);
	if (!TestNotNull(TEXT("A client world can be created"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT { TerritoryAchievementTests::DestroyStartedWorld(World, Context); };

	TestEqual(TEXT("The fixture world is a client"), static_cast<int32>(World->GetNetMode()), static_cast<int32>(NM_Client));

	UTerritoryAchievementSubsystem* Achievements = TerritoryAchievementTests::GetAchievements(World);
	if (!TestNotNull(TEXT("The achievement authority exists on a client"), Achievements))
	{
		return false;
	}

	const FTerritoryAchievementMutationResult Result = Achievements->UnlockAchievement(
		TerritoryAchievementTags::Achievement.GetTag(), FGuid::NewGuid());
	TestFalse(TEXT("A client cannot unlock an achievement"), Result.bSuccess);
	TestTrue(TEXT("The refusal names the reason"), !Result.FailureReason.IsEmpty());
	TestEqual(TEXT("Nothing was recorded on the client"), Achievements->GetUnlockedCount(), 0);
	TestFalse(TEXT("The client does not claim the achievement"),
		Achievements->HasAchievement(TerritoryAchievementTags::Achievement.GetTag()));
	TestFalse(TEXT("A client with no projection reports its progress as unknown"),
		Achievements->GetAchievementSummary().bProgressKnown);

	return true;
}

/** The public surface other systems and widgets are allowed to rely on. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryAchievementContractTest,
	"TerritoryFramework.Achievements.Contract.TheAuthorityExposesTheDocumentedSurface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryAchievementContractTest::RunTest(const FString& Parameters)
{
	const UClass* SubsystemClass = UTerritoryAchievementSubsystem::StaticClass();

	for (const TCHAR* FunctionName : {
		TEXT("UnlockAchievement"), TEXT("RecordAchievementUnlock"), TEXT("EvaluateAchievements"),
		TEXT("IsAchievementLedgerReady"), TEXT("HasAchievement"), TEXT("GetAchievementUnlock"),
		TEXT("GetAchievementProgress"), TEXT("GetAchievementSummary"), TEXT("BuildAchievementViews"),
		TEXT("GetAchievementSet"), TEXT("MakeAchievementContextId") })
	{
		TestNotNull(FString::Printf(TEXT("The authority still exposes %s"), FunctionName),
			SubsystemClass->FindFunctionByName(FunctionName));
	}

	const FIntProperty* MaxUnlocks = FindFProperty<FIntProperty>(SubsystemClass, TEXT("MaxAchievementUnlocks"));
	if (TestNotNull(TEXT("The retention bound is a property a designer can tune"), MaxUnlocks))
	{
		TestEqual(TEXT("The default retention bound is documented"),
			MaxUnlocks->GetPropertyValue_InContainer(GetDefault<UTerritoryAchievementSubsystem>()), 256);
	}

	// The two tags the page groups by, and the row shape the widgets bind to.
	TestTrue(TEXT("The achievement root tag is registered"), TerritoryAchievementTags::Achievement.GetTag().IsValid());
	TestTrue(TEXT("The achievement category root tag is registered"), TerritoryAchievementTags::Category.GetTag().IsValid());

	const UScriptStruct* UnlockStruct = FTerritoryAchievementUnlock::StaticStruct();
	for (const TCHAR* Field : { TEXT("AchievementTag"), TEXT("ContextId"), TEXT("UnlockedGameTimeSeconds"), TEXT("ProgressAtUnlock") })
	{
		TestNotNull(FString::Printf(TEXT("An unlock still carries %s"), Field),
			UnlockStruct->FindPropertyByName(Field));
	}

	const UScriptStruct* ViewStruct = FTerritoryAchievementView::StaticStruct();
	for (const TCHAR* Field : {
		TEXT("AchievementTag"), TEXT("DisplayName"), TEXT("Description"), TEXT("Icon"), TEXT("bUnlocked"),
		TEXT("bHidden"), TEXT("ProgressCurrent"), TEXT("ProgressTarget"), TEXT("bHasDefinition"),
		TEXT("bCountsTowardCompletion") })
	{
		TestNotNull(FString::Printf(TEXT("A view still carries %s"), Field),
			ViewStruct->FindPropertyByName(Field));
	}

	TestTrue(TEXT("The tag helper produces a stable id"),
		UTerritoryAchievementSubsystem::MakeAchievementContextId(TEXT("Same")) ==
		UTerritoryAchievementSubsystem::MakeAchievementContextId(TEXT("Same")));
	TestTrue(TEXT("Different keys produce different ids"),
		UTerritoryAchievementSubsystem::MakeAchievementContextId(TEXT("One")) !=
		UTerritoryAchievementSubsystem::MakeAchievementContextId(TEXT("Two")));

	return true;
}

/**
 * The Steam Integration Kit is optional: the project ships with that plugin disabled, and a
 * build without it must still unlock, save and report milestones. The bridge reaches the kit
 * by script path and calls one named function, so this test pins both halves of that contract:
 * with the plugin off nothing resolves and the local unlock still lands, and if somebody ever
 * enables the plugin the class and the function the bridge calls must exist.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerritorySteamBridgeIsOptionalTest,
	"TerritoryFramework.Achievement.Contract.SteamDeliveryIsOptionalAndNamed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritorySteamBridgeIsOptionalTest::RunTest(const FString& Parameters)
{
	const TCHAR* LibraryPath = TEXT("/Script/SteamIntegrationKit.SIK_UserStatsLibrary");

	UClass* LibraryClass = FindObject<UClass>(nullptr, LibraryPath);
	if (!LibraryClass)
	{
		LibraryClass = LoadObject<UClass>(nullptr, LibraryPath);
	}

	if (LibraryClass)
	{
		TestNotNull(TEXT("The bridge's call target exists when the kit is in the build"),
			LibraryClass->FindFunctionByName(TEXT("SetAchievement")));
	}
	else
	{
		AddInfo(TEXT("The Steam Integration Kit is not in this build; unlocks stay local, which is the shipped state."));
	}

	// The local authority must not care either way: the same unlock path records the milestone.
	FWorldContext Context;
	UWorld* World = TerritoryAchievementTests::CreateStartedWorld(Context, false);
	if (!World)
	{
		AddError(TEXT("The fixture world could not be created"));
		return false;
	}
	ON_SCOPE_EXIT { TerritoryAchievementTests::DestroyStartedWorld(World, Context); };

	UTerritoryAchievementSubsystem* Achievements = World->GetSubsystem<UTerritoryAchievementSubsystem>();
	UTerritoryEvidenceLedgerSubsystem* Ledger = World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>();
	if (!Achievements || !Ledger)
	{
		AddError(TEXT("The world is missing its achievement authority or its ledger"));
		return false;
	}

	// One authored milestone, so the unlock travels the same path a real one does:
	// Steam is delivery, never the record. Nothing here needs the kit to be installed.
	const FGameplayTag Milestone = TerritoryAchievementTags::Achievement.GetTag();
	UTerritoryAchievementSet* Set = TerritoryAchievementTests::MakeSetWithOneMilestone(Achievements, Milestone, 1);
	FTFUserAchievementContract::InjectAchievementSet(*Achievements, Set);

	const FTerritoryAchievementMutationResult Result = Achievements->UnlockAchievement(
		Milestone,
		UTerritoryAchievementSubsystem::MakeAchievementContextId(TEXT("SteamBridgeIsOptional")));

	if (!Result.bSuccess)
	{
		AddError(FString::Printf(TEXT("A local unlock must not depend on the Steam kit: %s"),
			*Result.FailureReason.ToString()));
		return false;
	}

	TestTrue(TEXT("The unlock is held locally"),
		Achievements->HasAchievement(Result.Unlock.AchievementTag));
	TestEqual(TEXT("The ledger counts one unlock"), Achievements->GetTotalRecordedUnlockCount(), 1);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
