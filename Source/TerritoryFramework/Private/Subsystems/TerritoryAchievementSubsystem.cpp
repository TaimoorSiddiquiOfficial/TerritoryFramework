// Copyright HOP TRENDY. All rights reserved.

#include "Subsystems/TerritoryAchievementSubsystem.h"

#include "Core/TerritoryAchievementDefinition.h"
#include "Core/TerritoryAchievementTags.h"
#include "Core/TerritoryDeveloperSettings.h"
#include "Subsystems/TerritoryEvidenceLedgerSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameplayTagsManager.h"
#include "TerritoryFramework.h"

namespace
{
	/** Mirrors the fact ledger and diplomacy gates: a non-client world is authoritative. */
	bool CanMutateAchievements(const UWorld* World)
	{
		return World && World->GetNetMode() != NM_Client;
	}

	FGameplayTag EnsureAchievementTagRegistered(const FGameplayTag& Tag)
	{
		if (!Tag.IsValid())
		{
			return Tag;
		}

		UGameplayTagsManager& Manager = UGameplayTagsManager::Get();
		const FName TagName = Tag.GetTagName();
		if (Manager.RequestGameplayTag(TagName, /*ErrorIfNotFound=*/false).IsValid())
		{
			return Tag;
		}

		return Manager.AddNativeGameplayTag(TagName, TEXT("Authored territory achievement tag."));
	}

	/** The leaf of a tag, used when an achievement has no authored name yet. */
	FString GetTagLeaf(const FGameplayTag& Tag)
	{
		const FString TagString = Tag.ToString();
		int32 LastDot = INDEX_NONE;
		if (TagString.FindLastChar(TEXT('.'), LastDot) && TagString.Len() > LastDot + 1)
		{
			return TagString.RightChop(LastDot + 1);
		}
		return TagString;
	}
}

FGuid UTerritoryAchievementSubsystem::MakeAchievementContextId(const FString& Key)
{
	// Namespaced so an achievement key can never collide with a fact or collectible one.
	return FGuid::NewDeterministicGuid(TEXT("TerritoryFramework.AchievementContext|") + Key);
}

void UTerritoryAchievementSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Unlocks.Reset();
	bUnlocksKnown = false;
	TotalRecordedUnlocks = 0;
	EvictedUnlocks = 0;
	bSteamUnavailableLogged = false;
}

void UTerritoryAchievementSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (UTerritoryEvidenceLedgerSubsystem* Ledger = World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>())
		{
			Ledger->OnEvidenceRecorded.RemoveDynamic(this, &UTerritoryAchievementSubsystem::HandleEvidenceRecorded);
		}
	}

	OnAchievementUnlocked.Clear();
	Unlocks.Empty();
	bUnlocksKnown = false;

	Super::Deinitialize();
}

void UTerritoryAchievementSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// A server owns the unlocks, so "nothing earned yet" is a real answer there. A client
	// replica must wait for ATerritoryWorldState to hydrate it; until then an empty read
	// means unknown, not absent (AGENTS.md §4.2).
	if (InWorld.GetNetMode() != NM_Client)
	{
		bUnlocksKnown = true;
	}

	// Every unlock is derived from the fact ledger, so the authority listens to it instead of
	// asking each gameplay system to report milestones by hand.
	if (UTerritoryEvidenceLedgerSubsystem* Ledger = InWorld.GetSubsystem<UTerritoryEvidenceLedgerSubsystem>())
	{
		Ledger->OnEvidenceRecorded.AddDynamic(this, &UTerritoryAchievementSubsystem::HandleEvidenceRecorded);

		// Facts recorded before this world began play (a save restore, a seeded fixture) still
		// have to be able to complete a milestone.
		if (InWorld.GetNetMode() != NM_Client)
		{
			EvaluateAchievements();
		}
	}
}

void UTerritoryAchievementSubsystem::HandleEvidenceRecorded(const FTerritoryEvidenceRecord& Record)
{
	// One fact can complete several achievements, and the count is cheap over the
	// bounded ledger, so the whole set is re-evaluated instead of tracking indices.
	if (CanMutateAchievements(GetWorld()))
	{
		EvaluateAchievements();
	}
}

bool UTerritoryAchievementSubsystem::IsAchievementLedgerReady() const
{
	return bUnlocksKnown;
}

int32 UTerritoryAchievementSubsystem::FindExistingUnlockIndex(const FGameplayTag AchievementTag) const
{
	for (int32 Index = 0; Index < Unlocks.Num(); ++Index)
	{
		if (Unlocks[Index].AchievementTag == AchievementTag)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

FTerritoryAchievementMutationResult UTerritoryAchievementSubsystem::UnlockAchievement(FGameplayTag AchievementTag, FGuid ContextId)
{
	FTerritoryAchievementMutationResult Result;

	if (!CanMutateAchievements(GetWorld()))
	{
		Result.FailureReason = NSLOCTEXT("TerritoryAchievements", "NoAuthority",
			"Only the server unlocks an achievement.");
		return Result;
	}

	AchievementTag = EnsureAchievementTagRegistered(AchievementTag);
	if (!AchievementTag.IsValid())
	{
		Result.FailureReason = NSLOCTEXT("TerritoryAchievements", "NoTag",
			"An achievement unlock needs a tag; this call had none.");
		return Result;
	}

	const UTerritoryAchievementDefinition* Definition = nullptr;
	if (const UTerritoryAchievementSet* Set = ResolveAchievementSet())
	{
		TArray<UTerritoryAchievementDefinition*> Definitions;
		Set->LoadDefinitions(Definitions);
		for (UTerritoryAchievementDefinition* Candidate : Definitions)
		{
			if (Candidate && Candidate->AchievementTag == AchievementTag)
			{
				Definition = Candidate;
				break;
			}
		}
	}

	if (!Definition)
	{
		// Recording an unlock nobody authored would show the player a row with no name,
		// no description and no way to make sense of it.
		Result.FailureReason = FText::Format(NSLOCTEXT("TerritoryAchievements", "NoDefinition",
			"The campaign has no authored achievement for '{0}'."),
			FText::FromString(AchievementTag.ToString()));
		return Result;
	}

	const int32 ExistingIndex = FindExistingUnlockIndex(AchievementTag);
	if (ExistingIndex != INDEX_NONE)
	{
		Result.bAlreadyUnlocked = true;
		Result.Unlock = Unlocks[ExistingIndex];
		Result.FailureReason = NSLOCTEXT("TerritoryAchievements", "AlreadyUnlocked",
			"The campaign has already unlocked this achievement.");
		return Result;
	}

	FTerritoryAchievementUnlock Unlock;
	Unlock.AchievementTag = AchievementTag;
	Unlock.ContextId = ContextId.IsValid()
		? ContextId
		: MakeAchievementContextId(AchievementTag.ToString());
	Unlock.UnlockedGameTimeSeconds = GetCampaignGameTime();

	int32 Target = 1;
	Unlock.ProgressAtUnlock = FMath::Max(1, GetAchievementProgress(AchievementTag, Target));

	Unlocks.Add(Unlock);
	++TotalRecordedUnlocks;
	EnforceRetention();

	Result.bSuccess = true;
	Result.Unlock = Unlock;

	UE_LOG(LogTerritory, Display, TEXT("[Achievements] unlocked '%s' at %.1f s."),
		*AchievementTag.ToString(),
		Unlock.UnlockedGameTimeSeconds);

	DeliverUnlockToSteam(Unlock);
	OnAchievementUnlocked.Broadcast(Unlock);
	return Result;
}

FTerritoryAchievementMutationResult UTerritoryAchievementSubsystem::RecordAchievementUnlock(const FTerritoryAchievementUnlock& Unlock)
{
	FTerritoryAchievementMutationResult Result;

	if (!CanMutateAchievements(GetWorld()))
	{
		Result.FailureReason = NSLOCTEXT("TerritoryAchievements", "NoAuthorityRestore",
			"Only the server records an achievement unlock.");
		return Result;
	}

	if (!Unlock.AchievementTag.IsValid())
	{
		Result.FailureReason = NSLOCTEXT("TerritoryAchievements", "RestoreWithoutTag",
			"A restored unlock has no tag, so it cannot be matched to an achievement.");
		return Result;
	}

	if (FindExistingUnlockIndex(Unlock.AchievementTag) != INDEX_NONE)
	{
		Result.bAlreadyUnlocked = true;
		Result.FailureReason = NSLOCTEXT("TerritoryAchievements", "RestoreDuplicate",
			"The campaign already has this unlock.");
		return Result;
	}

	Unlocks.Add(Unlock);
	++TotalRecordedUnlocks;
	EnforceRetention();

	Result.bSuccess = true;
	Result.Unlock = Unlock;
	return Result;
}

int32 UTerritoryAchievementSubsystem::CountEvidenceFor(const UTerritoryAchievementDefinition& Definition, FTerritoryEvidenceRecord* OutNewestMatch) const
{
	const UWorld* World = GetWorld();
	if (!World || Definition.RequiredEvidenceTags.IsEmpty())
	{
		return 0;
	}

	const UTerritoryEvidenceLedgerSubsystem* Ledger = World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>();
	if (!Ledger || !Ledger->IsEvidenceLedgerReady())
	{
		// Unknown progress must not read as "no progress": the caller keeps the
		// achievement locked and the page says progress is not known yet.
		return 0;
	}

	int32 Count = 0;
	double NewestTime = -1.0;
	for (const FTerritoryEvidenceRecord& Record : Ledger->GetEvidenceRecords())
	{
		if (!Record.EvidenceTag.IsValid() || !Record.EvidenceTag.MatchesAny(Definition.RequiredEvidenceTags))
		{
			continue;
		}

		++Count;
		if (OutNewestMatch && Record.GameTimeSeconds >= NewestTime)
		{
			NewestTime = Record.GameTimeSeconds;
			*OutNewestMatch = Record;
		}
	}

	return Count;
}

int32 UTerritoryAchievementSubsystem::EvaluateAchievements()
{
	if (!CanMutateAchievements(GetWorld()))
	{
		return 0;
	}

	const UTerritoryAchievementSet* Set = ResolveAchievementSet();
	if (!Set)
	{
		return 0;
	}

	TArray<UTerritoryAchievementDefinition*> Definitions;
	Set->LoadDefinitions(Definitions);

	int32 UnlockedNow = 0;
	for (UTerritoryAchievementDefinition* Definition : Definitions)
	{
		if (!Definition || !Definition->AchievementTag.IsValid())
		{
			continue;
		}

		if (FindExistingUnlockIndex(Definition->AchievementTag) != INDEX_NONE)
		{
			continue;
		}

		if (Definition->RequiredEvidenceTags.IsEmpty())
		{
			// No evidence recipe: this one waits for an explicit server decision.
			continue;
		}

		FTerritoryEvidenceRecord NewestMatch;
		const int32 Count = CountEvidenceFor(*Definition, &NewestMatch);
		if (Count < FMath::Max(1, Definition->RequiredEvidenceCount))
		{
			continue;
		}

		// The unlock is attributed to the fact that completed it, so a save can be
		// diffed against the ledger entry that produced it.
		const FTerritoryAchievementMutationResult Result = UnlockAchievement(Definition->AchievementTag, NewestMatch.ContextId);
		if (Result.bSuccess)
		{
			++UnlockedNow;
		}
	}

	return UnlockedNow;
}

bool UTerritoryAchievementSubsystem::HasAchievement(FGameplayTag AchievementTag) const
{
	return FindExistingUnlockIndex(AchievementTag) != INDEX_NONE;
}

bool UTerritoryAchievementSubsystem::GetAchievementUnlock(FGameplayTag AchievementTag, FTerritoryAchievementUnlock& OutUnlock) const
{
	const int32 Index = FindExistingUnlockIndex(AchievementTag);
	if (Index == INDEX_NONE)
	{
		return false;
	}

	OutUnlock = Unlocks[Index];
	return true;
}

TArray<FTerritoryAchievementUnlock> UTerritoryAchievementSubsystem::GetAchievementUnlocks() const
{
	return Unlocks;
}

int32 UTerritoryAchievementSubsystem::GetUnlockedCount() const
{
	return Unlocks.Num();
}

int32 UTerritoryAchievementSubsystem::GetEvictedUnlockCount() const
{
	return EvictedUnlocks;
}

int32 UTerritoryAchievementSubsystem::GetTotalRecordedUnlockCount() const
{
	return TotalRecordedUnlocks;
}

int32 UTerritoryAchievementSubsystem::GetAchievementProgress(FGameplayTag AchievementTag, int32& OutTarget) const
{
	OutTarget = 1;

	const UTerritoryAchievementSet* Set = ResolveAchievementSet();
	if (!Set)
	{
		return 0;
	}

	TArray<UTerritoryAchievementDefinition*> Definitions;
	Set->LoadDefinitions(Definitions);
	for (UTerritoryAchievementDefinition* Definition : Definitions)
	{
		if (!Definition || Definition->AchievementTag != AchievementTag)
		{
			continue;
		}

		OutTarget = FMath::Max(1, Definition->RequiredEvidenceCount);
		if (HasAchievement(AchievementTag))
		{
			OutTarget = FMath::Max(OutTarget, 1);
		}
		return CountEvidenceFor(*Definition);
	}

	return 0;
}

FTerritoryAchievementSummary UTerritoryAchievementSubsystem::GetAchievementSummary() const
{
	FTerritoryAchievementSummary Summary;

	// The window itself is the first thing that has to be known: an unloaded authority
	// reports nothing rather than claiming zero progress.
	if (!bUnlocksKnown)
	{
		return Summary;
	}

	// Rows the campaign holds are always counted, even with no authored set: hiding them
	// would make a save with milestones look emptier than it is.
	Summary.UnlockedCount = Unlocks.Num();

	const UTerritoryAchievementSet* Set = ResolveAchievementSet();
	if (!Set)
	{
		// Nothing is authored, so every held unlock is an orphan by definition.
		Summary.UnknownTagCount = Unlocks.Num();
		return Summary;
	}

	TArray<UTerritoryAchievementDefinition*> Definitions;
	Set->LoadDefinitions(Definitions);
	if (Definitions.Num() == 0)
	{
		Summary.UnknownTagCount = Unlocks.Num();
		return Summary;
	}

	Summary.bProgressKnown = true;
	Summary.UnlockedCount = 0;
	TSet<FGameplayTag> DefinitionTags;
	for (const UTerritoryAchievementDefinition* Definition : Definitions)
	{
		if (!Definition || !Definition->AchievementTag.IsValid())
		{
			continue;
		}

		DefinitionTags.Add(Definition->AchievementTag);

		if (!Definition->bCountsTowardCompletion)
		{
			continue;
		}

		++Summary.TotalCount;
		if (HasAchievement(Definition->AchievementTag))
		{
			++Summary.UnlockedCount;
		}
	}

	for (const FTerritoryAchievementUnlock& Unlock : Unlocks)
	{
		if (DefinitionTags.Contains(Unlock.AchievementTag))
		{
			continue;
		}

		// Counted separately rather than folded into the fraction, so a renamed tag
		// cannot make "12 / 30" look like progress the player did not make.
		++Summary.UnknownTagCount;
	}

	return Summary;
}

TArray<FTerritoryAchievementView> UTerritoryAchievementSubsystem::BuildAchievementViews() const
{
	TArray<FTerritoryAchievementView> Views;

	const UTerritoryAchievementSet* Set = ResolveAchievementSet();
	TArray<UTerritoryAchievementDefinition*> Definitions;
	TArray<FGameplayTag> AuthoredTags;
	if (Set)
	{
		Set->LoadDefinitions(Definitions);
	}

	for (const UTerritoryAchievementDefinition* Definition : Definitions)
	{
		if (!Definition || !Definition->AchievementTag.IsValid())
		{
			continue;
		}

		FTerritoryAchievementView View;
		View.AchievementTag = Definition->AchievementTag;
		View.bHasDefinition = true;
		View.bCountsTowardCompletion = Definition->bCountsTowardCompletion;
		View.bHidden = Definition->bHidden;

		FTerritoryAchievementUnlock Unlock;
		View.bUnlocked = GetAchievementUnlock(Definition->AchievementTag, Unlock);
		View.UnlockedGameTimeSeconds = View.bUnlocked ? Unlock.UnlockedGameTimeSeconds : 0.0;

		View.ProgressTarget = FMath::Max(1, Definition->RequiredEvidenceCount);
		View.ProgressCurrent = View.bUnlocked
			? View.ProgressTarget
			: CountEvidenceFor(*Definition);

		if (Definition->bHidden && !View.bUnlocked)
		{
			// A secret the page spells out is not a secret: only the tag leaf is shown
			// until the campaign actually earns it.
			View.DisplayName = FText::FromString(GetTagLeaf(Definition->AchievementTag));
			View.Description = FText::GetEmpty();
		}
		else
		{
			View.DisplayName = Definition->DisplayName.IsEmpty()
				? FText::FromString(GetTagLeaf(Definition->AchievementTag))
				: Definition->DisplayName;
			View.Description = Definition->Description;
		}

		if (!Definition->bHidden || View.bUnlocked)
		{
			View.Icon = Definition->Icon;
		}

		AuthoredTags.Add(Definition->AchievementTag);
		Views.Add(View);
	}

	for (const FTerritoryAchievementUnlock& Unlock : Unlocks)
	{
		if (AuthoredTags.Contains(Unlock.AchievementTag))
		{
			continue;
		}

		// An unlock whose tag is no longer authored still belongs to the campaign's
		// history: hiding it would let a rename erase something the player earned.
		FTerritoryAchievementView View;
		View.AchievementTag = Unlock.AchievementTag;
		View.DisplayName = FText::FromString(GetTagLeaf(Unlock.AchievementTag));
		View.bUnlocked = true;
		View.bHasDefinition = false;
		View.UnlockedGameTimeSeconds = Unlock.UnlockedGameTimeSeconds;
		View.ProgressCurrent = FMath::Max(1, Unlock.ProgressAtUnlock);
		View.ProgressTarget = FMath::Max(1, Unlock.ProgressAtUnlock);
		Views.Add(View);
	}

	return Views;
}

UTerritoryAchievementSet* UTerritoryAchievementSubsystem::GetAchievementSet() const
{
	return ResolveAchievementSet();
}

UTerritoryAchievementSet* UTerritoryAchievementSubsystem::ResolveAchievementSet() const
{
	// A test (or a tool) may inject the set instead of relying on the project's
	// developer settings; the authority then behaves exactly as it does in game.
	if (InjectedAchievementSet)
	{
		return InjectedAchievementSet;
	}

	const UTerritoryDeveloperSettings* Settings = GetDefault<UTerritoryDeveloperSettings>();
	if (!Settings)
	{
		return nullptr;
	}

	return Settings->AchievementSet.LoadSynchronous();
}

double UTerritoryAchievementSubsystem::GetCampaignGameTime() const
{
	// One recipe, one answer: the fact ledger already resolves Narrative's campaign
	// clock, so achievements read the same number instead of inventing a second one.
	return UTerritoryEvidenceLedgerSubsystem::ResolveCampaignGameTime(this);
}

void UTerritoryAchievementSubsystem::EnforceRetention()
{
	if (MaxAchievementUnlocks <= 0 || Unlocks.Num() <= MaxAchievementUnlocks)
	{
		return;
	}

	const int32 Excess = Unlocks.Num() - MaxAchievementUnlocks;
	Unlocks.RemoveAt(0, Excess);
	EvictedUnlocks += Excess;

	UE_LOG(LogTerritory, Warning,
		TEXT("[Achievements] unlocks exceeded %d row(s); evicted %d oldest unlock(s). Recorded %d, evicted %d."),
		MaxAchievementUnlocks, Excess, TotalRecordedUnlocks, EvictedUnlocks);
}

void UTerritoryAchievementSubsystem::RestorePersistentState(const TArray<FTerritoryAchievementUnlock>& InUnlocks)
{
	Unlocks = InUnlocks;
	bUnlocksKnown = true;
}

void UTerritoryAchievementSubsystem::DeliverUnlockToSteam(const FTerritoryAchievementUnlock& Unlock) const
{
	// Reflection, not a link dependency: the Steam Integration Kit ships outside this
	// plugin, so a build without it must still compile, run and keep its achievements.
	UClass* LibraryClass = FindObject<UClass>(nullptr, TEXT("/Script/SteamIntegrationKit.SIK_UserStatsLibrary"));
	if (!LibraryClass)
	{
		LibraryClass = LoadObject<UClass>(nullptr, TEXT("/Script/SteamIntegrationKit.SIK_UserStatsLibrary"));
	}

	UFunction* SetAchievementFunction = LibraryClass ? LibraryClass->FindFunctionByName(TEXT("SetAchievement")) : nullptr;
	if (!LibraryClass || !SetAchievementFunction)
	{
		if (!bSteamUnavailableLogged)
		{
			bSteamUnavailableLogged = true;
			UE_LOG(LogTerritory, Display,
				TEXT("[Achievements] the Steam integration plugin is not in this build; unlocks stay local."));
		}
		return;
	}

	FString SteamId = Unlock.AchievementTag.ToString();
	if (const UTerritoryAchievementSet* Set = ResolveAchievementSet())
	{
		TArray<UTerritoryAchievementDefinition*> Definitions;
		Set->LoadDefinitions(Definitions);
		for (const UTerritoryAchievementDefinition* Definition : Definitions)
		{
			if (Definition && Definition->AchievementTag == Unlock.AchievementTag)
			{
				SteamId = Definition->GetSteamAchievementId();
				break;
			}
		}
	}

	struct FSetAchievementParams
	{
		FString AchievementName;
	};

	FSetAchievementParams Params;
	Params.AchievementName = SteamId;

	// A static BlueprintCallable library function is invoked through its class default
	// object; the parameter struct carries only the function's own arguments.
	LibraryClass->GetDefaultObject()->ProcessEvent(SetAchievementFunction, &Params);

	UE_LOG(LogTerritory, Display, TEXT("[Achievements] delivered '%s' to Steam as '%s'."),
		*Unlock.AchievementTag.ToString(), *SteamId);
}
