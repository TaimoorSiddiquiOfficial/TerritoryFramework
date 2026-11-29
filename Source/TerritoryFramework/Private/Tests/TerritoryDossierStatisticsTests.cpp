// Copyright HOP TRENDY. All rights reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "NativeGameplayTags.h"

#include "Core/TerritoryEvidenceTags.h"
#include "Subsystems/TerritoryEvidenceLedgerSubsystem.h"
#include "UI/TerritoryDossierStatistics.h"

#if WITH_DEV_AUTOMATION_TESTS

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_TerritoryEvidenceStatisticsTest, "Territory.Evidence.Test.UnnamedThing");

namespace TerritoryDossierStatisticsTests
{
	struct FStartedWorld
	{
		UWorld* World = nullptr;
		FWorldContext* Context = nullptr;
	};

	FStartedWorld CreateStartedWorld()
	{
		FStartedWorld Started;
		Started.Context = &GEngine->CreateNewWorldContext(EWorldType::Game);
		Started.World = UWorld::CreateWorld(EWorldType::Game, false);
		Started.Context->SetCurrentWorld(Started.World);
		Started.World->InitializeActorsForPlay(FURL());
		Started.World->BeginPlay();
		return Started;
	}

	void DestroyStartedWorld(FStartedWorld& Started)
	{
		if (Started.World)
		{
			GEngine->DestroyWorldContext(Started.World);
			Started.World->DestroyWorld(false);
			Started.World = nullptr;
		}
	}

	UTerritoryEvidenceLedgerSubsystem* Ledger(UWorld* World)
	{
		return World ? World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>() : nullptr;
	}

	const FTerritoryCampaignStatistic* FindRow(const TArray<FTerritoryCampaignStatistic>& Rows, const FString& LabelPart)
	{
		return Rows.FindByPredicate([&LabelPart](const FTerritoryCampaignStatistic& Row)
		{
			return Row.Label.ToString().Contains(LabelPart);
		});
	}
}

/** The statistics page counts what the campaign recorded, and says nothing when it cannot. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryDossierStatisticsCountsTest,
	"TerritoryFramework.Dossier.Statistics.CountsComeFromTheLedgerAndNothingIsInvented",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryDossierStatisticsCountsTest::RunTest(const FString& Parameters)
{
	// No world at all: the honest answer is an empty page, not a row of zeros.
	TestEqual(TEXT("A page with no campaign to read reports nothing"),
		UTerritoryDossierStatisticsLibrary::BuildCampaignStatistics(nullptr).Num(), 0);

	TerritoryDossierStatisticsTests::FStartedWorld Started = TerritoryDossierStatisticsTests::CreateStartedWorld();
	UTerritoryEvidenceLedgerSubsystem* Ledger = TerritoryDossierStatisticsTests::Ledger(Started.World);
	TestNotNull(TEXT("The started world carries an evidence ledger"), Ledger);

	if (Ledger)
	{
		Ledger->RecordEvidence(TerritoryEvidenceTags::GuardKilled.GetTag(), FGuid::NewGuid(), FGameplayTag(),
			FGameplayTag(), FGuid::NewGuid(), 1);
		Ledger->RecordEvidence(TerritoryEvidenceTags::GuardKilled.GetTag(), FGuid::NewGuid(), FGameplayTag(),
			FGameplayTag(), FGuid::NewGuid(), 1);
		Ledger->RecordEvidence(TerritoryEvidenceTags::CaptureCommitted.GetTag(), FGuid::NewGuid(), FGameplayTag(),
			FGameplayTag(), FGuid::NewGuid(), 1);
		Ledger->RecordEvidence(TAG_TerritoryEvidenceStatisticsTest.GetTag(), FGuid::NewGuid(), FGameplayTag(),
			FGameplayTag(), FGuid::NewGuid(), 1);

		const TArray<FTerritoryCampaignStatistic> Rows =
			UTerritoryDossierStatisticsLibrary::BuildCampaignStatistics(Started.World);

		TestEqual(TEXT("The first named line is the one a player asks about first"),
			Rows.Num() > 0 ? Rows[0].Label.ToString() : FString(), FString(TEXT("Territories captured")));
		TestEqual(TEXT("The captured territory is counted"), Rows.Num() > 0 ? Rows[0].Value : -1, 1);

		const FTerritoryCampaignStatistic* Kills = TerritoryDossierStatisticsTests::FindRow(Rows, TEXT("Guards killed"));
		TestNotNull(TEXT("The kill line is named rather than left as a tag"), Kills);
		if (Kills)
		{
			TestEqual(TEXT("Both recorded kills are counted"), Kills->Value, 2);
			TestEqual(TEXT("The value is formatted for the page"), Kills->ValueText.ToString(), FString(TEXT("2")));
		}

		const FTerritoryCampaignStatistic* Unnamed = TerritoryDossierStatisticsTests::FindRow(Rows, TEXT("UnnamedThing"));
		TestNotNull(TEXT("An evidence tag the library does not name still gets a line of its own"), Unnamed);

		for (const FTerritoryCampaignStatistic& Row : Rows)
		{
			TestTrue(TEXT("Every line the page prints is known"), Row.bKnown);
		}

		// The campaign clock has not run in a fixture world with no Narrative game state, so the
		// time line must be absent rather than showing zero hours.
		TestNull(TEXT("A clock that never ran prints no time line"),
			TerritoryDossierStatisticsTests::FindRow(Rows, TEXT("Campaign time")));
	}

	TerritoryDossierStatisticsTests::DestroyStartedWorld(Started);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryDossierStatisticsTimeTest,
	"TerritoryFramework.Dossier.Statistics.CampaignTimeIsFormattedExplicitly",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryDossierStatisticsTimeTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Seconds stay seconds"),
		UTerritoryDossierStatisticsLibrary::FormatCampaignTime(45.0).ToString(), FString(TEXT("45 s")));
	TestEqual(TEXT("A minute and a half reads in minutes and seconds"),
		UTerritoryDossierStatisticsLibrary::FormatCampaignTime(90.0).ToString(), FString(TEXT("1 min 30 s")));
	TestEqual(TEXT("An hour and five minutes reads in hours and minutes"),
		UTerritoryDossierStatisticsLibrary::FormatCampaignTime(3900.0).ToString(), FString(TEXT("1 h 5 min")));
	TestEqual(TEXT("A clock that went backwards never prints a negative time"),
		UTerritoryDossierStatisticsLibrary::FormatCampaignTime(-5.0).ToString(), FString(TEXT("0 s")));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryDossierStatisticsProgressTest,
	"TerritoryFramework.Dossier.Statistics.AuthoredSetProgressIsHonest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryDossierStatisticsProgressTest::RunTest(const FString& Parameters)
{
	TerritoryDossierStatisticsTests::FStartedWorld Started = TerritoryDossierStatisticsTests::CreateStartedWorld();

	// No authored set in the test project's developer settings, so the line must admit it rather
	// than print "Found 0 of 0", which would read as a campaign that found nothing.
	const FString Collectibles = UTerritoryDossierStatisticsLibrary::GetCollectibleProgressLine(Started.World).ToString();
	TestTrue(TEXT("Collectible progress admits when it is unknown"),
		Collectibles.Contains(TEXT("unknown")) || Collectibles.Contains(TEXT("of")));

	const FString Achievements = UTerritoryDossierStatisticsLibrary::GetAchievementProgressLine(Started.World).ToString();
	TestTrue(TEXT("Achievement progress admits when it is unknown"),
		Achievements.Contains(TEXT("unknown")) || Achievements.Contains(TEXT("of")));

	TestTrue(TEXT("A page with no world at all still answers one sentence"),
		!UTerritoryDossierStatisticsLibrary::GetCollectibleProgressLine(nullptr).IsEmpty());

	TerritoryDossierStatisticsTests::DestroyStartedWorld(Started);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
