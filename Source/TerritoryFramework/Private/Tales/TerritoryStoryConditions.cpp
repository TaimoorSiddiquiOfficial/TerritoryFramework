#include "Tales/TerritoryStoryConditions.h"

#include "Core/TerritoryHierarchy.h"
#include "Core/TerritorySubjectDefinition.h"
#include "Core/TerritoryBlueprintLibrary.h"
#include "Core/TerritoryVolume.h"
#include "Core/TerritoryWorldState.h"
#include "Framework/TerritoryNarrativeProAdapter.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Items/NarrativeItem.h"
#include "Subsystems/TerritoryCounterAttackSubsystem.h"
#include "Subsystems/TerritoryDiplomacySubsystem.h"
#include "Subsystems/TerritoryEconomySubsystem.h"
#include "Subsystems/TerritoryRegistrySubsystem.h"
#include "Subsystems/TerritoryRelationshipSubsystem.h"
#include "Tales/TalesComponent.h"
#include "Tales/TerritoryTalesUtilities.h"
#include "UnrealFramework/NarrativeGameState.h"

namespace
{
	ATerritoryVolume* ResolveLoadedTerritory(UWorld* World, const FGameplayTag& Tag)
	{
		UTerritoryRegistrySubsystem* Registry = World
			? World->GetSubsystem<UTerritoryRegistrySubsystem>() : nullptr;
		return Registry && Tag.IsValid() ? Registry->GetTerritoryByTag(Tag) : nullptr;
	}

	FString EnumDisplayName(const UEnum* Enum, int64 Value, const TCHAR* Fallback)
	{
		return Enum ? Enum->GetDisplayNameTextByValue(Value).ToString() : FString(Fallback);
	}
}

UTerritoryQuestStateCondition::UTerritoryQuestStateCondition()
{
	ConditionFilter = EConditionFilter::CF_DontTarget;
}

bool UTerritoryQuestStateCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	return UTerritoryQuestRulesLibrary::DoesQuestStateMatch(
		NarrativeComponent, QuestClass, RequiredState);
}

FString UTerritoryQuestStateCondition::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Narrative quest %s is %s"), *GetNameSafe(QuestClass.Get()),
		*EnumDisplayName(StaticEnum<ETerritoryQuestStateRequirement>(),
			static_cast<int64>(RequiredState), TEXT("Unknown")));
}

UTerritoryEventContextCondition::UTerritoryEventContextCondition()
{
	ConditionFilter = EConditionFilter::CF_AnyCharacter;
}

bool UTerritoryEventContextCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	const bool bHasValidTarget = IsValid(Target) && !Target->IsActorBeingDestroyed();
	if (bRequireTargetPawn && !bHasValidTarget)
	{
		return false;
	}
	if (bRequirePlayerControlledTarget
		&& (!bHasValidTarget || !Target->IsPlayerControlled()))
	{
		return false;
	}
	if (bRequireAbilitySystemComponent
		&& (!bHasValidTarget
			|| !FTerritoryNarrativeProAdapter::ResolveAbilitySystem(Target)))
	{
		return false;
	}
	if (bRequirePlayerController
		&& (!IsValid(Controller) || Controller->IsActorBeingDestroyed()))
	{
		return false;
	}
	if (bRequireTalesComponent && !IsValid(NarrativeComponent))
	{
		return false;
	}
	return true;
}

FString UTerritoryEventContextCondition::GetGraphDisplayText_Implementation()
{
	TArray<FString> Requirements;
	if (bRequireTargetPawn) Requirements.Add(TEXT("valid target pawn"));
	if (bRequirePlayerControlledTarget) Requirements.Add(TEXT("player-controlled target"));
	if (bRequireAbilitySystemComponent) Requirements.Add(TEXT("target Ability System"));
	if (bRequirePlayerController) Requirements.Add(TEXT("player controller"));
	if (bRequireTalesComponent) Requirements.Add(TEXT("Tales component"));
	return Requirements.IsEmpty()
		? TEXT("Event context: no requirements")
		: FString::Printf(TEXT("Event context requires %s"),
			*FString::Join(Requirements, TEXT(", ")));
}

UTerritoryOwnershipTransitionCondition::UTerritoryOwnershipTransitionCondition()
{
	ConditionFilter = EConditionFilter::CF_DontTarget;
}

bool UTerritoryOwnershipTransitionCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	const ATerritoryVolume* Territory = GetTypedOuter<ATerritoryVolume>();
	return Territory && Territory->IsOwnershipTransitionActive()
		&& Territory->GetTransitionPreviousOwningFaction()
			!= Territory->GetOwningFaction();
}

FString UTerritoryOwnershipTransitionCondition::GetGraphDisplayText_Implementation()
{
	return TEXT("Territory owner changed during this transition");
}

UTerritoryStateCondition::UTerritoryStateCondition()
{
	ConditionFilter = EConditionFilter::CF_DontTarget;
}

bool UTerritoryStateCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	const ATerritoryVolume* Territory = ResolveLoadedTerritory(World, TerritoryToCheck);
	if (Query == ETerritoryStateConditionQuery::Loaded) return IsValid(Territory);
	if (Territory)
	{
		return MatchesState(Territory->GetTerritoryState(), Territory->IsLocked()
			? ETerritoryAvailability::Locked : ETerritoryAvailability::Unlocked);
	}
	const ATerritoryWorldState* Directory = bAllowUnloadedTerritory && World
		? ATerritoryWorldState::FindTerritoryWorldState(World) : nullptr;
	if (!Directory || !TerritoryToCheck.IsValid()) return false;
	const FReplicatedCaptureSummary Row = Directory->GetCaptureSummary(TerritoryToCheck);
	return Row.TerritoryTag == TerritoryToCheck && MatchesState(Row.State, Row.Availability);
}

bool UTerritoryStateCondition::MatchesState(ETerritoryState State,
	ETerritoryAvailability Availability) const
{
	switch (Query)
	{
	case ETerritoryStateConditionQuery::Known: return true;
	case ETerritoryStateConditionQuery::Availability:
		return Availability == RequiredAvailability;
	case ETerritoryStateConditionQuery::PoliticalState:
		return RequiredState == ETerritoryState::Locked
			? Availability == ETerritoryAvailability::Locked : State == RequiredState;
	default: return false;
	}
}

FString UTerritoryStateCondition::GetGraphDisplayText_Implementation()
{
	FString Fact = EnumDisplayName(StaticEnum<ETerritoryStateConditionQuery>(),
		static_cast<int64>(Query), TEXT("Unknown query"));
	if (Query == ETerritoryStateConditionQuery::Availability)
		Fact += TEXT(" = ") + UEnum::GetDisplayValueAsText(RequiredAvailability).ToString();
	if (Query == ETerritoryStateConditionQuery::PoliticalState)
		Fact = RequiredState == ETerritoryState::Locked ? TEXT("local lock = Locked")
			: TEXT("political state = ") + UEnum::GetDisplayValueAsText(RequiredState).ToString();
	return FString::Printf(TEXT("Territory: %s %s [%s]"), *TerritoryToCheck.ToString(), *Fact,
		bAllowUnloadedTerritory && Query != ETerritoryStateConditionQuery::Loaded
			? TEXT("live or campaign directory") : TEXT("loaded actor required"));
}

UTerritoryControlProgressCondition::UTerritoryControlProgressCondition()
{
	ConditionFilter = EConditionFilter::CF_DontTarget;
}

bool UTerritoryControlProgressCondition::CompareValues(float ActualValue,
	ETerritoryFloatComparison Operation, float RequiredValue, float Tolerance)
{
	if (!FMath::IsFinite(ActualValue) || !FMath::IsFinite(RequiredValue)
		|| !FMath::IsFinite(Tolerance)) return false;
	switch (Operation)
	{
	case ETerritoryFloatComparison::NearlyEqual:
		return FMath::IsNearlyEqual(ActualValue, RequiredValue, FMath::Max(0.f, Tolerance));
	case ETerritoryFloatComparison::AtLeast: return ActualValue >= RequiredValue;
	case ETerritoryFloatComparison::AtMost: return ActualValue <= RequiredValue;
	case ETerritoryFloatComparison::GreaterThan: return ActualValue > RequiredValue;
	case ETerritoryFloatComparison::LessThan: return ActualValue < RequiredValue;
	default: return false;
	}
}

bool UTerritoryControlProgressCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	const ATerritoryVolume* Territory = ResolveLoadedTerritory(World, TerritoryToCheck);
	return Territory && (!ContestingFaction.IsValid() || Territory->GetOwnershipData().ContestingFaction == ContestingFaction)
		&& CompareValues(Territory->GetControlProgress() * 100.f, Comparison,
		FMath::Clamp(ProgressPercent, 0.f, 100.f), FMath::Max(0.f, EqualityTolerancePercent));
}

FString UTerritoryControlProgressCondition::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Territory: %s control %s %.1f%% [pressure from: %s]"), *TerritoryToCheck.ToString(),
		*EnumDisplayName(StaticEnum<ETerritoryFloatComparison>(), static_cast<int64>(Comparison), TEXT("Compare")),
		FMath::Clamp(ProgressPercent, 0.f, 100.f), ContestingFaction.IsValid() ? *ContestingFaction.ToString() : TEXT("any faction"));
}

UTerritoryReputationCondition::UTerritoryReputationCondition()
{
	ConditionFilter = EConditionFilter::CF_DontTarget;
}

bool UTerritoryReputationCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	const UTerritoryDiplomacySubsystem* Diplomacy = World
		? World->GetSubsystem<UTerritoryDiplomacySubsystem>() : nullptr;
	const FGameplayTag ResolvedFaction = TerritoryTales::ResolveFaction(this,
		FactionSource, Faction, Target, Controller, NarrativeComponent);
	return Diplomacy && ResolvedFaction.IsValid()
		&& UTerritoryGarrisonCondition::CompareValues(Diplomacy->GetReputation(ResolvedFaction), Comparison, Value);
}

FString UTerritoryReputationCondition::GetGraphDisplayText_Implementation()
{
	const FString FactionText = FactionSource == ETerritoryCaptureFactionSource::ExplicitFaction
		? Faction.ToString() : UEnum::GetDisplayValueAsText(FactionSource).ToString();
	return FString::Printf(TEXT("Reputation: %s %s %d"), *FactionText,
		*EnumDisplayName(StaticEnum<ETerritoryIntegerComparison>(), static_cast<int64>(Comparison), TEXT("Compare")), Value);
}

UTerritoryFactionDistrictHoldingCondition::UTerritoryFactionDistrictHoldingCondition()
{
	ConditionFilter = EConditionFilter::CF_DontTarget;
}

bool UTerritoryFactionDistrictHoldingCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	const FGameplayTag ResolvedFaction = ResolveFaction(Target, Controller);
	if (!World || !ResolvedFaction.IsValid()) return false;

	// A story condition must not decide on an unknown count. A client that has not received the
	// authoritative strategic directory yet would otherwise compare 0 and read another faction's
	// holdings as empty, which can grant or deny a quest for the wrong reason. Failing here keeps
	// the condition false until the directory is genuinely known.
	int32 ClaimedDistricts = 0;
	if (!UTerritoryBlueprintLibrary::TryGetFactionDistrictCount(
		World, ResolvedFaction, ClaimedDistricts))
	{
		return false;
	}

	return UTerritoryGarrisonCondition::CompareValues(ClaimedDistricts, Comparison,
		FMath::Max(0, DistrictCount));
}

UTerritoryWaitTimeCondition::UTerritoryWaitTimeCondition()
{
	ConditionFilter = EConditionFilter::CF_DontTarget;
}

bool UTerritoryWaitTimeCondition::HasWaitFinished(
	double CurrentTimeSeconds, float RequiredWaitSeconds)
{
	return CurrentTimeSeconds >= FMath::Max(0.f, RequiredWaitSeconds);
}

bool UTerritoryWaitTimeCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	if (!World) return false;

	double CurrentTime = World->GetTimeSeconds();
	if (TimeSource == ETerritoryWaitTimeSource::NarrativeCampaignElapsed)
	{
		const ANarrativeGameState* NarrativeGameState =
			Cast<ANarrativeGameState>(World->GetGameState());
		if (!NarrativeGameState) return false;
		CurrentTime = NarrativeGameState->GetAccumulatedTime();
	}
	return HasWaitFinished(CurrentTime, WaitTimeSeconds);
}

FString UTerritoryWaitTimeCondition::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Wait until %s reaches %.1f seconds"),
		TimeSource == ETerritoryWaitTimeSource::NarrativeCampaignElapsed
			? TEXT("saved Narrative campaign time") : TEXT("current World time"),
		FMath::Max(0.f, WaitTimeSeconds));
}

FGameplayTag UTerritoryFactionDistrictHoldingCondition::ResolveFaction(
	APawn* NarrativeTarget, APlayerController* Controller) const
{
	if (FactionSource == ETerritoryCaptureFactionSource::NarrativeTargetFaction)
	{
		return UTerritoryBlueprintLibrary::GetActorPrimaryFaction(
			this, NarrativeTarget);
	}
	if (FactionSource == ETerritoryCaptureFactionSource::ControllerPawnFaction)
	{
		return UTerritoryBlueprintLibrary::GetActorPrimaryFaction(
			this, Controller ? Controller->GetPawn() : nullptr);
	}
	return Faction;
}

FString UTerritoryFactionDistrictHoldingCondition::GetGraphDisplayText_Implementation()
{
	const UEnum* SourceEnum = StaticEnum<ETerritoryCaptureFactionSource>();
	const FString FactionLabel = FactionSource
		== ETerritoryCaptureFactionSource::ExplicitFaction
		? Faction.ToString()
		: EnumDisplayName(SourceEnum, static_cast<int64>(FactionSource),
			TEXT("Dynamic Faction"));
	return FString::Printf(TEXT("Claimed Districts: %s %s %d"), *FactionLabel,
		*EnumDisplayName(StaticEnum<ETerritoryIntegerComparison>(),
			static_cast<int64>(Comparison), TEXT("Compare")), FMath::Max(0, DistrictCount));
}

UTerritoryAssaultCondition::UTerritoryAssaultCondition()
{
	ConditionFilter = EConditionFilter::CF_DontTarget;
}

namespace
{
	/**
	 * Record facts are integers; an authored deployment window is a campaign-time duration in
	 * seconds, so the shared integer comparison cannot represent it exactly.
	 */
	bool CompareSeconds(const double Actual, const ETerritoryIntegerComparison Comparison,
		const double Threshold)
	{
		switch (Comparison)
		{
		case ETerritoryIntegerComparison::Equal: return FMath::IsNearlyEqual(Actual, Threshold);
		case ETerritoryIntegerComparison::NotEqual: return !FMath::IsNearlyEqual(Actual, Threshold);
		case ETerritoryIntegerComparison::AtLeast: return Actual >= Threshold;
		case ETerritoryIntegerComparison::AtMost: return Actual <= Threshold;
		case ETerritoryIntegerComparison::GreaterThan: return Actual > Threshold;
		case ETerritoryIntegerComparison::LessThan: return Actual < Threshold;
		default: return false;
		}
	}
}

const FTerritoryAssaultRecord* UTerritoryAssaultCondition::SelectLatestRecord(
	const TArray<FTerritoryAssaultRecord>& Records)
{
	const FTerritoryAssaultRecord* Best = nullptr;
	for (const FTerritoryAssaultRecord& Candidate : Records)
	{
		if (!Best)
		{
			Best = &Candidate;
			continue;
		}
		const bool bCandidateLive = !Candidate.IsTerminal();
		const bool bBestLive = !Best->IsTerminal();
		if (bCandidateLive != bBestLive)
		{
			if (bCandidateLive) Best = &Candidate;
			continue;
		}
		if (Candidate.EvaluationCycle > Best->EvaluationCycle
			|| (Candidate.EvaluationCycle == Best->EvaluationCycle
				&& Candidate.ScheduledGameTime > Best->ScheduledGameTime)
			|| (Candidate.EvaluationCycle == Best->EvaluationCycle
				&& Candidate.ScheduledGameTime == Best->ScheduledGameTime
				&& Candidate.AssaultID.ToString() > Best->AssaultID.ToString()))
		{
			Best = &Candidate;
		}
	}
	return Best;
}

bool UTerritoryAssaultCondition::MatchesRecord(const FTerritoryAssaultRecord& Record) const
{
	return (!AttackingFaction.IsValid() || Record.AttackingFaction == AttackingFaction)
		&& (ScenarioID.IsNone() || Record.StoryScenarioID == ScenarioID);
}

bool UTerritoryAssaultCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	const UTerritoryCounterAttackSubsystem* Counter = World
		? World->GetSubsystem<UTerritoryCounterAttackSubsystem>() : nullptr;
	if (!Counter || !TerritoryToCheck.IsValid()) return false;

	const ATerritoryVolume* LoadedTerritory = ResolveLoadedTerritory(World, TerritoryToCheck);
	TArray<FTerritoryAssaultRecord> Records = LoadedTerritory
		? Counter->GetAssaultsForTerritoryActor(LoadedTerritory)
		: Counter->GetAssaultsForTerritory(TerritoryToCheck);
	Records.RemoveAll([this](const FTerritoryAssaultRecord& Record) { return !MatchesRecord(Record); });
	if (Query == ETerritoryAssaultConditionQuery::AnyRecorded) return !Records.IsEmpty();
	if (Query == ETerritoryAssaultConditionQuery::AnyPendingOrActive)
	{
		return Records.ContainsByPredicate([](const FTerritoryAssaultRecord& Record)
		{
			return !Record.IsTerminal();
		});
	}
	if (Query == ETerritoryAssaultConditionQuery::PhysicalAssaultActive)
	{
		return Records.ContainsByPredicate([](const FTerritoryAssaultRecord& Record)
		{
			return Record.State == ETerritoryAssaultState::Active
				|| Record.State == ETerritoryAssaultState::RecaptureCountdown;
		});
	}

	const FTerritoryAssaultRecord* Record = SelectLatestRecord(Records);
	if (!Record) return false;
	if (Query == ETerritoryAssaultConditionQuery::LatestState) return Record->State == RequiredState;
	if (Query == ETerritoryAssaultConditionQuery::LatestResolution) return Record->Resolution == RequiredResolution;
	// Authored deployment timing. A record without an authored delay reads as already open and
	// zero seconds remaining, so an undelayed story assault behaves exactly as before.
	const double SecondsUntilDeployment = Record->DeploymentOpensGameTime > 0.0
		? FMath::Max(0.0, Record->DeploymentOpensGameTime - Counter->GetCampaignGameTime())
		: 0.0;
	if (Query == ETerritoryAssaultConditionQuery::DeploymentWindowOpen)
	{
		return SecondsUntilDeployment <= 0.0;
	}
	if (Query == ETerritoryAssaultConditionQuery::SecondsUntilDeployment)
	{
		return CompareSeconds(SecondsUntilDeployment, Comparison,
			static_cast<double>(FMath::Max(0.f, SecondsThreshold)));
	}

	int32 ActualValue = 0;
	switch (Query)
	{
	case ETerritoryAssaultConditionQuery::PlannedAttackers: ActualValue = Record->PlannedForce; break;
	case ETerritoryAssaultConditionQuery::LivingAttackers: ActualValue = Record->AliveForce; break;
	case ETerritoryAssaultConditionQuery::PendingReserveAttackers: ActualValue = Record->PendingReserveForce; break;
	case ETerritoryAssaultConditionQuery::KilledAttackers: ActualValue = Record->KilledForce; break;
	case ETerritoryAssaultConditionQuery::WithdrawnAttackers: ActualValue = Record->WithdrawnForce; break;
	case ETerritoryAssaultConditionQuery::RemainingAttackers:
		ActualValue = FMath::Max(0, Record->AliveForce) + FMath::Max(0, Record->PendingReserveForce);
		break;
	default: return false;
	}
	return UTerritoryGarrisonCondition::CompareValues(ActualValue, Comparison, FMath::Max(0, Value));
}

FString UTerritoryAssaultCondition::GetGraphDisplayText_Implementation()
{
	FString Result = FString::Printf(TEXT("Enemy wave: %s %s [sender: %s; story: %s]"), *TerritoryToCheck.ToString(),
		*EnumDisplayName(StaticEnum<ETerritoryAssaultConditionQuery>(), static_cast<int64>(Query), TEXT("Assault query")),
		AttackingFaction.IsValid() ? *AttackingFaction.ToString() : TEXT("any faction"),
		ScenarioID.IsNone() ? TEXT("any") : *ScenarioID.ToString());
	if (Query == ETerritoryAssaultConditionQuery::LatestState)
		Result += TEXT(" = ") + UEnum::GetDisplayValueAsText(RequiredState).ToString();
	if (Query == ETerritoryAssaultConditionQuery::LatestResolution)
		Result += TEXT(" = ") + UEnum::GetDisplayValueAsText(RequiredResolution).ToString();
	if (Query == ETerritoryAssaultConditionQuery::SecondsUntilDeployment)
		Result += FString::Printf(TEXT(" %s %.1f s"), *UEnum::GetDisplayValueAsText(Comparison).ToString(),
			FMath::Max(0.f, SecondsThreshold));
	return Result;
}

UTerritoryPresenceCondition::UTerritoryPresenceCondition()
{
	ConditionFilter = EConditionFilter::CF_AnyCharacter;
}

bool UTerritoryPresenceCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	APawn* ContextPawn = Target ? Target : (Controller ? Controller->GetPawn().Get() : nullptr);
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	UTerritoryRegistrySubsystem* Registry = World
		? World->GetSubsystem<UTerritoryRegistrySubsystem>() : nullptr;
	if (!ContextPawn || !Registry || !TerritoryToCheck.IsValid()) return false;

	for (ATerritoryVolume* Territory : Registry->GetTerritoriesAtLocation(ContextPawn->GetActorLocation()))
	{
		for (int32 Depth = 0; Territory && Depth < 32; ++Depth)
		{
			if (Territory->GetTerritoryTag() == TerritoryToCheck) return true;
			if (!bIncludeChildTerritories || !Territory->GetParentTerritoryTag().IsValid()) break;
			Territory = Registry->GetTerritoryByTag(Territory->GetParentTerritoryTag());
		}
	}
	return false;
}

FString UTerritoryPresenceCondition::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Narrative target is inside %s%s"), *TerritoryToCheck.ToString(),
		bIncludeChildTerritories ? TEXT(" or a child Place") : TEXT(""));
}

UTerritoryProductionStatusCondition::UTerritoryProductionStatusCondition()
{
	ConditionFilter = EConditionFilter::CF_DontTarget;
}

bool UTerritoryProductionStatusCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	const UTerritoryEconomySubsystem* Economy = World
		? World->GetSubsystem<UTerritoryEconomySubsystem>() : nullptr;
	if (!Economy || !TerritoryToCheck.IsValid()) return false;
	const FTerritoryProductionSiteRecord Site = Economy->GetProductionSite(TerritoryToCheck);
	if (Site.TerritoryTag != TerritoryToCheck) return false;
	if (!RuleTag.IsValid()) return Site.LastStatus == RequiredStatus;
	const FTerritoryProductionRuleState* Rule = Site.RuleStates.FindByPredicate(
		[this](const FTerritoryProductionRuleState& Candidate)
		{
			return Candidate.RuleTag == RuleTag;
		});
	return Rule && Rule->Status == RequiredStatus;
}

FString UTerritoryProductionStatusCondition::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Production: %s%s status is %s"), *TerritoryToCheck.ToString(),
		RuleTag.IsValid() ? *FString::Printf(TEXT(" / %s"), *RuleTag.ToString()) : TEXT(""),
		*EnumDisplayName(StaticEnum<ETerritoryProductionStatus>(), static_cast<int64>(RequiredStatus), TEXT("Unknown")));
}

UTerritoryResourceCondition::UTerritoryResourceCondition()
{
	ConditionFilter = EConditionFilter::CF_DontTarget;
}

bool UTerritoryResourceCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	const UTerritoryEconomySubsystem* Economy = World
		? World->GetSubsystem<UTerritoryEconomySubsystem>() : nullptr;
	if (!Economy || !Faction.IsValid() || !ResourceItem) return false;
	const FTerritoryFactionResourceSnapshot Snapshot = Economy->GetFactionResourceSnapshot(Faction);
	if (!Snapshot.bStorageAvailable) return false;
	int32 ActualQuantity = 0;
	for (const FTerritoryResourceAmount& Resource : Snapshot.Resources)
	{
		if (Resource.ItemClass == ResourceItem)
		{
			ActualQuantity = FMath::Max(0, Resource.Quantity);
			break;
		}
	}
	return UTerritoryGarrisonCondition::CompareValues(ActualQuantity, Comparison, FMath::Max(0, Quantity));
}

FString UTerritoryResourceCondition::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Resources: %s has %s %s %d"), *Faction.ToString(),
		*GetNameSafe(ResourceItem.Get()),
		*EnumDisplayName(StaticEnum<ETerritoryIntegerComparison>(), static_cast<int64>(Comparison), TEXT("Compare")),
		FMath::Max(0, Quantity));
}

FGuid UTerritoryRelationshipCondition::ResolveSubjectId() const
{
	// Mirrors the choice event: the authored subject asset is the designer-facing picker and wins,
	// while a hand-typed id keeps working for a character without a subject asset.
	if (!Subject.IsNull())
	{
		if (const UTerritorySubjectDefinition* Definition = Subject.LoadSynchronous())
		{
			if (Definition->SubjectId.IsValid())
			{
				return Definition->SubjectId;
			}
		}
	}

	return SubjectId;
}

bool UTerritoryRelationshipCondition::CheckConditionInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	UWorld* World = TerritoryTales::ResolveWorld(this, Target, Controller, NarrativeComponent);
	if (!World)
	{
		return false;
	}

	int32 ActualValue = 0;

	if (Query == ETerritoryRelationshipQuery::Standing)
	{
		const UTerritoryRelationshipSubsystem* Relationships = World->GetSubsystem<UTerritoryRelationshipSubsystem>();
		if (!Relationships)
		{
			return false;
		}

		// A client that has not received the standing window knows nothing. Treating that
		// as zero would quietly pass "standing at most 0" on a client and not on the server,
		// which is exactly the kind of split a dialogue gate must never have.
		if (!Relationships->IsRelationshipLedgerReady())
		{
			return false;
		}

		const FGuid CharacterId = ResolveSubjectId();
		if (!CharacterId.IsValid())
		{
			return false;
		}

		ActualValue = Relationships->GetStanding(CharacterId);
	}
	else
	{
		const UTerritoryDiplomacySubsystem* Diplomacy = World->GetSubsystem<UTerritoryDiplomacySubsystem>();
		if (!Diplomacy || !FactionTag.IsValid())
		{
			return false;
		}

		ActualValue = Diplomacy->GetReputation(FactionTag);
	}

	const bool bPassed = UTerritoryGarrisonCondition::CompareValues(ActualValue, Comparison, Value);

	// The inherited Not option is applied by the framework's condition pass
	// (TerritoryTales::DoesConditionPass XORs it), so this only reports the comparison.
	return bPassed;
}

FString UTerritoryRelationshipCondition::GetGraphDisplayText_Implementation()
{
	const FString Compared = FString::Printf(TEXT("%s %d"),
		*EnumDisplayName(StaticEnum<ETerritoryIntegerComparison>(), static_cast<int64>(Comparison), TEXT("Compare")),
		Value);

	const FGuid CharacterId = ResolveSubjectId();
	const FString SubjectText = Query == ETerritoryRelationshipQuery::Standing
		? FString::Printf(TEXT("standing with %s"), CharacterId.IsValid() ? *CharacterId.ToString(EGuidFormats::Short) : TEXT("(no character)"))
		: FString::Printf(TEXT("reputation of %s"), FactionTag.IsValid() ? *FactionTag.ToString() : TEXT("(no faction)"));

	return FString::Printf(TEXT("Relationship: %s %s%s"), *SubjectText, bNot ? TEXT("not ") : TEXT(""), *Compared);
}
