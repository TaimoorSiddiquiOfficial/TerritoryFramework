#include "Tales/TerritoryStoryEvents.h"

#include "Cinematics/TerritoryCinematicLightRig.h"
#include "Cinematics/TerritoryCutsceneTeardown.h"
#include "Core/TerritoryHierarchy.h"
#include "Core/TerritoryTypes.h"
#include "Core/TerritoryVolume.h"
#include "Core/TerritoryMutationTypes.h"
#include "Core/TerritoryDeveloperSettings.h"
#include "Core/TerritorySubjectDefinition.h"
#include "Core/TerritoryBlueprintLibrary.h"
#include "LevelSequence.h"
#include "Tales/TalesComponent.h"
#include "Engine/World.h"
#include "Subsystems/TerritoryEvidenceLedgerSubsystem.h"
#include "Subsystems/TerritoryRelationshipSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Subsystems/TerritoryControlSubsystem.h"
#include "Subsystems/TerritoryCounterAttackSubsystem.h"
#include "Subsystems/TerritoryEconomySubsystem.h"
#include "Subsystems/TerritoryRegistrySubsystem.h"
#include "Tales/TerritoryTalesUtilities.h"
#include "UnrealFramework/NarrativePlayerState.h"

namespace
{
	ANarrativePlayerState* ResolveExplicitNarrativePlayerState(
		APawn* Target, APlayerController* Controller)
	{
		if (Target)
		{
			if (ANarrativePlayerState* PlayerState =
				Target->GetPlayerState<ANarrativePlayerState>())
			{
				return PlayerState;
			}
		}
		return Controller
			? Controller->GetPlayerState<ANarrativePlayerState>() : nullptr;
	}

	AActor* ResolveExplicitRequester(APawn* Target, APlayerController* Controller)
	{
		if (Target) return Target;
		return Controller ? static_cast<AActor*>(Controller->GetPawn().Get()) : nullptr;
	}

	ATerritoryVolume* ResolveTerritory(UWorld* World, const FGameplayTag& TerritoryTag)
	{
		UTerritoryRegistrySubsystem* Registry = World
			? World->GetSubsystem<UTerritoryRegistrySubsystem>() : nullptr;
		return Registry && TerritoryTag.IsValid()
			? Registry->GetTerritoryByTag(TerritoryTag) : nullptr;
	}

	bool CanRunTerritoryEvent(UNarrativeEvent* Event, APawn* Target,
		APlayerController* Controller, UTalesComponent* NarrativeComponent)
	{
		FString FailedCondition;
		if (TerritoryTales::DoEventConditionsPass(Event, Target, Controller,
			NarrativeComponent, &FailedCondition))
		{
			return true;
		}
		const UTerritoryDeveloperSettings* Settings =
			GetDefault<UTerritoryDeveloperSettings>();
		if (Settings && Settings->ShouldDebugTales()
			&& Settings->IsDebugLevelEnabled(6))
		{
			UE_LOG(LogTerritory, Log, TEXT("[TalesEvent] %s skipped because condition '%s' failed"),
				*GetNameSafe(Event), *FailedCondition);
		}
		return false;
	}

	void CollectLoadedHierarchy(UTerritoryRegistrySubsystem* Registry,
		ATerritoryVolume* Root, TArray<ATerritoryVolume*>& OutTerritories)
	{
		if (!Registry || !Root || OutTerritories.Contains(Root)) return;
		OutTerritories.Add(Root);
		TArray<ATerritoryVolume*> Children =
			Registry->GetChildTerritories(Root->GetTerritoryTag());
		Children.Sort([](const ATerritoryVolume& A, const ATerritoryVolume& B)
		{
			return A.GetTerritoryTag().ToString() < B.GetTerritoryTag().ToString();
		});
		for (ATerritoryVolume* Child : Children)
		{
			CollectLoadedHierarchy(Registry, Child, OutTerritories);
		}
	}
}

UTerritorySetNarrativePlayerFactionsEvent::
	UTerritorySetNarrativePlayerFactionsEvent(
		const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bRefireOnLoad = false;
}

bool UTerritorySetNarrativePlayerFactionsEvent::ApplyToPlayerState(
	ANarrativePlayerState* PlayerState) const
{
	if (!IsValid(PlayerState) || !PlayerState->HasAuthority()
		|| !NewFactions.IsValid())
	{
		return false;
	}

	for (const FGameplayTag& Faction : NewFactions)
	{
		if (!UTerritoryBlueprintLibrary::IsNarrativeFactionTag(Faction)) return false;
	}
	FGameplayTagContainer FinalFactions = bReplaceExistingFactions
		? NewFactions : PlayerState->GetFactions();
	if (!bReplaceExistingFactions) FinalFactions.AppendTags(NewFactions);
	if (PrimaryFaction.IsValid())
	{
		if (!UTerritoryBlueprintLibrary::IsPoliticalFactionTag(PrimaryFaction)
			|| !FinalFactions.HasTagExact(PrimaryFaction)) return false;
		FGameplayTagContainer OrderedFactions(PrimaryFaction);
		OrderedFactions.AppendTags(FinalFactions);
		FinalFactions = MoveTemp(OrderedFactions);
	}
	PlayerState->SetFactions(FinalFactions);
	PlayerState->ForceNetUpdate();
	return PlayerState->GetFactions() == FinalFactions
		&& (!PrimaryFaction.IsValid() || PlayerState->GetFactions().GetByIndex(0) == PrimaryFaction);
}

void UTerritorySetNarrativePlayerFactionsEvent::ExecuteEventInContext(
	APawn* Target, APlayerController* Controller,
	UTalesComponent* NarrativeComponent)
{
	if (!CanRunTerritoryEvent(this, Target, Controller, NarrativeComponent)) return;
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	if (!World || World->GetNetMode() == NM_Client) return;

	ANarrativePlayerState* PlayerState =
		ResolveExplicitNarrativePlayerState(Target, Controller);
	if (!ApplyToPlayerState(PlayerState))
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[SetNarrativePlayerFactions] Requires an explicit authoritative Narrative player and at least one valid Narrative faction"));
	}
}

FString UTerritorySetNarrativePlayerFactionsEvent::
	GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Player factions: %s %s%s"),
		bReplaceExistingFactions ? TEXT("replace with") : TEXT("add"),
		*NewFactions.ToStringSimple(),
		PrimaryFaction.IsValid() ? *FString::Printf(TEXT("; primary %s"), *PrimaryFaction.ToString()) : TEXT(""));
}

UTerritoryHierarchyStoryOverrideEvent::UTerritoryHierarchyStoryOverrideEvent(
	const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bRefireOnLoad = false;
}

void UTerritoryHierarchyStoryOverrideEvent::ExecuteEventInContext(
	APawn* Target, APlayerController* Controller, UTalesComponent* NarrativeComponent)
{
	if (!CanRunTerritoryEvent(this, Target, Controller, NarrativeComponent)) return;
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	if (!World || World->GetNetMode() == NM_Client || !RootTerritory.IsValid()) return;

	UTerritoryRegistrySubsystem* Registry =
		World->GetSubsystem<UTerritoryRegistrySubsystem>();
	UTerritoryControlSubsystem* Control =
		World->GetSubsystem<UTerritoryControlSubsystem>();
	ATerritoryVolume* Root = Registry
		? Registry->GetTerritoryByTag(RootTerritory) : nullptr;
	if (!Registry || !Control || !Root)
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[HierarchyStoryOverride] Root %s is not loaded and registered"),
			*RootTerritory.ToString());
		return;
	}
	if (Operation == ETerritoryHierarchyStoryOperation::ClaimForFaction
		&& !ClaimingFaction.IsValid())
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[HierarchyStoryOverride] Claim operation for %s requires an exact Narrative faction"),
			*RootTerritory.ToString());
		return;
	}

	FTerritoryTransitionContext Context;
	Context.Instigator = Target;
	Context.TargetPawn = Target;
	Context.PlayerController = Controller;
	Context.TalesComponent = NarrativeComponent;
	Context.RequestingFaction = ClaimingFaction;

	TArray<ATerritoryVolume*> Hierarchy;
	CollectLoadedHierarchy(Registry, Root, Hierarchy);
	int32 ChangedCount = 0;
	int32 RejectedCount = 0;
	for (ATerritoryVolume* Territory : Hierarchy)
	{
		if (!Territory) continue;
		if (Operation == ETerritoryHierarchyStoryOperation::Lock)
		{
			ChangedCount += Territory->LockTerritoryWithContext(LockReason, Context) ? 1 : 0;
			continue;
		}
		if (Operation == ETerritoryHierarchyStoryOperation::Unlock)
		{
			ChangedCount += Territory->TryUnlockWithContext(
				Context, bForceStoryOverride) ? 1 : 0;
			continue;
		}

		// Aggregate parents are intentionally never directly assigned. Their existing
		// child unanimity reducer will commit them when the final leaf changes.
		if (Territory->GetControlMode() == ETerritoryControlMode::AggregateOnly) continue;

		FTerritoryMutationRequest Request;
		Request.Territory = Territory;
		Request.NewOwner = Operation == ETerritoryHierarchyStoryOperation::ClaimForFaction
			? ClaimingFaction : FGameplayTag();
		Request.DesiredState = Operation == ETerritoryHierarchyStoryOperation::ClaimForFaction
			? ETerritoryState::Claimed : ETerritoryState::Unclaimed;
		Request.TransitionContext = Context;
		Request.bBypassConditions = bForceStoryOverride;
		Request.bBypassDiplomacy = bForceStoryOverride;
		Request.bBypassLock = bForceStoryOverride;
		Request.bBypassDefenders = bForceStoryOverride;
		const FTerritoryMutationResponse Response = Control->ApplyTerritoryMutation(Request);
		if (Response.Result == ETerritoryMutationResult::Success
			|| (Territory->GetOwningFaction() == Request.NewOwner
				&& Territory->GetTerritoryState() == Request.DesiredState))
		{
			++ChangedCount;
		}
		else
		{
			++RejectedCount;
			UE_LOG(LogTerritory, Warning,
				TEXT("[HierarchyStoryOverride] %s rejected: %s"),
				*Territory->GetTerritoryTag().ToString(),
				*Response.Explanation.ToString());
		}
	}

	if (const UTerritoryDeveloperSettings* Settings =
		GetDefault<UTerritoryDeveloperSettings>();
		Settings && Settings->ShouldDebugTales())
	{
		UE_LOG(LogTerritory, Log,
			TEXT("[HierarchyStoryOverride] %s applied to %d loaded hierarchy actors (%d rejected). World Partition descendants must be loaded when this one-shot event runs."),
			*RootTerritory.ToString(), ChangedCount, RejectedCount);
	}
}

FString UTerritoryHierarchyStoryOverrideEvent::GetGraphDisplayText_Implementation()
{
	const UEnum* OperationEnum = StaticEnum<ETerritoryHierarchyStoryOperation>();
	const FString OperationText = OperationEnum
		? OperationEnum->GetDisplayNameTextByValue(static_cast<int64>(Operation)).ToString()
		: TEXT("Hierarchy Story Override");
	return FString::Printf(TEXT("%s: %s"), *OperationText, *RootTerritory.ToString());
}

UTerritoryScheduleEnemyWaveEvent::UTerritoryScheduleEnemyWaveEvent(
	const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bRefireOnLoad = false;
}

void UTerritoryScheduleEnemyWaveEvent::ExecuteEventInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	FText FailureReason;
	TryScheduleWave(Target, Controller, NarrativeComponent, FailureReason, true);
}

bool UTerritoryScheduleEnemyWaveEvent::TryScheduleWave(APawn* Target,
	APlayerController* Controller, UTalesComponent* NarrativeComponent,
	FText& OutFailureReason, bool bLogFailure)
{
	OutFailureReason = FText::GetEmpty();
	if (!CanRunTerritoryEvent(this, Target, Controller, NarrativeComponent))
	{
		OutFailureReason = NSLOCTEXT("TerritoryStoryEvent", "AdmissionConditions", "The Wave's Narrative conditions are not satisfied.");
		return false;
	}
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	if (!World || World->GetNetMode() == NM_Client)
	{
		OutFailureReason = NSLOCTEXT("TerritoryStoryEvent", "AdmissionAuthority", "Assault admission requires a server world.");
		return false;
	}
	ATerritoryVolume* Territory = ResolveTerritory(World, TargetTerritory);
	UTerritoryCounterAttackSubsystem* Counter = World->GetSubsystem<UTerritoryCounterAttackSubsystem>();
	if (!Territory || !Counter)
	{
		OutFailureReason = NSLOCTEXT("TerritoryStoryEvent", "AdmissionTargetUnavailable", "Waiting for the target Territory and counterattack subsystem.");
		if (bLogFailure)
			UE_LOG(LogTerritory, Warning, TEXT("[EnemyWaveEvent] Target Territory '%s' is not loaded or registered"), *TargetTerritory.ToString());
		return false;
	}
	FText& FailureReason = OutFailureReason;
	bool bScheduled = false;
	if (LaunchMode == ETerritoryAssaultLaunchMode::StoryReinforcements)
	{
		FTerritoryStoryPursuitOptions Options;
		APawn* Requester = Target ? Target : NarrativeComponent ? NarrativeComponent->GetOwningPawn() : nullptr;
		Options.OpposingFaction = OpposingFaction.IsValid() ? OpposingFaction
			: UTerritoryBlueprintLibrary::GetActorPrimaryFaction(this, Requester);
		Options.ScenarioID = ScenarioID;
		bScheduled = Counter->TryScheduleAssaultAdvancedWithReason(Territory,
			AttackingFaction, LaunchMode, Options, bStartImmediately, DeploymentDelaySeconds, FailureReason);
	}
	else if (LaunchMode == ETerritoryAssaultLaunchMode::StoryPursuit)
	{
		FTerritoryStoryPursuitOptions LegacyOptions;
		LegacyOptions.bAllowsTerritoryCapture = true;
		LegacyOptions.bUseStrategicDecisionRoll = true;
		LegacyOptions.GracePeriodOverrideGameTime = -1.f;
		LegacyOptions.ScenarioID = ScenarioID;
		bScheduled = Counter->TryScheduleAssaultAdvancedWithReason(Territory,
			AttackingFaction, LaunchMode, LegacyOptions,
			bStartImmediately, DeploymentDelaySeconds, FailureReason);
	}
	else if (bChooseBestEligibleAttacker)
	{
		FGameplayTag ChosenFaction;
		FTerritoryAssaultEvaluationInput PreviewInput;
		FTerritoryAssaultEvaluationResult PreviewResult;
		if (Counter->GetBestAuthoredWaveAttackerPreview(Territory,
			AttackingFaction, ChosenFaction, PreviewInput, PreviewResult,
			FailureReason))
		{
			FTerritoryStoryPursuitOptions IdentityOptions;
			IdentityOptions.ScenarioID = ScenarioID;
			bScheduled = Counter->TryScheduleAssaultAdvancedWithReason(
				Territory, ChosenFaction, LaunchMode, IdentityOptions,
				bStartImmediately, DeploymentDelaySeconds, FailureReason);
		}
	}
	else
	{
		FTerritoryStoryPursuitOptions IdentityOptions;
		IdentityOptions.ScenarioID = ScenarioID;
		bScheduled = Counter->TryScheduleAssaultAdvancedWithReason(Territory,
			AttackingFaction, LaunchMode, IdentityOptions,
			bStartImmediately, DeploymentDelaySeconds, FailureReason);
	}
	if (!bScheduled && bLogFailure)
		UE_LOG(LogTerritory, Warning, TEXT("[EnemyWaveEvent] No Territory assault was scheduled for %s: %s"),
			*TargetTerritory.ToString(), *FailureReason.ToString());
	return bScheduled;
}

FString UTerritoryScheduleEnemyWaveEvent::GetGraphDisplayText_Implementation()
{
	// A deployment delay is a timed story beat: warn now, deploy when the window opens.
	const FString DelaySuffix = (!bStartImmediately && DeploymentDelaySeconds > 0.f)
		? FString::Printf(TEXT(", deploy after %.0f s of campaign time"), DeploymentDelaySeconds)
		: FString();
	if (LaunchMode == ETerritoryAssaultLaunchMode::StoryReinforcements)
		return FString::Printf(TEXT("Owner reinforcements%s%s: %s at %s against %s [story: %s]"),
			bStartImmediately ? TEXT(" now") : TEXT(" after preparation"), *DelaySuffix,
			*AttackingFaction.ToString(),
			*TargetTerritory.ToString(), OpposingFaction.IsValid() ? *OpposingFaction.ToString() : TEXT("Narrative target faction"),
			*ScenarioID.ToString());
	const bool bStoryPursuit = LaunchMode == ETerritoryAssaultLaunchMode::StoryPursuit;
	return FString::Printf(TEXT("Enemy wave (%s%s): schedule %s against %s%s"),
		bStoryPursuit ? TEXT("one story pursuit") : TEXT("profile-governed strategic response"),
		bStartImmediately ? TEXT(", immediate deployment") : TEXT(""),
		!bStoryPursuit && bChooseBestEligibleAttacker
			? TEXT("best eligible faction") : *AttackingFaction.ToString(),
		*TargetTerritory.ToString(), *DelaySuffix);
}

UTerritoryStartBossChaseEvent::UTerritoryStartBossChaseEvent(
	const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bRefireOnLoad = false;
	PursuitOptions.PlannedForceOverride = 1;
	PursuitOptions.WaveSizeOverride = 1;
	PursuitOptions.bAllowsTerritoryCapture = false;
	PursuitOptions.bUseStrategicDecisionRoll = false;
	PursuitOptions.GracePeriodOverrideGameTime = 0.f;
}

void UTerritoryStartBossChaseEvent::ExecuteEventInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	if (!CanRunTerritoryEvent(this, Target, Controller, NarrativeComponent)) return;
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	if (!World || World->GetNetMode() == NM_Client || !PursuingFaction.IsValid()) return;
	ATerritoryVolume* Territory = ResolveTerritory(World, TargetTerritory);
	UTerritoryCounterAttackSubsystem* Counter =
		World->GetSubsystem<UTerritoryCounterAttackSubsystem>();
	FTerritoryStoryPursuitOptions RuntimeOptions = PursuitOptions;
	AActor* StoryTarget = ResolveExplicitRequester(Target, Controller);
	if (RuntimeOptions.StoryFocusLocation.IsNearlyZero() && StoryTarget)
	{
		RuntimeOptions.StoryFocusLocation = StoryTarget->GetActorLocation();
	}
	FText FailureReason;
	if (!Territory)
	{
		FailureReason = FText::Format(NSLOCTEXT("TerritoryStoryEvent",
			"BossTargetUnavailable", "Target Territory {0} is not loaded or registered."),
			FText::FromName(TargetTerritory.GetTagName()));
	}
	else if (!Counter)
	{
		FailureReason = NSLOCTEXT("TerritoryStoryEvent",
			"BossCounterSubsystemUnavailable", "The Territory Counterattack subsystem is unavailable.");
	}
	const bool bScheduled = Territory && Counter
		&& Counter->TryScheduleAssaultWithReason(Territory, PursuingFaction,
			ETerritoryAssaultLaunchMode::StoryPursuit, RuntimeOptions,
			FailureReason);
	if (!bScheduled)
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[BossChaseEvent] Could not start %s against %s: %s"),
			*PursuingFaction.ToString(), *TargetTerritory.ToString(),
			*FailureReason.ToString());
	}
}

FString UTerritoryStartBossChaseEvent::GetGraphDisplayText_Implementation()
{
	const bool bEnemyEscapes = PursuitOptions.Direction ==
		ETerritoryStoryPursuitDirection::PlayerChasesEnemy;
	return FString::Printf(TEXT("Boss chase: %s %s at %s%s"),
		*PursuingFaction.ToString(),
		bEnemyEscapes ? TEXT("escapes while player pursues") : TEXT("drives in and pursues player"),
		*TargetTerritory.ToString(),
		PursuitOptions.bAllowsTerritoryCapture ? TEXT(" (capture enabled)") : TEXT(" (story only)"));
}

UTerritoryCancelEnemyWavesEvent::UTerritoryCancelEnemyWavesEvent(
	const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bRefireOnLoad = false;
}

void UTerritoryCancelEnemyWavesEvent::ExecuteEventInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	if (!CanRunTerritoryEvent(this, Target, Controller, NarrativeComponent)) return;
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	if (!World || World->GetNetMode() == NM_Client || !TargetTerritory.IsValid()) return;
	UTerritoryCounterAttackSubsystem* Counter = World->GetSubsystem<UTerritoryCounterAttackSubsystem>();
	if (!Counter) return;
	const ATerritoryVolume* LoadedTerritory = ResolveTerritory(World, TargetTerritory);
	const TArray<FTerritoryAssaultRecord> MatchingAssaults = LoadedTerritory
		? Counter->GetAssaultsForTerritoryActor(LoadedTerritory)
		: Counter->GetAssaultsForTerritory(TargetTerritory);
	int32 CancelledCount = 0;
	for (const FTerritoryAssaultRecord& Assault : MatchingAssaults)
	{
		if (!MatchesAssault(Assault)) continue;
		if (Counter->CancelAssault(Assault.AssaultID, ETerritoryAssaultResolution::ManuallyCancelled))
		{
			++CancelledCount;
		}
	}
	if (CancelledCount == 0)
	{
		if (const UTerritoryDeveloperSettings* Settings =
			GetDefault<UTerritoryDeveloperSettings>();
			Settings && Settings->ShouldDebugTales()
			&& Settings->IsDebugLevelEnabled(6))
		{
			UE_LOG(LogTerritory, Log, TEXT("[CancelEnemyWaveEvent] No matching non-terminal assault for %s"),
				*TargetTerritory.ToString());
		}
	}
}

bool UTerritoryCancelEnemyWavesEvent::MatchesAssault(const FTerritoryAssaultRecord& Assault) const
{
	return !Assault.IsTerminal()
		&& (!AttackingFaction.IsValid() || Assault.AttackingFaction == AttackingFaction)
		&& (ScenarioID.IsNone() || Assault.StoryScenarioID == ScenarioID)
		&& (bIncludePhysicallyActiveAssaults || (Assault.State != ETerritoryAssaultState::Active
			&& Assault.State != ETerritoryAssaultState::RecaptureCountdown));
}

FString UTerritoryCancelEnemyWavesEvent::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Enemy wave: cancel %s%s [faction: %s; story: %s]"), *TargetTerritory.ToString(),
		bIncludePhysicallyActiveAssaults ? TEXT(" including active attackers") : TEXT(" before physical activation"),
		AttackingFaction.IsValid() ? *AttackingFaction.ToString() : TEXT("any"),
		ScenarioID.IsNone() ? TEXT("any") : *ScenarioID.ToString());
}

UTerritorySetGarrisonTargetEvent::UTerritorySetGarrisonTargetEvent(
	const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bRefireOnLoad = false;
}

void UTerritorySetGarrisonTargetEvent::ExecuteEventInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	if (!CanRunTerritoryEvent(this, Target, Controller, NarrativeComponent)) return;
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	if (!World || World->GetNetMode() == NM_Client) return;
	ATerritoryVolume* Territory = ResolveTerritory(World, TargetTerritory);
	AActor* Requester = ResolveExplicitRequester(Target, Controller);
	if (!Territory || !Requester)
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[GarrisonTargetEvent] %s requires a loaded Territory and explicit Narrative target/controller pawn"),
			*TargetTerritory.ToString());
		return;
	}
	const FTerritoryGarrisonMutationResult Result = Territory->TrySetDesiredGuardCount(
		Requester, FMath::Max(0, DesiredGuards));
	if (!Result.bSuccess)
	{
		UE_LOG(LogTerritory, Warning, TEXT("[GarrisonTargetEvent] %s rejected: %s"),
			*TargetTerritory.ToString(), *Result.Message.ToString());
	}
}

FString UTerritorySetGarrisonTargetEvent::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Garrison: set %s target to %d"),
		*TargetTerritory.ToString(), FMath::Max(0, DesiredGuards));
}

UTerritoryUpgradePropertyEvent::UTerritoryUpgradePropertyEvent(
	const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bRefireOnLoad = false;
}

void UTerritoryUpgradePropertyEvent::ExecuteEventInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	if (!CanRunTerritoryEvent(this, Target, Controller, NarrativeComponent)) return;
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	if (!World || World->GetNetMode() == NM_Client) return;
	ATerritoryProperty* Property = Cast<ATerritoryProperty>(
		ResolveTerritory(World, TargetProperty));
	AActor* Requester = ResolveExplicitRequester(Target, Controller);
	if (!Property || !Requester || !Property->TryUpgrade(Requester))
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[UpgradePropertyEvent] %s rejected; it must be a loaded owned Property and the explicit requester must be eligible and able to pay"),
			*TargetProperty.ToString());
	}
}

FString UTerritoryUpgradePropertyEvent::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Property: purchase one upgrade for %s"), *TargetProperty.ToString());
}

UTerritoryExecuteResourceRecipeEvent::UTerritoryExecuteResourceRecipeEvent(
	const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	bRefireOnLoad = false;
}

void UTerritoryExecuteResourceRecipeEvent::ExecuteEventInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	if (!CanRunTerritoryEvent(this, Target, Controller, NarrativeComponent)) return;
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	if (!World || World->GetNetMode() == NM_Client) return;
	AActor* Requester = ResolveExplicitRequester(Target, Controller);
	UTerritoryEconomySubsystem* Economy = World->GetSubsystem<UTerritoryEconomySubsystem>();
	if (!Requester || !Economy)
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[ResourceRecipeEvent] An explicit authoritative Narrative inventory target is required"));
		return;
	}
	FTerritoryProductionResult Result;
	if (!Economy->ExecuteResourceRecipe(Requester, Faction, Recipe,
		FMath::Max(0, UpgradeLevel), FMath::Max(1, BatchCount), SourceTerritory, Result))
	{
		UE_LOG(LogTerritory, Warning, TEXT("[ResourceRecipeEvent] Recipe %s rejected: %s"),
			*Recipe.RuleTag.ToString(), *Result.FailureReason.ToString());
	}
}

FString UTerritoryExecuteResourceRecipeEvent::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Resources: execute %s x%d for %s"),
		*Recipe.RuleTag.ToString(), FMath::Max(1, BatchCount), *Faction.ToString());
}

UTerritoryPlayCutsceneEvent::UTerritoryPlayCutsceneEvent(
	const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// A cutscene is a scripted moment the player watched, so it must not replay when the quest
	// holding this event is loaded again.
	bRefireOnLoad = false;
}

void UTerritoryPlayCutsceneEvent::ExecuteEventInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	if (!CanRunTerritoryEvent(this, Target, Controller, NarrativeComponent)) return;
	UWorld* World = TerritoryTales::ResolveWorld(
		this, Target, Controller, NarrativeComponent);
	// Started once on the server. The vendor's sequence actor replicates playback and carries the
	// audience list itself, so a client that also started one would play the cutscene twice.
	if (!World || World->GetNetMode() == NM_Client) return;

	ULevelSequence* Sequence = CutsceneSequence.LoadSynchronous();
	if (!Sequence)
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[PlayCutsceneEvent] No Level Sequence authored, so no cutscene was started"));
		return;
	}

	// Resolve the audience explicitly. The event's own player context is authoritative whenever it
	// exists. A defender defeat legitimately runs with no instigator, which is why the authored
	// faction is the fallback rather than GetFirstPlayerController - a gameplay transition never
	// picks a player by accident of local player order.
	TArray<APlayerController*> Viewers;
	if (Controller)
	{
		Viewers.Add(Controller);
	}
	else if (AudienceFaction.IsValid())
	{
		const UTerritoryControlSubsystem* Control =
			World->GetSubsystem<UTerritoryControlSubsystem>();
		if (APlayerController* Resolved = Control
			? Control->ResolveFactionPlayerContext(AudienceFaction).PlayerController.Get()
			: nullptr)
		{
			Viewers.Add(Resolved);
		}
	}
	if (Viewers.IsEmpty())
	{
		UE_LOG(LogTerritory, Log,
			TEXT("[PlayCutsceneEvent] No audience resolved for faction '%s', so the cutscene was not started"),
			*AudienceFaction.ToString());
		return;
	}

	FNarrativeSequencePlaybackSettings Settings = PlaybackSettings;
	// Both of these are forced rather than authored, and Auto Play is forced the opposite way to what
	// it looks like. The vendor factory spawns the sequence actor with deferred construction so that
	// BeginPlay runs inside the factory, and BeginPlay calls Play() whenever Auto Play is set - so
	// leaving it authored would start the sequence before Territory could arm teardown, and a
	// cutscene that stopped in that window would leak its actor for the session. Territory starts
	// playback itself, as the last step below, after teardown is armed.
	//
	// Pause At End is the one value that would strand the player: ULevelSequencePlayer releases
	// cinematic mode only from OnStopped, so a sequence that merely pauses never gives movement
	// and look back. See the class comment for the engine path this relies on.
	Settings.bAutoPlay = false;
	Settings.bPauseAtEnd = false;

	// Only used for net relevancy. Spawning at the audience keeps a relevancy radius honest, and
	// the default radius of 0 makes the actor always relevant to the list we resolved.
	FVector SpawnLocation = FVector::ZeroVector;
	if (const APawn* FirstViewerPawn = Viewers[0] ? Viewers[0]->GetPawn() : nullptr)
	{
		SpawnLocation = FirstViewerPawn->GetActorLocation();
	}

	ANarrativeLevelSequenceActor* SequenceActor = nullptr;
	UNarrativeLevelSequencePlayer* Player =
		ANarrativeLevelSequenceActor::CreateNarrativeLevelSequencePlayer(World,
			Viewers, SpawnLocation, RelevancyDist, Sequence, Settings, SequenceActor);
	if (!Player || !SequenceActor)
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[PlayCutsceneEvent] Narrative refused to create a sequence player for %s"),
			*Sequence->GetName());
		return;
	}

	// The light rig is the existing per-viewer hook, and it deliberately never starts playback.
	for (APlayerController* Viewer : Viewers)
	{
		if (!Viewer) continue;
		UTerritoryCinematicLightRigComponent::FollowNarrativeSequence(SequenceActor,
			Viewer, Viewer->GetPawn(), LightRigProfile);
	}

	// Nobody else owns this actor's lifetime. The vendor factory spawns it, hands it back through
	// OutActor and never destroys it, so without this the actor survives for the rest of the session
	// - one per cutscene trigger. The component destroys it once the sequence has genuinely stopped,
	// after the authored grace that keeps a lagging client's copy from being cut short.
	UTerritoryCutsceneTeardownComponent* Teardown =
		UTerritoryCutsceneTeardownComponent::ScheduleAfterSequence(
			SequenceActor, TeardownGraceSeconds);

	// Playback starts only now. Auto Play is forced off above, so nothing else can have started this
	// sequence: vendor BeginPlay takes its Play() branch only when Auto Play is set, and a client does
	// not autoplay at all - it follows the server's status through the replicated player state. This
	// is the ordering the class comment describes, with teardown already armed.
	Player->Play();

	// A sequence can be over by the time Play() returns - a StopTags tag, a zero-length sequence, or
	// an immediate cancellation ends playback synchronously and broadcasts OnStop/OnFinished to a
	// player whose bindings did not exist yet. Reconcile against the state Play() left behind, so
	// that ending cannot leak the actor this event just took responsibility for.
	if (Teardown)
	{
		Teardown->ReconcileAfterPlaybackRequest();
	}
}

FString UTerritoryPlayCutsceneEvent::GetGraphDisplayText_Implementation()
{
	return FString::Printf(TEXT("Cutscene: play %s"),
		CutsceneSequence.IsNull() ? TEXT("(none authored)")
			: *CutsceneSequence.GetAssetName());
}

UTerritoryRelationshipChoiceEvent::UTerritoryRelationshipChoiceEvent()
{
	// The choice moves durable state, so a save/load must not replay it on its own. The
	// context id still makes an accidental re-fire harmless.
	bRefireOnLoad = false;
}

FGuid UTerritoryRelationshipChoiceEvent::ResolveSubjectId() const
{
	// The authored subject asset is the designer-facing picker, so it wins. An id typed by hand is
	// still honoured for a character that has no subject asset yet.
	if (!Subject.IsNull())
	{
		if (const UTerritorySubjectDefinition* Definition = Subject.LoadSynchronous())
		{
			if (Definition->SubjectId.IsValid())
			{
				if (SubjectId.IsValid() && SubjectId != Definition->SubjectId)
				{
					UE_LOG(LogTerritory, Warning,
						TEXT("[RelationshipChoice] '%s' names both a subject asset (%s) and a different Character Id (%s); the asset wins."),
						*GetName(), *Definition->SubjectId.ToString(EGuidFormats::Short),
						*SubjectId.ToString(EGuidFormats::Short));
				}
				return Definition->SubjectId;
			}

			UE_LOG(LogTerritory, Warning,
				TEXT("[RelationshipChoice] '%s' names subject asset '%s' which has no id, so the typed Character Id is used."),
				*GetName(), *Definition->GetName());
		}
		else
		{
			UE_LOG(LogTerritory, Warning,
				TEXT("[RelationshipChoice] '%s' could not load its subject asset, so the typed Character Id is used."),
				*GetName());
		}
	}

	return SubjectId;
}

FGuid UTerritoryRelationshipChoiceEvent::ResolveContextId(int32 CampaignTimeSeconds) const
{
	// A once-per-campaign choice ignores the clock: the same authored node is the same
	// choice forever. A repeatable choice includes it, so a re-fire at the same campaign
	// moment (a save restore) stays idempotent while a later conversation counts again.
	// The key uses the resolved character, so switching to a subject asset does not silently
	// turn every already-recorded choice into a new one.
	const FString SubjectKey = ResolveSubjectId().ToString(EGuidFormats::Digits);
	const FString Key = bOncePerCampaign
		? FString::Printf(TEXT("%s|%s"), *GetPathName(), *SubjectKey)
		: FString::Printf(TEXT("%s|%s|%d"), *GetPathName(), *SubjectKey, CampaignTimeSeconds);

	return UTerritoryRelationshipSubsystem::MakeStandingContextId(Key);
}

void UTerritoryRelationshipChoiceEvent::ExecuteEventInContext(APawn* Target, APlayerController* Controller, class UTalesComponent* NarrativeComponent)
{
	if (!CanRunTerritoryEvent(this, Target, Controller, NarrativeComponent))
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[RelationshipChoice] '%s' was skipped: its Narrative conditions are not satisfied."),
			*GetName());
		return;
	}

	UWorld* World = TerritoryTales::ResolveWorld(this, Target, Controller, NarrativeComponent);
	if (!World)
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[RelationshipChoice] '%s' has no world to record against."), *GetName());
		return;
	}

	UTerritoryRelationshipSubsystem* Relationships = World->GetSubsystem<UTerritoryRelationshipSubsystem>();
	if (!Relationships)
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[RelationshipChoice] '%s' found no relationship authority in this world."), *GetName());
		return;
	}

	// One campaign clock for the whole plugin: the same resolver the evidence ledger uses.
	const int32 CampaignTimeSeconds = static_cast<int32>(FMath::FloorToDouble(
		UTerritoryEvidenceLedgerSubsystem::ResolveCampaignGameTime(this)));

	const FGuid ContextId = ResolveContextId(CampaignTimeSeconds);
	const FGuid CharacterId = ResolveSubjectId();

	// The axes are only marked as recorded when the designer actually authored one, so a page
	// can tell "this character has been measured on trust" from "nobody ever declared it".
	FTerritoryStandingDimensions Dimensions;
	Dimensions.Trust = TrustDelta;
	Dimensions.Respect = RespectDelta;
	Dimensions.Fear = FearDelta;
	Dimensions.Affinity = AffinityDelta;
	Dimensions.bRecorded = TrustDelta != 0 || RespectDelta != 0 || FearDelta != 0 || AffinityDelta != 0;

	const FTerritoryStandingMutationResult Result = Relationships->ApplyRelationshipChoice(
		CharacterId, StandingDelta, Dimensions, FactionTag, FactionReputationDelta, ContextId, Reason);

	if (!Result.bSuccess)
	{
		UE_LOG(LogTerritory, Warning, TEXT("[RelationshipChoice] '%s' recorded nothing: %s"),
			*GetName(), *Result.FailureReason.ToString());
		return;
	}

	UE_LOG(LogTerritory, Log,
		TEXT("[RelationshipChoice] '%s' recorded %s at %d (context %s%s)."),
		*GetName(), *CharacterId.ToString(EGuidFormats::Short), Result.Entry.Standing,
		*ContextId.ToString(EGuidFormats::Short),
		Result.bAlreadyApplied ? TEXT(", already applied") : TEXT(""));
}

FString UTerritoryRelationshipChoiceEvent::GetGraphDisplayText_Implementation()
{
	const FGuid CharacterId = ResolveSubjectId();
	const bool bHasAxes = TrustDelta != 0 || RespectDelta != 0 || FearDelta != 0 || AffinityDelta != 0;
	return FString::Printf(TEXT("Relationship: %s %s%d standing (%s%s)"),
		CharacterId.IsValid() ? *CharacterId.ToString(EGuidFormats::Short) : TEXT("(no character)"),
		StandingDelta >= 0 ? TEXT("+") : TEXT(""),
		StandingDelta,
		FactionTag.IsValid()
			? *FString::Printf(TEXT("and %s reputation %+d"), *FactionTag.ToString(), FactionReputationDelta)
			: TEXT("character only"),
		bHasAxes
			? *FString::Printf(TEXT("; trust %+d respect %+d fear %+d affinity %+d"),
				TrustDelta, RespectDelta, FearDelta, AffinityDelta)
			: TEXT(""));
}
