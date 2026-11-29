// Copyright HOP TRENDY. All rights reserved.

#include "UI/TerritoryDossierStatistics.h"

#include "Core/TerritoryAchievementTypes.h"
#include "Core/TerritoryCollectibleTypes.h"
#include "Core/TerritoryEvidenceTags.h"
#include "Core/TerritoryEvidenceTypes.h"
#include "Subsystems/TerritoryAchievementSubsystem.h"
#include "Subsystems/TerritoryCollectibleSubsystem.h"
#include "Subsystems/TerritoryEvidenceLedgerSubsystem.h"

#define LOCTEXT_NAMESPACE "TerritoryDossierStatistics"

namespace TerritoryDossierStatisticsPrivate
{
	/** One named line: the tag it counts and the words the player reads. */
	struct FNamedEvidenceCount
	{
		FGameplayTag Tag;
		FText Label;
	};

	const UTerritoryEvidenceLedgerSubsystem* ResolveLedger(const UObject* WorldContextObject)
	{
		if (!WorldContextObject)
		{
			return nullptr;
		}

		const UWorld* World = GEngine
			? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
			: nullptr;
		return World ? World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>() : nullptr;
	}

	FText LeafName(const FGameplayTag& Tag)
	{
		const FString Name = Tag.ToString();
		int32 Dot = INDEX_NONE;
		if (Name.FindLastChar(TEXT('.'), Dot) && Dot + 1 < Name.Len())
		{
			return FText::FromString(Name.Mid(Dot + 1));
		}
		return FText::FromString(Name);
	}
}

TArray<FTerritoryCampaignStatistic> UTerritoryDossierStatisticsLibrary::BuildCampaignStatistics(
	const UObject* WorldContextObject)
{
	TArray<FTerritoryCampaignStatistic> Statistics;

	const UTerritoryEvidenceLedgerSubsystem* Ledger = TerritoryDossierStatisticsPrivate::ResolveLedger(WorldContextObject);
	if (!Ledger || !Ledger->IsEvidenceLedgerReady())
	{
		// An empty array is the honest answer: the caller shows "not known yet" rather than a row
		// of zeros that would read as a campaign in which nothing ever happened.
		return Statistics;
	}

	TMap<FGameplayTag, int32> CountsByTag;
	for (const FTerritoryEvidenceRecord& Record : Ledger->GetEvidenceRecords())
	{
		CountsByTag.FindOrAdd(Record.EvidenceTag)++;
	}

	// The ten tags the campaign records today, in the order a player would ask about them.
	const TerritoryDossierStatisticsPrivate::FNamedEvidenceCount Named[] =
	{
		{ TerritoryEvidenceTags::CaptureCommitted.GetTag(), LOCTEXT("StatCaptures", "Territories captured") },
		{ TerritoryEvidenceTags::CaptureLost.GetTag(), LOCTEXT("StatCapturesLost", "Territories lost") },
		{ TerritoryEvidenceTags::GuardKilled.GetTag(), LOCTEXT("StatGuardsKilled", "Guards killed") },
		{ TerritoryEvidenceTags::AttackerKilled.GetTag(), LOCTEXT("StatAttackersKilled", "Attackers killed") },
		{ TerritoryEvidenceTags::QuestCompleted.GetTag(), LOCTEXT("StatQuests", "Quests completed") },
		{ TerritoryEvidenceTags::DialogueCompleted.GetTag(), LOCTEXT("StatDialogues", "Conversations completed") },
		{ TerritoryEvidenceTags::TreatySigned.GetTag(), LOCTEXT("StatTreaties", "Treaties signed") },
		{ TerritoryEvidenceTags::TreatyBroken.GetTag(), LOCTEXT("StatTreatiesBroken", "Treaties broken") },
		{ TerritoryEvidenceTags::StealthExposed.GetTag(), LOCTEXT("StatExposed", "Times you were exposed") },
		{ TerritoryEvidenceTags::DisguiseCompromised.GetTag(), LOCTEXT("StatDisguises", "Disguises compromised") },
	};

	for (const TerritoryDossierStatisticsPrivate::FNamedEvidenceCount& Named1 : Named)
	{
		if (!Named1.Tag.IsValid())
		{
			continue;
		}

		const int32* Count = CountsByTag.Find(Named1.Tag);
		FTerritoryCampaignStatistic Row;
		Row.Label = Named1.Label;
		Row.Value = Count ? *Count : 0;
		Row.ValueText = FText::AsNumber(Row.Value);
		Row.bKnown = true;
		Statistics.Add(Row);

		CountsByTag.Remove(Named1.Tag);
	}

	// Any tag the named list does not know yet still gets a line: an evidence tag added later
	// must show up here rather than disappear from the page.
	for (const TPair<FGameplayTag, int32>& Remaining : CountsByTag)
	{
		FTerritoryCampaignStatistic Row;
		Row.Label = TerritoryDossierStatisticsPrivate::LeafName(Remaining.Key);
		Row.Value = Remaining.Value;
		Row.ValueText = FText::AsNumber(Row.Value);
		Row.bKnown = true;
		Statistics.Add(Row);
	}

	// The campaign clock is the last line: it is time, not an incident count.
	const double ElapsedSeconds = UTerritoryEvidenceLedgerSubsystem::ResolveCampaignGameTime(WorldContextObject);
	if (ElapsedSeconds > 0.0)
	{
		FTerritoryCampaignStatistic TimeRow;
		TimeRow.Label = LOCTEXT("StatCampaignTime", "Campaign time");
		TimeRow.Value = FMath::FloorToInt(ElapsedSeconds);
		TimeRow.ValueText = FormatCampaignTime(ElapsedSeconds);
		TimeRow.bKnown = true;
		Statistics.Add(TimeRow);
	}

	return Statistics;
}

FText UTerritoryDossierStatisticsLibrary::GetCollectibleProgressLine(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine && WorldContextObject
		? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
		: nullptr;
	const UTerritoryCollectibleSubsystem* Collectibles = World ? World->GetSubsystem<UTerritoryCollectibleSubsystem>() : nullptr;
	if (!Collectibles)
	{
		return LOCTEXT("StatCollectiblesUnknown", "Collectibles: progress is not available here.");
	}

	const FTerritoryCollectibleProgress Progress = Collectibles->GetCollectibleProgress();
	if (!Progress.bProgressKnown)
	{
		return LOCTEXT("StatCollectiblesNoSet", "Collectibles: progress is unknown until a collectible set is authored.");
	}

	if (Progress.UnknownTagCount > 0)
	{
		return FText::Format(
			LOCTEXT("StatCollectiblesWithOrphans", "Found {0} of {1}  |  {2} found item(s) are no longer in the authored set"),
			FText::AsNumber(Progress.FoundCount), FText::AsNumber(Progress.TotalCount), FText::AsNumber(Progress.UnknownTagCount));
	}

	return FText::Format(LOCTEXT("StatCollectibles", "Found {0} of {1}"),
		FText::AsNumber(Progress.FoundCount), FText::AsNumber(Progress.TotalCount));
}

FText UTerritoryDossierStatisticsLibrary::GetAchievementProgressLine(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine && WorldContextObject
		? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull)
		: nullptr;
	const UTerritoryAchievementSubsystem* Achievements = World ? World->GetSubsystem<UTerritoryAchievementSubsystem>() : nullptr;
	if (!Achievements)
	{
		return LOCTEXT("StatAchievementsUnknown", "Achievements: progress is not available here.");
	}

	const FTerritoryAchievementSummary Summary = Achievements->GetAchievementSummary();
	if (!Summary.bProgressKnown)
	{
		return LOCTEXT("StatAchievementsNoSet", "Achievements: progress is unknown until an achievement set is authored.");
	}

	if (Summary.UnknownTagCount > 0)
	{
		return FText::Format(
			LOCTEXT("StatAchievementsWithOrphans", "Earned {0} of {1}  |  {2} unlock(s) are no longer in the authored set"),
			FText::AsNumber(Summary.UnlockedCount), FText::AsNumber(Summary.TotalCount), FText::AsNumber(Summary.UnknownTagCount));
	}

	return FText::Format(LOCTEXT("StatAchievements", "Earned {0} of {1}"),
		FText::AsNumber(Summary.UnlockedCount), FText::AsNumber(Summary.TotalCount));
}

FText UTerritoryDossierStatisticsLibrary::FormatCampaignTime(double Seconds)
{
	const int32 Total = FMath::Max(0, FMath::FloorToInt(Seconds));

	if (Total >= 3600)
	{
		return FText::Format(LOCTEXT("StatTimeHours", "{0} h {1} min"),
			FText::AsNumber(Total / 3600), FText::AsNumber((Total % 3600) / 60));
	}

	if (Total >= 60)
	{
		return FText::Format(LOCTEXT("StatTimeMinutes", "{0} min {1} s"),
			FText::AsNumber(Total / 60), FText::AsNumber(Total % 60));
	}

	return FText::Format(LOCTEXT("StatTimeSeconds", "{0} s"), FText::AsNumber(Total));
}

#undef LOCTEXT_NAMESPACE
