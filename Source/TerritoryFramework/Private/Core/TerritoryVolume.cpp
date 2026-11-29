#include "Core/TerritoryVolume.h"
#include "Core/TerritorySaveSerialization.h"
#include "Misc/ScopeExit.h"

#include "Core/TerritoryGuardLifecyclePolicy.h"
#include "Core/TerritoryGuardSpawnValidation.h"
#include "Core/TerritoryTypes.h"
#include "Core/TerritoryWorldState.h"
#include "Core/TerritoryBlueprintLibrary.h"
#include "Core/TerritoryCommandTags.h"
#include "Framework/TerritoryNarrativeProAdapter.h"
#include "Subsystems/TerritoryRegistrySubsystem.h"
#include "Subsystems/TerritoryControlSubsystem.h"
#include "Subsystems/TerritoryDiplomacySubsystem.h"
#include "Subsystems/TerritoryEconomySubsystem.h"
#include "GAS/NarrativeAbilitySystemComponent.h"
#include "SaveSystemStatics.h"
#include "Subsystems/NarrativeSaveSubsystem.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Net/UnrealNetwork.h"
#include "Misc/Crc.h"
#include "Engine/World.h"
#include "Core/TerritoryGuardCharacter.h"
#include "Core/TerritoryGuardSpawnPoint.h"
#include "Core/TerritoryGuardPostDefinition.h"
#include "Core/TerritoryDefinition.h"
#include "Core/TerritoryHierarchy.h"
#include "Core/TerritoryStealthProfile.h"
#include "Core/TerritoryDialogueTags.h"
#include "Core/TerritoryBlueprintLibrary.h"
#include "AI/TerritoryDiplomacyDialogue.h"
#include "UnrealFramework/NarrativeCharacter.h"
#include "Core/TerritoryDeveloperSettings.h"
#include "Core/TerritoryEvidenceTags.h"
#include "Subsystems/TerritoryEvidenceLedgerSubsystem.h"

#include "Core/TerritorySubjectLibrary.h"
#include "NarrativeStableActor.h"
#include "AI/NPCDefinition.h"
#include "AI/NarrativeCharacterSubsystem.h"
#include "AI/NarrativeNPCController.h"
#include "AI/Activities/NPCActivityComponent.h"
#include "AI/TerritoryNarrativeDeathSupport.h"
#include "UnrealFramework/NarrativeTeamAgentInterface.h"
#include "Character/CharacterDefinition.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "DrawDebugHelpers.h"
#include "NavigationSystem.h"
#include "Navigation/TerritoryNavigationMarkerComponent.h"
#include "Tales/NarrativeCondition.h"
#include "Tales/NarrativeEvent.h"
#include "Tales/NarrativeFunctionLibrary.h"
#include "Tales/TalesComponent.h"
#include "Tales/TerritoryTalesUtilities.h"
#include "Tales/TerritoryDiplomacyEvent.h"

namespace
{
	template<typename TObjectType>
	TArray<TObjectPtr<TObjectType>> CloneNarrativeArrayForTerritory(
		const TArray<TObjectPtr<TObjectType>>& Templates, ATerritoryVolume* Territory)
	{
		TArray<TObjectPtr<TObjectType>> Result;
		Result.Reserve(Templates.Num());
		for (TObjectType* Template : Templates)
		{
			Result.Add(Template
				? DuplicateObject<TObjectType>(Template, Territory)
				: nullptr);
		}
		return Result;
	}

	FTerritoryStateGameplayRules CloneGameplayRulesForTerritory(
		const FTerritoryStateGameplayRules& Template, ATerritoryVolume* Territory)
	{
		FTerritoryStateGameplayRules Result = Template;
		Result.EntryConditions = CloneNarrativeArrayForTerritory(Template.EntryConditions, Territory);
		Result.ExitConditions = CloneNarrativeArrayForTerritory(Template.ExitConditions, Territory);
		Result.EntryEvents = CloneNarrativeArrayForTerritory(Template.EntryEvents, Territory);
		Result.ExitEvents = CloneNarrativeArrayForTerritory(Template.ExitEvents, Territory);
		return Result;
	}

	FTerritoryStateConfig CloneStateConfigForTerritory(
		const FTerritoryStateConfig& Template, ATerritoryVolume* Territory)
	{
		FTerritoryStateConfig Result = Template;
		static_cast<FTerritoryStateGameplayRules&>(Result) = CloneGameplayRulesForTerritory(Template, Territory);
		for (auto& Pair : Result.FactionOverrides)
		{
			Pair.Value = CloneGameplayRulesForTerritory(Pair.Value, Territory);
		}
		return Result;
	}
}

ATerritoryVolume::ATerritoryVolume()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickInterval = 0.25f;
	bReplicates = true;

	BoundsShape = CreateDefaultSubobject<UBoxComponent>(TEXT("BoundsShape"));
	RootComponent = BoundsShape;

	if (UBoxComponent* Box = Cast<UBoxComponent>(BoundsShape))
	{
		Box->SetBoxExtent(FVector(500.f, 500.f, 200.f));
		Box->SetHiddenInGame(true, true);
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetGenerateOverlapEvents(false);
		Box->SetCanEverAffectNavigation(false);
		Box->bHiddenInGame = true;
		Box->bVisibleInReflectionCaptures = false;
	}

	// Proper subcomponent — visible in BP editor Components panel
	MapMarkerComponent = CreateDefaultSubobject<UTerritoryNavigationMarkerComponent>(TEXT("MapMarkerComponent"));
}

void ATerritoryVolume::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	ApplyTerritoryDefinition();
}

void ATerritoryVolume::BeginPlay()
{
	Super::BeginPlay();
	if (!ApplyTerritoryDefinition())
	{
		UE_LOG(LogTerritory, Error,
			TEXT("%s has no valid Territory Definition. Runtime activation is disabled; actor/Blueprint overrides are no longer an authoring source."),
			*GetPathName());
		SetActorTickEnabled(false);
		return;
	}

	// Force-disable collision on the BoundShape at runtime.
	// Blueprint CDO may override the constructor's NoCollision setting,
	// causing guards/enemies to collide with the volume and float on hit.
	if (BoundsShape)
	{
		BoundsShape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BoundsShape->SetGenerateOverlapEvents(false);
		BoundsShape->SetCanEverAffectNavigation(false);
		BoundsShape->SetVisibility(false, true); // Hide in game
	}

	// Authored references are authoritative, including spawn points intentionally
	// placed outside this volume's bounds.
	for (ATerritoryGuardSpawnPoint* SpawnPoint : GetGuardSpawnPoints())
	{
		SpawnPoint->BindToTerritory(this);
	}

	auto RegisterRuntimeTerritory = [this]()
	{
		UTerritoryRegistrySubsystem* Registry =
			GetWorld()->GetSubsystem<UTerritoryRegistrySubsystem>();
		if (!Registry) return false;
		const ETerritoryRegistrationResult RegResult = Registry->RegisterTerritory(this);
		if (RegResult != ETerritoryRegistrationResult::Success)
		{
			UE_LOG(LogTerritory, Error,
				TEXT("%s registration rejected (%d) — aborting gameplay activation"),
				*GetPathName(), static_cast<int32>(RegResult));
			SetActorTickEnabled(false);
			return false;
		}
		LastKnownBounds = GetTerritoryBounds();
		return true;
	};

	if (HasAuthority())
	{
		bool bInitializedFromLevelDefaults = false;
		bool bSeedConfiguredGarrisonAfterRegistration = false;
		// GUID must be baked at editor placement time.
		// If missing here, it means the level wasn't saved after GUID baking.
		if (!TerritoryGUID.IsValid())
		{
			UE_LOG(LogTerritory, Error,
				TEXT("%s has no valid TerritoryGUID — save/load will fail. "
					"Open the level in editor, select the actor, move it slightly, "
					"and save the level to bake a GUID."),
				*GetPathName());
		}

		bool bSuccessfullyLoaded = USaveSystemStatics::LoadSingleActor(this);

		if (!bSuccessfullyLoaded && !bLoadedFromSave)
		{
			bInitializedFromLevelDefaults = true;
			// Fresh territory — initialize from level defaults
			OwnershipData.MaxConcurrentAttackers = InitialMaxConcurrentAttackers;
			OwnershipData.PeriodicIncome = InitialPeriodicIncome;
			OwnershipData.GuardCost = InitialGuardCost;
			OwnershipData.GuardRecruitmentCost = InitialGuardRecruitmentCost;
			OwnershipData.OwningFaction = InitialOwningFaction;
			OwnershipData.State = ResolveInitialTerritoryState();
			OwnershipData.Availability = ResolveInitialTerritoryAvailability();
			OwnershipData.ContestingFaction = FGameplayTag();
			if (OwnershipData.Availability == ETerritoryAvailability::Unlocked)
			{
				OwnershipData.LockReason = FText();
			}
			if (OwnershipData.State == ETerritoryState::Unclaimed)
			{
				OwnershipData.OwningFaction = FGameplayTag();
				OwnershipData.ControlProgress = 0.f;
				OwnershipData.DesiredGuardCount = 0;
			}
			else
			{
				OwnershipData.ControlProgress = OwnershipData.State == ETerritoryState::Claimed
					? 1.f : 0.f;
				// Definition-owned guard posts late-bind while the Territory registers.
				// Capacity is therefore still zero here even when the Place has authored
				// posts. Seed the configured target after registration has resolved them.
				OwnershipData.DesiredGuardCount = 0;
				bSeedConfiguredGarrisonAfterRegistration =
					OwnershipData.OwningFaction.IsValid();
			}
		}
		else
		{
			// Bounded migration for saves authored before availability was separated
			// from political control. Preserve the owner and convert only the enum value.
			if (OwnershipData.State == ETerritoryState::Locked)
			{
				OwnershipData.Availability = ETerritoryAvailability::Locked;
				OwnershipData.State = OwnershipData.OwningFaction.IsValid()
					? ETerritoryState::Claimed : ETerritoryState::Unclaimed;
			}
			// Save loaded — sync level-config settings only
			OwnershipData.MaxConcurrentAttackers = InitialMaxConcurrentAttackers;
			OwnershipData.PeriodicIncome = InitialPeriodicIncome;
			OwnershipData.GuardCost = InitialGuardCost;
			OwnershipData.GuardRecruitmentCost = InitialGuardRecruitmentCost;
			if (OwnershipData.DesiredGuardCount < 0)
			{
				OwnershipData.DesiredGuardCount = 0;
				bSeedConfiguredGarrisonAfterRegistration =
					OwnershipData.OwningFaction.IsValid();
			}
		}

		// City and District are strategic aggregate read models. They never seed or
		// restore a physical garrison, and a fresh campaign never trusts a parent owner.
		if (ControlMode == ETerritoryControlMode::AggregateOnly)
		{
			OwnershipData.DesiredGuardCount = 0;
			OwnershipData.DefenderCount = 0;
			if (bInitializedFromLevelDefaults)
			{
				OwnershipData.OwningFaction = FGameplayTag();
				OwnershipData.State = ETerritoryState::Unclaimed;
				OwnershipData.ControlProgress = 0.f;
			}
		}

		PreviousOwningFaction = OwnershipData.OwningFaction;
		PreviousState = OwnershipData.State;
		PreviousAvailability = OwnershipData.Availability;
		bReplicationInitialized = true;
		PublishCaptureSummary();

		{
			const UTerritoryDeveloperSettings* DevSettings = GetDefault<UTerritoryDeveloperSettings>();
			if (DevSettings && DevSettings->ShouldDebugSaveLoad())
			{
				UE_LOG(LogTerritory, Log, TEXT("[SaveLoad] %s BeginPlay: owner=%s, state=%d, loaded=%d"),
					*GetTerritoryTag().ToString(),
					*OwnershipData.OwningFaction.ToString(),
					static_cast<int32>(OwnershipData.State),
					bSuccessfullyLoaded || bLoadedFromSave ? 1 : 0);
			}
			if (DevSettings && DevSettings->ShouldDebugAvailability())
			{
				UE_LOG(LogTerritory, Log,
					TEXT("[Availability] %s runtime=%s/state=%d initial=%s/state=%d source=%s parent=%s"),
					*GetTerritoryTag().ToString(),
					OwnershipData.Availability == ETerritoryAvailability::Locked
						? TEXT("Locked") : TEXT("Unlocked"),
					static_cast<int32>(OwnershipData.State),
					ResolveInitialTerritoryAvailability() == ETerritoryAvailability::Locked
						? TEXT("Locked") : TEXT("Unlocked"),
					static_cast<int32>(ResolveInitialTerritoryState()),
					bSuccessfullyLoaded || bLoadedFromSave
						? TEXT("CampaignSave") : TEXT("DefinitionSeed"),
					*GetParentTerritoryTag().ToString());
			}
		}

		// Register only after saved/default identity and political/availability state
		// are final. Parent reducers and WorldState listeners must never see CDO data.
		if (!RegisterRuntimeTerritory()) return;
		if (bSeedConfiguredGarrisonAfterRegistration)
		{
			OwnershipData.DesiredGuardCount =
				FMath::Clamp(GuardSpawnCount, 0, GetMaxGuardCount());
		}

		// Only diplomacy events opt into initial-state policy. Broadly firing the
		// EntryEvents array here would also execute rewards such as NE_GiveXP with
		// no player/ASC transition context and would replay story side effects.
		if (bInitializedFromLevelDefaults)
		{
			ApplyInitialStateDiplomacyPolicies();
		}

		// Registration resolves still-loaded posts before hydrating their records.
		// The Native callback during BeginPlay defers physical restore to here.
		ReconcileGuardsAfterLoad();
		RefreshGarrisonSnapshot();
	}
	else if (!RegisterRuntimeTerritory())
	{
		// Clients still register their replicated actor for local UI/navigation lookup.
		return;
	}

	// Components begin play before the actor registers and before fresh/save state
	// is reconciled. Re-apply the final navigation policy so locked territories are
	// absent and visible territories are registered with Narrative Navigation.
	if (MapMarkerComponent)
	{
		MapMarkerComponent->RefreshTerritoryMarker();
	}
	if (HasAuthority())
	{
		ReconcileAvailabilityDependentSystems(false);
	}

	// Fire BP-exposed initialization event (only reached if registration succeeded)
	OnTerritoryInitialized();

	// Story capture is driven by the complete bounds and therefore needs a small,
	// server-only reconciliation tick. Normal territories remain tickless unless a
	// debug overlay below also needs the actor tick.
	if (HasAuthority() && bStoryCaptureFromBounds)
	{
		if (ControlMode != ETerritoryControlMode::Independent)
		{
			UE_LOG(LogTerritory, Warning,
				TEXT("%s enables story capture from bounds but is not independently capturable; the story flow is disabled."),
				*GetPathName());
		}
		else
		{
			SetActorTickEnabled(true);
			ReconcileStoryBoundsContesters();
		}
	}

	// Enable ticking only when debug visual draw is enabled (PIE only)
#if ENABLE_DRAW_DEBUG
	const UTerritoryDeveloperSettings* DebugSettings = GetDefault<UTerritoryDeveloperSettings>();
	if (DebugSettings && DebugSettings->IsDebugEnabled()
		&& (DebugSettings->bDrawTerritoryBounds || DebugSettings->bDrawOwnershipOverlay
			|| DebugSettings->bDrawCaptureProgress || DebugSettings->bDrawGuardSpawnPoints
			|| DebugSettings->bDrawSpatialGrid))
	{
		SetActorTickEnabled(true);
	}
#endif
}

void ATerritoryVolume::ApplyInitialStateDiplomacyPolicies()
{
	if (!HasAuthority()) return;
	const FTerritoryStateConfig* Config = GetStateConfigs().Find(OwnershipData.State);
	if (!Config) return;

	for (const TObjectPtr<UNarrativeEvent>& EntryEvent : Config->EntryEvents)
	{
		UTerritorySetDiplomacyEvent* DiplomacyEvent =
			Cast<UTerritorySetDiplomacyEvent>(EntryEvent);
		if (!DiplomacyEvent || !DiplomacyEvent->bApplyWhenStateStartsActive) continue;

		FString FailedCondition;
		if (!TerritoryTales::DoEventConditionsPass(DiplomacyEvent, nullptr, nullptr,
			nullptr, &FailedCondition))
		{
			const UTerritoryDeveloperSettings* Settings =
				GetDefault<UTerritoryDeveloperSettings>();
			if (Settings && Settings->ShouldDebugTales()
				&& Settings->IsDebugLevelEnabled(6))
			{
				UE_LOG(LogTerritory, Log,
					TEXT("[InitialStateDiplomacy] %s skipped on %s because condition '%s' failed"),
					*DiplomacyEvent->GetGraphDisplayText(), *TerritoryTag.ToString(),
					*FailedCondition);
			}
			continue;
		}
		TerritoryTales::FScopedPrevalidatedEvent Prevalidated(DiplomacyEvent);
		TerritoryTales::ExecuteEvent(DiplomacyEvent, nullptr);
	}
}

void ATerritoryVolume::PublishCaptureSummary()
{
	if (!HasAuthority()) return;
	UWorld* World = GetWorld();
	if (!World) return;

	if (ATerritoryWorldState* WorldState =
		ATerritoryWorldState::FindTerritoryWorldState(this))
	{
		WorldState->PublishTerritorySummary(this);
	}
}

void ATerritoryVolume::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(DefenderDeathBindRetryTimer);
	ReleaseStoryBoundsContesters();
	if (UTerritoryRegistrySubsystem* Registry = GetWorld()->GetSubsystem<UTerritoryRegistrySubsystem>())
	{
		Registry->UnregisterTerritory(this);
	}

	RetireGuards(EndPlayReason == EEndPlayReason::RemovedFromWorld
		? EGuardRemovalReason::StreamingRetirement : EGuardRemovalReason::TerritoryDestroyed);

	for (const TWeakObjectPtr<AActor>& DefenderPtr : RegisteredDefenders)
	{
		if (DefenderPtr.IsValid())
		{
			UnbindDefenderDeath(DefenderPtr.Get());
		}
	}
	RegisteredDefenders.Empty();
	BoundDefenderASCs.Empty();
	PendingDefenderDeathBindAttempts.Empty();

	Super::EndPlay(EndPlayReason);
}

void ATerritoryVolume::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (HasAuthority())
	{
		if (bStoryCaptureFromBounds && ControlMode == ETerritoryControlMode::Independent)
		{
			ReconcileStoryBoundsContesters();
		}
		else if (!StoryBoundsContesters.IsEmpty())
		{
			ReleaseStoryBoundsContesters();
		}
	}

#if ENABLE_DRAW_DEBUG
	const UTerritoryDeveloperSettings* Settings = GetDefault<UTerritoryDeveloperSettings>();
	if (!Settings || !Settings->IsDebugEnabled()) return;

	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld()) return;

	const FVector Center = GetActorLocation();
	const FBox Bounds = GetTerritoryBounds();
	FQuat BoxRotation = FQuat::Identity;
	if (UBoxComponent* Box = Cast<UBoxComponent>(BoundsShape))
	{
		BoxRotation = Box->GetComponentQuat();
	}

	// Draw territory bounds
	if (Settings->bDrawTerritoryBounds)
	{
		DrawDebugBox(World, Bounds.GetCenter(), Bounds.GetExtent(), BoxRotation,
			FColor::White, false, 0.f, 0, 1.f);
	}

	// Draw ownership color overlay
	if (Settings->bDrawOwnershipOverlay && OwnershipData.OwningFaction.IsValid())
	{
		DrawDebugBox(World, Bounds.GetCenter(), Bounds.GetExtent(), BoxRotation,
			FColor::Green, false, 0.f, 1, 2.f);
	}

	// Draw capture progress bar above contested territories
	if (Settings->bDrawCaptureProgress && OwnershipData.State == ETerritoryState::Contested)
	{
		const FVector TopCenter(Center.X, Center.Y, Bounds.Max.Z + 100.f);
		const float BarWidth = 200.f;
		const float Progress = OwnershipData.ControlProgress;
		DrawDebugLine(World, TopCenter - FVector(BarWidth * 0.5f, 0, 0),
			TopCenter + FVector(BarWidth * Progress - BarWidth * 0.5f, 0, 0),
			FColor::Red, false, 0.f, 0, 3.f);
		DrawDebugLine(World, TopCenter - FVector(BarWidth * 0.5f, 0, 0),
			TopCenter + FVector(BarWidth * 0.5f, 0, 0),
			FColor::White, false, 0.f, 1, 1.f);
		DrawDebugString(World, TopCenter + FVector(0, 0, 20.f),
			FString::Printf(TEXT("%.0f%%"), Progress * 100.f),
			nullptr, FColor::White, 0.f, true);
	}

	// Draw guard spawn points and patrol routes
	if (Settings->bDrawGuardSpawnPoints)
	{
		for (const TObjectPtr<AActor>& SPActor : GuardSpawnPoints)
		{
			if (ATerritoryGuardSpawnPoint* SP = Cast<ATerritoryGuardSpawnPoint>(SPActor))
			{
				DrawDebugSphere(World, SP->GetActorLocation(), 30.f, 8, FColor::Yellow, false, 0.f, 0, 1.f);

				// Draw patrol route
				const TArray<FTerritoryPatrolNode>& Route = SP->GetEffectivePatrolRoute();
				for (int32 i = 0; i < Route.Num(); ++i)
				{
					const FVector& Node = Route[i].Location;
					DrawDebugSphere(World, Node, 15.f, 6, FColor::Cyan, false, 0.f, 0, 0.5f);
					if (i + 1 < Route.Num())
					{
						DrawDebugLine(World, Node, Route[i + 1].Location, FColor::Cyan, false, 0.f, 0, 1.f);
					}
					else if (SP->GetEffectiveLoopPatrol() && Route.Num() > 1)
					{
						DrawDebugLine(World, Node, Route[0].Location, FColor::Turquoise, false, 0.f, 0, 0.5f);
					}
				}
			}
		}
	}

	// Draw the same XY cells used by the registry's spatial hash. This setting
	// previously enabled actor ticking but drew nothing, which made the public
	// Developer Setting misleading. Very large volumes are sampled to keep the
	// debug overlay bounded.
	if (Settings->bDrawSpatialGrid)
	{
		const float CellSize = FMath::Max(500.f, Settings->SpatialCellSize);
		const int32 MinCellX = FMath::FloorToInt(Bounds.Min.X / CellSize);
		const int32 MaxCellX = FMath::FloorToInt(Bounds.Max.X / CellSize);
		const int32 MinCellY = FMath::FloorToInt(Bounds.Min.Y / CellSize);
		const int32 MaxCellY = FMath::FloorToInt(Bounds.Max.Y / CellSize);
		const int32 XLineCount = FMath::Max(1, MaxCellX - MinCellX + 2);
		const int32 YLineCount = FMath::Max(1, MaxCellY - MinCellY + 2);
		const int32 XStride = FMath::Max(1, FMath::CeilToInt(
			static_cast<float>(XLineCount) / 128.f));
		const int32 YStride = FMath::Max(1, FMath::CeilToInt(
			static_cast<float>(YLineCount) / 128.f));
		const float GridMinX = static_cast<float>(MinCellX) * CellSize;
		const float GridMaxX = static_cast<float>(MaxCellX + 1) * CellSize;
		const float GridMinY = static_cast<float>(MinCellY) * CellSize;
		const float GridMaxY = static_cast<float>(MaxCellY + 1) * CellSize;
		const float GridZ = Bounds.Min.Z + 2.f;

		for (int32 CellX = MinCellX; CellX <= MaxCellX + 1; CellX += XStride)
		{
			const float X = static_cast<float>(CellX) * CellSize;
			DrawDebugLine(World, FVector(X, GridMinY, GridZ),
				FVector(X, GridMaxY, GridZ), FColor::Blue, false, 0.f, 2, 0.75f);
		}
		for (int32 CellY = MinCellY; CellY <= MaxCellY + 1; CellY += YStride)
		{
			const float Y = static_cast<float>(CellY) * CellSize;
			DrawDebugLine(World, FVector(GridMinX, Y, GridZ),
				FVector(GridMaxX, Y, GridZ), FColor::Blue, false, 0.f, 2, 0.75f);
		}
	}
#endif
}

void ATerritoryVolume::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATerritoryVolume, OwnershipData);
	DOREPLIFETIME(ATerritoryVolume, GarrisonSnapshot);
}

// ═══════════════════════════════════════════════════════════════════════════════
// RepNotify — Clients receive replicated ownership changes here
// ═══════════════════════════════════════════════════════════════════════════════

void ATerritoryVolume::OnRep_OwnershipData()
{
	// On initial replication (late join), sync cached values without firing
	// synthetic ownership/state change events. PreviousOwningFaction defaults to
	// empty and PreviousState defaults to Unclaimed, so without this guard every
	// late-join client sees a full transition for every owned territory.
	if (!bReplicationInitialized)
	{
		bReplicationInitialized = true;
		PreviousOwningFaction = OwnershipData.OwningFaction;
		PreviousState = OwnershipData.State;
		PreviousAvailability = OwnershipData.Availability;
		return;
	}

	// Diff against cached values — only fire events for fields that actually changed
	if (PreviousOwningFaction != OwnershipData.OwningFaction)
	{
		// Fire cosmetic BP event on clients — invariants already ran on authority
		if (!HasAuthority())
		{
			OnOwnershipChanged(PreviousOwningFaction, OwnershipData.OwningFaction);
		}
		OnTerritoryOwnershipChanged.Broadcast(this, PreviousOwningFaction, OwnershipData.OwningFaction);
		if (const UTerritoryDeveloperSettings* Settings =
			GetDefault<UTerritoryDeveloperSettings>();
			Settings && Settings->ShouldDebugOwnership()
			&& Settings->IsDebugLevelEnabled(6))
		{
			UE_LOG(LogTerritory, Log, TEXT("[Client] %s ownership: %s → %s"),
				*GetTerritoryTag().ToString(),
				*PreviousOwningFaction.ToString(),
				*OwnershipData.OwningFaction.ToString());
		}
		PreviousOwningFaction = OwnershipData.OwningFaction;
	}

	if (PreviousState != OwnershipData.State)
	{
		// Fire cosmetic BP event on clients — invariants already ran on authority
		if (!HasAuthority())
		{
			OnStateChanged(PreviousState, OwnershipData.State);
		}
		OnTerritoryStateChangedDelegate.Broadcast(this, OwnershipData.State);
		if (const UTerritoryDeveloperSettings* Settings =
			GetDefault<UTerritoryDeveloperSettings>();
			Settings && Settings->ShouldDebugStateTransitions()
			&& Settings->IsDebugLevelEnabled(6))
		{
			UE_LOG(LogTerritory, Log, TEXT("[Client] %s state → %d"),
				*GetTerritoryTag().ToString(), static_cast<int32>(OwnershipData.State));
		}
		PreviousState = OwnershipData.State;
	}

	if (PreviousAvailability != OwnershipData.Availability)
	{
		OnTerritoryAvailabilityChanged.Broadcast(this, OwnershipData.Availability);
		PreviousAvailability = OwnershipData.Availability;
	}
}

// ═══════════════════════════════════════════════════════════════════════════════
// Editor Hooks — Generate stable GUIDs at edit time
// ═══════════════════════════════════════════════════════════════════════════════

#if WITH_EDITOR
void ATerritoryVolume::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
	Super::PostEditChangeProperty(PropertyChangedEvent);
	ApplyTerritoryDefinition();

	// Auto-generate GUID if not yet assigned (first time placed or edited)
	if (!TerritoryGUID.IsValid())
	{
		TerritoryGUID = FGuid::NewGuid();
		UE_LOG(LogTerritory, Log, TEXT("Generated editor-stable GUID for %s: %s"),
			*GetName(), *TerritoryGUID.ToString());
	}
	EnsureCounterAttackApproachIDs();
}

void ATerritoryVolume::EnsureCounterAttackApproachIDs()
{
	TSet<FName> UsedIDs;
	for (const FTerritoryAssaultApproach& Approach : CounterAttackApproaches)
	{
		if (!Approach.ApproachID.IsNone()) UsedIDs.Add(Approach.ApproachID);
	}

	bool bChanged = false;
	for (int32 Index = 0; Index < CounterAttackApproaches.Num(); ++Index)
	{
		FTerritoryAssaultApproach& Approach = CounterAttackApproaches[Index];
		if (!Approach.ApproachID.IsNone()) continue;

		const UEnum* ApproachTypeEnum = StaticEnum<ETerritoryAttackApproachType>();
		const FString TypeName = ApproachTypeEnum
			? ApproachTypeEnum->GetNameStringByValue(static_cast<int64>(Approach.Type))
			: TEXT("Approach");
		int32 Suffix = Index + 1;
		FName Candidate;
		do
		{
			Candidate = FName(*FString::Printf(TEXT("%s_%02d"), *TypeName, Suffix++));
		}
		while (UsedIDs.Contains(Candidate));

		Approach.ApproachID = Candidate;
		UsedIDs.Add(Candidate);
		bChanged = true;
	}
	if (bChanged)
	{
		MarkPackageDirty();
		UE_LOG(LogTerritory, Log, TEXT("Generated stable counterattack Approach IDs for %s"), *GetPathName());
	}
}

void ATerritoryVolume::PostDuplicate(EDuplicateMode::Type DuplicateMode)
{
	Super::PostDuplicate(DuplicateMode);

	// PIE world creation uses StaticDuplicateObject — must NOT regenerate GUID.
	// Only regenerate for actual editor duplication (user Ctrl+D).
	if (DuplicateMode == EDuplicateMode::Normal)
	{
		TerritoryGUID = FGuid::NewGuid();
		MarkPackageDirty();
	}
}

void ATerritoryVolume::PostActorCreated()
{
	Super::PostActorCreated();

	// Blueprint CDOs can carry a serialized GUID. A newly placed actor must not inherit
	// that identity, while loaded actors keep the GUID already saved in their level.
	if (GetWorld() && !GetWorld()->IsGameWorld()
		&& !HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		TerritoryGUID = FGuid::NewGuid();
		Modify();
		MarkPackageDirty();
	}
}

void ATerritoryVolume::PostEditImport()
{
	Super::PostEditImport();

	// Only regenerate in editor
	if (GetWorld() && !GetWorld()->IsGameWorld())
	{
		TerritoryGUID = FGuid::NewGuid();
		MarkPackageDirty();
	}
}
#endif

bool ATerritoryVolume::ApplyTerritoryDefinition()
{
	if (!TerritoryDefinition)
	{
		RuntimeStateConfigs.Reset();
		RuntimeDefenderDiedEvents.Reset();
		RuntimeAllDefendersDefeatedEvents.Reset();
		RuntimeFloorClearedEvents.Reset();
		return false;
	}
	return TerritoryDefinition->ApplyToTerritory(this);
}

void ATerritoryVolume::RebuildRuntimeNarrativeConfiguration(
	const UTerritoryDefinition& Definition)
{
	RuntimeStateConfigs.Reset();
	for (const TPair<ETerritoryState, FTerritoryStateConfig>& Pair :
		Definition.StateConfigs)
	{
		RuntimeStateConfigs.Add(Pair.Key,
			CloneStateConfigForTerritory(Pair.Value, this));
	}
	RuntimeDefenderDiedEvents.Reset();
	RuntimeAllDefendersDefeatedEvents.Reset();
	RuntimeFloorClearedEvents.Reset();

	// Floors and the defender-loss beats they depend on both belong to a Place. Only a Place
	// registers defenders (RegisterDefender hard-returns on AggregateOnly), so a City or a
	// District has no defender death to key a floor beat off and no floor rows to author in the
	// first place. Gating the clone on the Place is therefore the honest shape rather than a
	// restriction: before Floors moved onto the Place, an aggregate's floor entries always had a
	// zero guard ceiling and IsCleared() refuses to fire on a zero ceiling, so a floor beat on an
	// aggregate could never have run either. The merge is equivalent, not lossy.
	if (const UTerritoryPlaceDefinition* PlaceDefinition =
		Cast<UTerritoryPlaceDefinition>(&Definition))
	{
		RuntimeDefenderDiedEvents = CloneNarrativeArrayForTerritory(
			PlaceDefinition->DefenderDiedEvents, this);
		RuntimeAllDefendersDefeatedEvents = CloneNarrativeArrayForTerritory(
			PlaceDefinition->AllDefendersDefeatedEvents, this);

		for (const FTerritoryFloorTemplate& Floor : PlaceDefinition->Floors)
		{
			if (Floor.FloorClearedEvents.IsEmpty()) continue;
			FTerritoryFloorRuntimeEvents RuntimeEvents;
			RuntimeEvents.Events = CloneNarrativeArrayForTerritory(Floor.FloorClearedEvents, this);
			RuntimeFloorClearedEvents.Add(Floor.FloorIndex, MoveTemp(RuntimeEvents));
		}
	}
	// A Place with no floors leaves this map empty, which is the "nothing to run" case.
}

void ATerritoryVolume::EnsurePersistentTerritoryGUID()
{
	if (HasAnyFlags(RF_ClassDefaultObject | RF_ArchetypeObject))
	{
		return;
	}

	if (!TerritoryGUID.IsValid())
	{
		TerritoryGUID = FGuid::NewGuid();

#if WITH_EDITOR
		Modify();
		MarkPackageDirty();
#endif
	}
}

void ATerritoryVolume::Serialize(FArchive& Ar)
{
	if (Ar.IsSaveGame() && Ar.IsLoading()) ++GarrisonLoadGeneration;
	FTerritorySaveSerializationScope SaveScope(*this, Ar);
	Super::Serialize(Ar);
}

FGuid ATerritoryVolume::GetActorGUID_Implementation() const { return TerritoryGUID; }
void ATerritoryVolume::SetActorGUID_Implementation(const FGuid& NewGUID) { TerritoryGUID = NewGUID; }
void ATerritoryVolume::PrepareForSave_Implementation() { /* OwnershipData auto-saved via SaveGame */ }

void ATerritoryVolume::Load_Implementation()
{
	bLoadedFromSave = true;

	// Narrative's Serialize(Ar) just restored OwnershipData from the save.
	// Reconcile guards — despawn any stale BeginPlay guards, respawn for loaded owner.
	if (HasAuthority())
	{
		// Native keeps a reference into RecordMap while invoking this callback.
		// Guard EndPlay can save the retiring NPC and reallocate that map. Detach
		// gameplay participation now, but let its existing removal grace destroy
		// the physical actor after Native finishes reading the actor/components.
		TGuardValue<bool> GuardRecordRead(bDeferGuardDestructionForRecordLoad, true);
		if (!IsActorBeginningPlay()) ReconcileGuardsAfterLoad();
		if (UTerritoryControlSubsystem* Control = GetWorld()->GetSubsystem<UTerritoryControlSubsystem>();
			Control && ControlMode != ETerritoryControlMode::AggregateOnly)
		{
			Control->RestoreCaptureState(this, OwnershipData.ContestingFaction, OwnershipData.ControlProgress);
		}
		// Loading an actor in place may leave its garrison counts unchanged. The
		// campaign directory must still replace later ownership/history immediately,
		// including before this actor streams out or a client joins.
		PublishCaptureSummary();
		if (ATerritoryProperty* Property = Cast<ATerritoryProperty>(this))
		{
			if (UTerritoryEconomySubsystem* Economy = GetWorld()->GetSubsystem<UTerritoryEconomySubsystem>())
			{
				Economy->RefreshProductionSite(Property, true);
			}
		}
	}

	const UTerritoryDeveloperSettings* DevSettings = GetDefault<UTerritoryDeveloperSettings>();
	if (DevSettings && DevSettings->ShouldDebugSaveLoad())
	{
		UE_LOG(LogTerritory, Log, TEXT("[SaveLoad] %s Load_Implementation: owner=%s, state=%d, guards=%d"),
			*GetTerritoryTag().ToString(),
			*OwnershipData.OwningFaction.ToString(),
			static_cast<int32>(OwnershipData.State),
			SpawnedGuards.Num());
	}
}

void ATerritoryVolume::ReconcileGuardsAfterLoad()
{
	if (!HasAuthority() || !GetWorld() || bReconcilingGuardRestore) return;
	const uint64 LoadGeneration = GarrisonLoadGeneration;
	const FGuid LoadedGUID = TerritoryGUID;
	const FGameplayTag LoadedOwner = OwnershipData.OwningFaction;
	const auto IsRestoreCurrent = [this, LoadGeneration, LoadedGUID, LoadedOwner]()
	{
		return IsGameplayCallbackStateCurrent(LoadGeneration)
			&& TerritoryGUID == LoadedGUID && OwnershipData.OwningFaction == LoadedOwner;
	};
	const int32 LegacyDefenders = OwnershipData.DefenderCount;
	const TArray<ATerritoryGuardSpawnPoint*> SpawnPoints = GetGuardSpawnPoints();
	// Group hydration must finish before a post binding can deploy a guard or start
	// its reserve timer. Native can invoke post callbacks in either load order.
	{
	TGuardValue<bool> Reconciliation(bReconcilingGuardRestore, true);
	if (ControlMode == ETerritoryControlMode::AggregateOnly)
	{
		RetireGuards(EGuardRemovalReason::LoadReconcile);
		if (!IsRestoreCurrent()) return;
		RegisteredDefenders.Reset();
		OwnershipData.DesiredGuardCount = 0;
		OwnershipData.DefenderCount = 0;
		PreviousOwningFaction = OwnershipData.OwningFaction;
		PreviousState = OwnershipData.State;
		PreviousAvailability = OwnershipData.Availability;
		RefreshGarrisonSnapshot();
		return;
	}
	bHasDurableGuardPostRecords = false;
	LegacyGuardRestorePosts.Reset();
	TArray<FGuid> AuthoredPostIDs;
	UNarrativeSaveSubsystem* Save = GetWorld()->GetSubsystem<UNarrativeSaveSubsystem>();
	if (TerritoryDefinition)
	{
		for (const FTerritoryGuardPostTemplate& Post : TerritoryDefinition->GuardPosts)
		{
			if (!Post.StableGuardPostGUID.IsValid()) continue;
			AuthoredPostIDs.AddUnique(Post.StableGuardPostGUID);
			bHasDurableGuardPostRecords |= Save && Save->DoesRecordExist(Post.StableGuardPostGUID);
		}
	}
	for (ATerritoryGuardSpawnPoint* SpawnPoint : SpawnPoints)
	{
		if (!IsValid(SpawnPoint) || SpawnPoint->IsActorBeingDestroyed()) continue;
		AuthoredPostIDs.AddUnique(SpawnPoint->GetActorGUID_Implementation());
		if (bLoadedFromSave)
		{
			USaveSystemStatics::LoadSingleActor(SpawnPoint);
			if (!IsRestoreCurrent()) return;
		}
		bHasDurableGuardPostRecords |= SpawnPoint->bLoadedFromSave;
	}
	if (bLoadedFromSave && !bHasDurableGuardPostRecords)
	{
		// Only truly absent legacy occupancy permits a total-count migration.
		// Assign stable slots before actors arrive, so streaming order cannot move
		// survivors between posts. Explicit saved zero never enters this branch.
		AuthoredPostIDs.Sort([](const FGuid& A, const FGuid& B) { return A < B; });
		const int32 Count = FMath::Min(AuthoredPostIDs.Num(),
			CalculateGuardRestoreCount(true, GetDesiredGuardCount(), 0, LegacyDefenders));
		for (int32 Index = 0; Index < Count; ++Index) LegacyGuardRestorePosts.Add(AuthoredPostIDs[Index]);
	}
	RetireGuards(EGuardRemovalReason::LoadReconcile);
	if (!IsRestoreCurrent()) return;
	for (ATerritoryGuardSpawnPoint* SpawnPoint : SpawnPoints)
	{
		ReconcileRestoredGuardPost(SpawnPoint);
		if (!IsRestoreCurrent()) return;
	}
	}
	for (ATerritoryGuardSpawnPoint* SpawnPoint : SpawnPoints)
	{
		if (IsValid(SpawnPoint)) SpawnPoint->ResumePendingReserveSpawn();
	}

	// Sync RepNotify cache
	PreviousOwningFaction = OwnershipData.OwningFaction;
	PreviousState = OwnershipData.State;
	RefreshGarrisonSnapshot();
}

void ATerritoryVolume::ReconcileRestoredGuardPost(ATerritoryGuardSpawnPoint* SpawnPoint)
{
	if (!HasAuthority() || !IsValid(SpawnPoint) || SpawnPoint->IsActorBeingDestroyed()
		|| SpawnPoint->GetOwningTerritory() != this || IsActorBeingDestroyed()
		|| ControlMode == ETerritoryControlMode::AggregateOnly || !IsAvailableForGameplay()
		|| !ATerritoryGuardSpawnPoint::IsOwnerReserveDeploymentStateValid(
			OwnershipData.State, OwnershipData.OwningFaction, OwnershipData.ContestingFaction)) return;
	const bool bHasSavedSlot = SpawnPoint->bLoadedFromSave;
	const bool bRestoreLivingSlot = bHasSavedSlot
		? SpawnPoint->GetSavedActiveGuardCount() > 0
		: (SpawnPoint->GetSavedActiveGuardCount() > 0
			|| (SpawnPoint->bInitialGuardDeploymentPending && (!bLoadedFromSave
				|| (!bHasDurableGuardPostRecords
					&& LegacyGuardRestorePosts.Contains(SpawnPoint->GetActorGUID_Implementation())))));
	if (!bRestoreLivingSlot)
	{
		if (SpawnPoint->GetActiveGuardCount() > 0)
			RetireGuards(EGuardRemovalReason::LoadReconcile, SpawnPoint);
		return;
	}
	if (SpawnPoint->GetActiveGuardCount() == 0 && GetSpawnedGuardCount() < GetDesiredGuardCount())
	{
		TrySpawnSingleGuard(SpawnPoint, false);
	}
}

void ATerritoryVolume::OnRep_GarrisonSnapshot()
{
	OnGarrisonChanged.Broadcast(this, GarrisonSnapshot);
}

int32 ATerritoryVolume::CalculateGuardRestoreCount(bool bWasLoadedFromSave,
	int32 DesiredGuards, int32 SavedActiveGuards, int32 LegacyDefenderCount)
{
	const int32 BoundedDesired = FMath::Max(0, DesiredGuards);
	if (!bWasLoadedFromSave)
	{
		return BoundedDesired;
	}
	if (SavedActiveGuards <= 0 && LegacyDefenderCount > 0)
	{
		SavedActiveGuards = LegacyDefenderCount;
	}
	return FMath::Clamp(SavedActiveGuards, 0, BoundedDesired);
}

bool ATerritoryVolume::ShouldRespawn_Implementation() const { return false; }

// ─── ITerritoryOwnershipInterface ───

FGameplayTag ATerritoryVolume::GetTerritoryOwner_Implementation() const { return OwnershipData.OwningFaction; }
float ATerritoryVolume::GetTerritoryControlProgress_Implementation() const { return OwnershipData.ControlProgress; }
bool ATerritoryVolume::IsTerritoryContested_Implementation() const { return OwnershipData.State == ETerritoryState::Contested; }
FGameplayTag ATerritoryVolume::GetContestingFaction_Implementation() const { return OwnershipData.ContestingFaction; }

// ─── ITerritoryEventReceiverInterface ───

void ATerritoryVolume::OnTerritoryControlChanged_Implementation(FGameplayTag InTerritoryTag, FGameplayTag OldOwner, FGameplayTag NewOwner)
{
	// Self ownership change handled by OnOwnershipChanged; this is for external territory events
}

void ATerritoryVolume::OnTerritoryContested_Implementation(FGameplayTag InTerritoryTag, FGameplayTag ContestingFaction)
{
	if (InTerritoryTag == TerritoryTag)
	{
		SetContestingFaction(ContestingFaction);
	}
}

void ATerritoryVolume::OnTerritoryUncontested_Implementation(FGameplayTag InTerritoryTag)
{
	if (InTerritoryTag != TerritoryTag) return;
	SetContestingFaction(FGameplayTag());
}

void ATerritoryVolume::OnTerritoryStateChanged_Implementation(FGameplayTag InTerritoryTag, ETerritoryState NewState)
{
	// External state change notification — local state is managed by SetTerritoryState
}

FGameplayTag ATerritoryVolume::GetOwningFaction() const { return OwnershipData.OwningFaction; }
ETerritoryState ATerritoryVolume::GetTerritoryState() const { return OwnershipData.State; }
float ATerritoryVolume::GetControlProgress() const { return OwnershipData.ControlProgress; }
bool ATerritoryVolume::IsContested() const { return OwnershipData.State == ETerritoryState::Contested; }
FGameplayTag ATerritoryVolume::GetTerritoryTag() const { return TerritoryTag; }
FText ATerritoryVolume::GetTerritoryDisplayName() const { return TerritoryDisplayName; }

void ATerritoryVolume::SetContestingFaction(const FGameplayTag& Faction)
{
	if (!HasAuthority() || OwnershipData.ContestingFaction == Faction) return;
	FTerritoryOwnershipData Candidate = OwnershipData;
	Candidate.ContestingFaction = Faction;
	CommitOwnershipData(Candidate, FTerritoryTransitionContext());
}

bool ATerritoryVolume::IsAvailableForGameplay() const
{
	bool bWaitingForAncestors = false;
	return ResolveGameplayAvailability(bWaitingForAncestors);
}

bool ATerritoryVolume::ResolveGameplayAvailability(bool& bOutWaitingForAncestors) const
{
	bOutWaitingForAncestors = false;
	if (IsLocked()) return false;

	FGameplayTag ParentTag = GetParentTerritoryTag();
	if (!ParentTag.IsValid()) return true;

	UWorld* World = GetWorld();
	const UTerritoryRegistrySubsystem* Registry = World
		? World->GetSubsystem<UTerritoryRegistrySubsystem>() : nullptr;
	if (!World || !Registry)
	{
		bOutWaitingForAncestors = true;
		return false;
	}

	const ATerritoryWorldState* WorldState =
		ATerritoryWorldState::FindTerritoryWorldState(this);

	TSet<FGameplayTag> Visited;
	if (TerritoryTag.IsValid()) Visited.Add(TerritoryTag);
	while (ParentTag.IsValid())
	{
		if (Visited.Contains(ParentTag)) return false;
		Visited.Add(ParentTag);

		if (const ATerritoryVolume* LoadedParent =
			Registry->GetTerritoryByTag(ParentTag))
		{
			if (LoadedParent->IsLocked()) return false;
			ParentTag = LoadedParent->GetParentTerritoryTag();
			continue;
		}

		const FReplicatedCaptureSummary Summary = WorldState
			? WorldState->GetCaptureSummary(ParentTag) : FReplicatedCaptureSummary();
		if (Summary.TerritoryTag != ParentTag)
		{
			bOutWaitingForAncestors = true;
			return false;
		}
		if (Summary.Availability == ETerritoryAvailability::Locked) return false;
		ParentTag = Summary.ParentTerritoryTag;
	}
	return true;
}

FGameplayTagContainer ATerritoryVolume::GetActiveCommandCapabilities() const
{
	if (!IsAvailableForGameplay()) return FGameplayTagContainer();
	const FTerritoryStateGameplayRules* Config = GetStateGameplayRules(OwnershipData.State, OwnershipData.OwningFaction);
	return Config ? Config->GrantedCommandCapabilities : FGameplayTagContainer();
}

bool ATerritoryVolume::IsCommandCapabilityConfigured(const FGameplayTag& Capability) const
{
	if (!Capability.IsValid())
	{
		return false;
	}
	for (const TPair<ETerritoryState, FTerritoryStateConfig>& Pair : GetStateConfigs())
	{
		for (const auto& Override : Pair.Value.FactionOverrides)
		{
			if (Override.Value.GrantedCommandCapabilities.HasTagExact(Capability)) return true;
		}
		if (Pair.Value.GrantedCommandCapabilities.HasTagExact(Capability))
		{
			return true;
		}
	}
	return false;
}
int32 ATerritoryVolume::GetMaxConcurrentAttackers() const { return OwnershipData.MaxConcurrentAttackers; }
int32 ATerritoryVolume::GetDefenderCount() const
{
	return ControlMode == ETerritoryControlMode::AggregateOnly
		? 0 : OwnershipData.DefenderCount;
}
int32 ATerritoryVolume::GetPeriodicIncome() const { return OwnershipData.PeriodicIncome; }
int32 ATerritoryVolume::GetGuardCost() const { return OwnershipData.GuardCost; }

int32 ATerritoryVolume::GetMaxGuardCount() const
{
	if (ControlMode == ETerritoryControlMode::AggregateOnly)
	{
		return 0;
	}
	if (!HasAuthority())
	{
		return FMath::Max(0, GarrisonSnapshot.MaximumGuards);
	}

	// The Definition owns physical slot identities even while their actors are in
	// unloaded cells. Counting only registered actors would seed a permanent zero
	// staffing target when the Place begins play before its posts.
	TSet<FGuid> SlotIDs;
	if (TerritoryDefinition)
	{
		for (const FTerritoryGuardPostTemplate& Post : TerritoryDefinition->GuardPosts)
		{
			if (!Post.GuardPostID.IsNone() && Post.StableGuardPostGUID.IsValid())
			{
				SlotIDs.Add(Post.StableGuardPostGUID);
			}
		}
	}
	int32 UnidentifiedLoadedSlots = 0;
	for (ATerritoryGuardSpawnPoint* Post : GetGuardSpawnPoints())
	{
		const FGuid ID = Post->GetActorGUID_Implementation();
		if (ID.IsValid()) SlotIDs.Add(ID);
		else ++UnidentifiedLoadedSlots;
	}
	return SlotIDs.Num() + UnidentifiedLoadedSlots;
}

int32 ATerritoryVolume::GetPostCaptureGuardCount(
	const FTerritoryTransitionContext& TransitionContext) const

{
	return GetPostCaptureGuardCountForOwner(
		TransitionContext, TransitionContext.RequestingFaction);
}

int32 ATerritoryVolume::GetPostCaptureGuardCountForOwner(
	const FTerritoryTransitionContext& TransitionContext, const FGameplayTag& NewOwner) const
{
	const int32 ConfiguredCount = FMath::Clamp(GuardSpawnCount, 0, GetMaxGuardCount());
	switch (PostCaptureGarrisonPolicy)
	{
	case ETerritoryPostCaptureGarrisonPolicy::AlwaysUnstaffed:
		return 0;
	case ETerritoryPostCaptureGarrisonPolicy::PlayerChooses:
	{
		const APlayerController* PlayerController = TransitionContext.PlayerController;
		auto HasExactNarrativeFaction = [&NewOwner](const AActor* Actor)
		{
			const INarrativeTeamAgentInterface* TeamAgent =
				Cast<INarrativeTeamAgentInterface>(Actor);
			return TeamAgent && NewOwner.IsValid()
				&& TeamAgent->GetFactions().HasTagExact(NewOwner);
		};
		const bool bPlayerOwnsNewFaction = PlayerController
			&& (HasExactNarrativeFaction(PlayerController)
				|| HasExactNarrativeFaction(TransitionContext.TargetPawn)
				|| HasExactNarrativeFaction(PlayerController->GetPawn())
				|| HasExactNarrativeFaction(PlayerController->GetPlayerState<APlayerState>()));
		const bool bRequestMatchesOwner = !TransitionContext.RequestingFaction.IsValid()
			|| TransitionContext.RequestingFaction == NewOwner;

		// Hierarchy reducers and legacy Blueprint capture nodes can legitimately lose the
		// original pawn/controller while preserving the authoritative NewOwner. Recover the
		// player-owned-faction fact from every live controller, never from a first-player guess.
		// Exact Narrative membership prevents a parent tag from suppressing an unrelated AI
		// garrison. This makes PlayerChooses durable across Property -> District -> City cascades.
		bool bLivePlayerOwnsNewFaction = false;
		if (NewOwner.IsValid())
		{
			if (const UWorld* World = GetWorld())
			{
				for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
				{
					const APlayerController* LiveController = It->Get();
					if (LiveController
						&& (HasExactNarrativeFaction(LiveController)
							|| HasExactNarrativeFaction(LiveController->GetPawn())
							|| HasExactNarrativeFaction(LiveController->GetPlayerState<APlayerState>())))
					{
						bLivePlayerOwnsNewFaction = true;
						break;
					}
				}
			}
		}
		return ((bPlayerOwnsNewFaction && bRequestMatchesOwner) || bLivePlayerOwnsNewFaction)
			? 0 : ConfiguredCount;
	}
	case ETerritoryPostCaptureGarrisonPolicy::ConfiguredForEveryOwner:
	default:
		return ConfiguredCount;
	}
}

int32 ATerritoryVolume::GetGuardRecruitmentCost(int32 Count) const
{
	const int64 SafeCost = static_cast<int64>(FMath::Max(0, Count))
		* FMath::Max(0, OwnershipData.GuardRecruitmentCost);
	return SafeCost > MAX_int32 ? MAX_int32 : static_cast<int32>(SafeCost);
}

bool ATerritoryVolume::IsOwnedByFaction(const FGameplayTag& Faction) const
{
	return OwnershipData.State == ETerritoryState::Claimed && OwnershipData.OwningFaction == Faction;
}

FBox ATerritoryVolume::GetTerritoryBounds() const
{
	return BoundsShape ? BoundsShape->Bounds.GetBox() : FBox(ForceInit);
}

bool ATerritoryVolume::ContainsPoint(const FVector& WorldPoint) const
{
	if (UBoxComponent* Box = Cast<UBoxComponent>(BoundsShape))
	{
		// Transform-space containment — does NOT depend on collision geometry.
		// Transforms the world point into the box's local space and compares
		// against the unscaled box extent. Handles rotated boxes correctly.
		const FTransform& BoxTransform = Box->GetComponentTransform();
		const FVector LocalPoint = BoxTransform.InverseTransformPosition(WorldPoint);
		const FVector Extent = Box->GetUnscaledBoxExtent();
		return FMath::Abs(LocalPoint.X) <= Extent.X
			&& FMath::Abs(LocalPoint.Y) <= Extent.Y
			&& FMath::Abs(LocalPoint.Z) <= Extent.Z;
	}
	if (BoundsShape)
	{
		FBoxSphereBounds Bounds = BoundsShape->CalcBounds(BoundsShape->GetComponentTransform());
		return Bounds.GetBox().IsInside(WorldPoint);
	}
	return false;
}

FGameplayTag ATerritoryVolume::GetParentTerritoryTag() const
{
	return ParentTerritoryTag;
}

FGameplayTag ATerritoryVolume::GetInitialOwningFaction() const
{
	return InitialOwningFaction;
}

ETerritoryControlMode ATerritoryVolume::GetControlMode() const
{
	return ControlMode;
}

const FTerritoryStateGameplayRules* ATerritoryVolume::GetStateGameplayRules(
	ETerritoryState State, const FGameplayTag& OwnerFaction) const
{
	const FTerritoryStateConfig* Config = GetStateConfigs().Find(State);
	return Config ? &Config->ForFaction(OwnerFaction) : nullptr;
}

FTerritoryStateGameplayRules ATerritoryVolume::GetActiveStateGameplayRules() const
{
	const FTerritoryStateGameplayRules* Rules = GetStateGameplayRules(
		IsLocked() ? ETerritoryState::Locked : GetTerritoryState(), GetOwningFaction());
	return Rules ? *Rules : FTerritoryStateGameplayRules();
}

bool ATerritoryVolume::DoStateRulesAllowAssault(FGameplayTag AttackingFaction,
	bool bExplicitNarrativeRequest) const
{
	return GetActiveStateGameplayRules().AllowsAssault(AttackingFaction, bExplicitNarrativeRequest);
}

const TMap<ETerritoryState, FTerritoryStateConfig>&
ATerritoryVolume::GetStateConfigs() const
{
	return RuntimeStateConfigs;
}

const TArray<TObjectPtr<UNarrativeEvent>>&
ATerritoryVolume::GetDefenderDiedEvents() const
{
	return RuntimeDefenderDiedEvents;
}

const TArray<TObjectPtr<UNarrativeEvent>>&
ATerritoryVolume::GetAllDefendersDefeatedEvents() const
{
	return RuntimeAllDefendersDefeatedEvents;
}

UTerritoryStealthProfile* ATerritoryVolume::GetActiveStealthProfile() const
{
	if (ControlMode == ETerritoryControlMode::AggregateOnly) return nullptr;
	if (const FTerritoryStateConfig* Config = GetStateConfigs().Find(OwnershipData.State))
	{
		if (Config->StealthProfileOverride)
		{
			return Config->StealthProfileOverride;
		}
	}
	return TerritoryDefinition ? TerritoryDefinition->DefaultStealthProfile : nullptr;
}

bool ATerritoryVolume::ShouldShowGameplayHUD() const
{
	// Missing Definitions are invalid authoring, but preserving the historical
	// visible behavior makes the failure diagnosable instead of silently hiding it.
	return !TerritoryDefinition || TerritoryDefinition->bShowGameplayHUD;
}

bool ATerritoryVolume::GetActiveTerritoryAudioConfig(
	FTerritoryStateAudioConfig& OutConfig) const
{
	// Availability is presented before political control everywhere else in the
	// framework. A locally or hierarchically unavailable Territory therefore
	// selects the Locked row without reviving the removed legacy Locked state.
	const ETerritoryState AudioState = IsAvailableForGameplay()
		? OwnershipData.State : ETerritoryState::Locked;
	if (const FTerritoryStateConfig* Config = GetStateConfigs().Find(AudioState))
	{
		OutConfig = Config->Audio;
		return true;
	}

	OutConfig = FTerritoryStateAudioConfig();
	return false;
}

EDiplomacyState ATerritoryVolume::ResolveOwnerRelationship(const FGameplayTag& Faction) const
{
	const FGameplayTag OwnerFaction = GetOwningFaction();
	const UWorld* World = GetWorld();
	const UTerritoryDiplomacySubsystem* Diplomacy = World
		? World->GetSubsystem<UTerritoryDiplomacySubsystem>()
		: nullptr;
	if (Diplomacy && OwnerFaction.IsValid() && Faction.IsValid())
	{
		return Diplomacy->GetDiplomacyState(OwnerFaction, Faction);
	}
	return EDiplomacyState::None;
}

bool ATerritoryVolume::ShouldAdmitStoryBoundsContest(const AActor* Pawn, const FGameplayTag& Faction) const
{
	// One shared rule owns this gate, the stealth exposure escalation and the guard engagement
	// decision, so a holstered visitor cannot be contested or attacked by any of them.
	const UTerritoryControlSubsystem* Control = GetWorld()
		? GetWorld()->GetSubsystem<UTerritoryControlSubsystem>()
		: nullptr;
	FTerritoryInfiltrationSnapshot Snapshot;
	const UTerritoryStealthProfile* Profile = GetActiveStealthProfile();
	const bool bAggressor = Control && Control->GetInfiltrationSnapshot(this, Pawn, Snapshot)
		&& UTerritoryBlueprintLibrary::IsRecentAggressiveStealthEvidence(this, Snapshot,
			Profile ? Profile->AggressionEvidenceWindow : 0.f);
	return UTerritoryBlueprintLibrary::DoesPawnAdmitStoryContest(
		Pawn, this, Profile, bAggressor);
}

void ATerritoryVolume::SyncDefenderDialogueStates(const FGameplayTag& OwnerRelationshipTag)
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World)
	{
		return;
	}

	const double Now = World->GetTimeSeconds();
	ETerritoryDialogueState DesiredState = ETerritoryDialogueState::Neutral;
	if (OwnerRelationshipTag == TerritoryDialogueTags::StateHostile)
	{
		DesiredState = ETerritoryDialogueState::Hostile;
	}
	else if (OwnerRelationshipTag == TerritoryDialogueTags::StateAlly)
	{
		DesiredState = ETerritoryDialogueState::Ally;
	}

	for (AActor* Defender : GetRegisteredDefenders())
	{
		if (!IsValid(Defender))
		{
			continue;
		}
		UTerritoryDiplomacyDialogueComponent* Dialogue =
			Defender->FindComponentByClass<UTerritoryDiplomacyDialogueComponent>();
		if (!Dialogue)
		{
			continue;
		}

		// A holstered-weapon warning owns the state for its cooldown window; never stomp it early.
		if (const double* WaryUntil = WaryDialogueStateUntil.Find(Defender))
		{
			if (Now < *WaryUntil)
			{
				continue;
			}
			WaryDialogueStateUntil.Remove(Defender);
			if (Dialogue->GetDialogueState() == ETerritoryDialogueState::Wary)
			{
				Dialogue->ClearDialogueState();
			}
		}

		FGameplayTag& Applied = DefenderDialogueStateApplied.FindOrAdd(Defender);
		if (OwnerRelationshipTag.IsValid())
		{
			if (Applied != OwnerRelationshipTag)
			{
				Dialogue->ApplyDialogueState(DesiredState);
				Applied = OwnerRelationshipTag;
			}
		}
		else if (Applied.IsValid())
		{
			Dialogue->ClearDialogueState();
			Applied = FGameplayTag();
		}
	}
}

bool ATerritoryVolume::WarnHolsteredWeaponIfDue(AActor* Pawn)
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World || !IsValid(Pawn))
	{
		return false;
	}

	const UTerritoryStealthProfile* Profile = GetActiveStealthProfile();
	const float Cooldown = Profile
		? Profile->GetEffectiveHolsteredWeaponWarningCooldown()
		: 20.f;
	const double Now = World->GetTimeSeconds();
	const double* LastWarning = HolsteredWeaponWarningTimes.Find(Pawn);
	if (LastWarning && Cooldown > 0.f && Now - *LastWarning < Cooldown)
	{
		return false;
	}

	const FGameplayTag WarningTag = Profile
		? Profile->GetEffectiveHolsteredWeaponWarningTag()
		: TerritoryDialogueTags::WarnHolsteredWeapon;

	// The nearest live defender delivers the line. The line itself lives in the guard's tagged
	// dialogue set, so cooldown and listener distance stay authored in data.
	AActor* NearestDefender = nullptr;
	float BestDistanceSq = TNumericLimits<float>::Max();
	for (AActor* Defender : GetRegisteredDefenders())
	{
		if (!IsValid(Defender))
		{
			continue;
		}
		const float DistanceSq = FVector::DistSquared(Defender->GetActorLocation(), Pawn->GetActorLocation());
		if (DistanceSq < BestDistanceSq)
		{
			BestDistanceSq = DistanceSq;
			NearestDefender = Defender;
		}
	}
	if (!NearestDefender)
	{
		return false;
	}

	if (UTerritoryDiplomacyDialogueComponent* Dialogue =
		NearestDefender->FindComponentByClass<UTerritoryDiplomacyDialogueComponent>())
	{
		// Only throttle when the line actually started: a listener already inside a dialogue, a
		// missing row or an authored gate must not swallow the warning for the whole cooldown.
		if (!Dialogue->RequestTaggedDialogue(WarningTag, Pawn))
		{
			return false;
		}

		// Wary for the length of this warning's cooldown: the Place is suspicious of a holstered
		// visitor, which is what the dialogue-state tags express without a state machine.
		Dialogue->ApplyDialogueState(ETerritoryDialogueState::Wary);
		WaryDialogueStateUntil.Add(NearestDefender, Now + FMath::Max(Cooldown, 2.f));
	}
	else
	{
		return false;
	}
	HolsteredWeaponWarningTimes.Add(Pawn, Now);
	return true;
}

void ATerritoryVolume::ReconcileStoryBoundsContesters()
{
	UWorld* World = GetWorld();
	UTerritoryControlSubsystem* Control = World
		? World->GetSubsystem<UTerritoryControlSubsystem>() : nullptr;
	if (!HasAuthority() || !World || !Control || !bStoryCaptureFromBounds
		|| ControlMode != ETerritoryControlMode::Independent
		|| !IsAvailableForGameplay())
	{
		ReleaseStoryBoundsContesters();
		SyncDefenderDialogueStates(FGameplayTag());
		return;
	}
	const bool bCapturePaused = IsPrimaryRuntimeRuleSuspendedWithContext(
		ETerritoryQuestOverrideEffect::AutomaticCapture, nullptr);

	TSet<TWeakObjectPtr<AActor>> SeenInside;
	// War wins over alliance when visitors from both are inside at once.
	FGameplayTag OwnerRelationshipTag;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* Controller = It->Get();
		APawn* Pawn = Controller ? Controller->GetPawn() : nullptr;
		if (!Pawn || !ContainsPoint(Pawn->GetActorLocation()))
		{
			continue;
		}

		if (const UNarrativeAbilitySystemComponent* ASC =
			FTerritoryNarrativeProAdapter::ResolveAbilitySystem(Pawn))
		{
			if (ASC->IsDead())
			{
				continue;
			}
		}

		const FGameplayTag Faction =
			UTerritoryBlueprintLibrary::GetActorPrimaryFaction(this, Pawn);
		if (!Faction.IsValid() || IsOwnedByFaction(Faction))
		{
			continue;
		}

		SeenInside.Add(Pawn);
		switch (ResolveOwnerRelationship(Faction))
		{
		case EDiplomacyState::War:
			OwnerRelationshipTag = TerritoryDialogueTags::StateHostile;
			break;
		case EDiplomacyState::Alliance:
			if (OwnerRelationshipTag != TerritoryDialogueTags::StateHostile)
			{
				OwnerRelationshipTag = TerritoryDialogueTags::StateAlly;
			}
			break;
		default:
			break;
		}
		const TWeakObjectPtr<AActor> PawnKey(Pawn);
		if (const FGameplayTag* PreviousFaction = StoryBoundsInfiltrators.Find(PawnKey);
			PreviousFaction && *PreviousFaction != Faction)
		{
			Control->UnregisterInfiltrator(this, Pawn);
			StoryBoundsInfiltrators.Remove(PawnKey);
		}
		if (const FGameplayTag* PreviousFaction = StoryBoundsContesters.Find(PawnKey);
			PreviousFaction && *PreviousFaction != Faction)
		{
			Control->UnregisterStoryBoundsContester(this, Pawn, *PreviousFaction);
			StoryBoundsContesters.Remove(PawnKey);
		}

		// Stealth first: inside a stealth-enabled Place a visitor becomes an undetected infiltrator
		// before any contest rule runs. While hidden (or while escalation is Local Alarm) the guards
		// investigate evidence only: no holstered-weapon warning line and no story-bounds contest.
		// Crouching into a Place therefore stays hidden instead of summoning a guard to lecture you.
		const bool bStealthPlace = Control->IsStealthInfiltrationEnabled(this);
		bool bHiddenInfiltrator = false;
		if (bStealthPlace)
		{
			if (Control->RegisterInfiltrator(this, Pawn, Faction))
			{
				StoryBoundsInfiltrators.Add(PawnKey, Faction);
				const UTerritoryStealthProfile* StealthProfile = GetActiveStealthProfile();
				const bool bMayEscalateToContest = StealthProfile
					&& StealthProfile->EscalationScope
						!= ETerritoryStealthEscalationScope::LocalAlarm;
				bHiddenInfiltrator = !bMayEscalateToContest
					|| !Control->IsInfiltratorExposed(this, Pawn);
			}
		}
		else if (StoryBoundsInfiltrators.Remove(PawnKey) > 0)
		{
			Control->UnregisterInfiltrator(this, Pawn);
		}

		if (bHiddenInfiltrator)
		{
			// Investigate-only. Evidence already dispatched investigators; the Place must not warn,
			// contest, or commit a Contested read model for a player it cannot identify yet.
			Control->UnregisterStoryBoundsContester(this, Pawn, Faction);
			StoryBoundsContesters.Remove(PawnKey);
			continue;
		}

		// Story-bounds gate for a non-stealth Place, or for an already exposed infiltrator: a
		// holstered weapon must not open the confrontation. Drawing the weapon admits the contest on
		// the next evaluation, and a faction already at war is admitted immediately.
		if (!ShouldAdmitStoryBoundsContest(Pawn, Faction))
		{
			Control->UnregisterStoryBoundsContester(this, Pawn, Faction);
			StoryBoundsContesters.Remove(PawnKey);
			// In a stealth Place the reaction is investigation, never a warning line.
			if (!bStealthPlace && WarnHolsteredWeaponIfDue(Pawn))
			{
				// Sparse by design: only the frames that actually deliver a line log.
				if (const UTerritoryDeveloperSettings* Settings = GetDefault<UTerritoryDeveloperSettings>();
					Settings && (Settings->ShouldDebugStealth() || Settings->ShouldDebugCapture()))
				{
					UE_LOG(LogTerritory, Log,
						TEXT("[ContestGate] %s: %s (faction %s) is holstered and relationship is %d - warned instead of contested."),
						*GetTerritoryTag().ToString(), *Pawn->GetName(), *Faction.ToString(),
						static_cast<int32>(ResolveOwnerRelationship(Faction)));
				}
			}
			continue;
		}

		if (bCapturePaused)
		{
			// A quest capture lock does not erase what the guards already know.
			Control->UnregisterStoryBoundsContester(this, Pawn, Faction);
			StoryBoundsContesters.Remove(PawnKey);
		}
		else if (Control->TryRegisterStoryBoundsContester(this, Pawn, Faction))
		{
			const bool bNewContester = !StoryBoundsContesters.Contains(PawnKey);
			StoryBoundsContesters.Add(PawnKey, Faction);
			if (bNewContester)
			{
				// Logged once per player, not per tick, so a report of "still contested" is decidable.
				if (const UTerritoryDeveloperSettings* Settings = GetDefault<UTerritoryDeveloperSettings>();
					Settings && (Settings->ShouldDebugStealth() || Settings->ShouldDebugCapture()))
				{
					int32 EvidenceValue = -1;
					if (const UTerritoryControlSubsystem* ControlSubsystem = GetWorld()
						? GetWorld()->GetSubsystem<UTerritoryControlSubsystem>() : nullptr)
					{
						FTerritoryInfiltrationSnapshot Snapshot;
						if (ControlSubsystem->GetInfiltrationSnapshot(this, Pawn, Snapshot))
						{
							EvidenceValue = static_cast<int32>(Snapshot.LastEvidence);
						}
					}
					const UTerritoryStealthProfile* LogProfile = GetActiveStealthProfile();
					UE_LOG(LogTerritory, Log,
						TEXT("[ContestGate] %s: %s (faction %s) started the story-bounds contest (wielded=%d, relationship=%d, aggressor=%d, evidence=%d, profile=%s, requires=%d, ignoreWar=%d, admit=%d)."),
						*GetTerritoryTag().ToString(), *Pawn->GetName(), *Faction.ToString(),
						UTerritoryBlueprintLibrary::IsPawnWieldingWeapon(Pawn) ? 1 : 0,
						static_cast<int32>(ResolveOwnerRelationship(Faction)),
						UTerritoryBlueprintLibrary::IsAggressiveStealthEvidence(
							static_cast<ETerritoryStealthEvidence>(FMath::Max(0, EvidenceValue))) ? 1 : 0,
						EvidenceValue,
						*GetNameSafe(LogProfile),
						LogProfile && LogProfile->bContestRequiresWieldedWeapon ? 1 : 0,
						LogProfile && LogProfile->bContestRequiresWieldedWeaponEvenAtWar ? 1 : 0,
						ShouldAdmitStoryBoundsContest(Pawn, Faction) ? 1 : 0);
				}
			}
		}
	}

	TArray<TWeakObjectPtr<AActor>> ToRelease;
	for (const TPair<TWeakObjectPtr<AActor>, FGameplayTag>& Pair : StoryBoundsContesters)
	{
		if (!Pair.Key.IsValid() || !SeenInside.Contains(Pair.Key))
		{
			ToRelease.Add(Pair.Key);
		}
	}
	for (const TPair<TWeakObjectPtr<AActor>, FGameplayTag>& Pair : StoryBoundsInfiltrators)
	{
		if ((!Pair.Key.IsValid() || !SeenInside.Contains(Pair.Key))
			&& !ToRelease.Contains(Pair.Key))
		{
			ToRelease.Add(Pair.Key);
		}
	}
	for (const TWeakObjectPtr<AActor>& Participant : ToRelease)
	{
		if (AActor* Actor = Participant.Get())
		{
			if (const FGameplayTag* Faction = StoryBoundsContesters.Find(Participant))
			{
				Control->UnregisterStoryBoundsContester(this, Actor, *Faction);
			}
			// A player who left the bounds starts fresh: the next entry may warn again.
			HolsteredWeaponWarningTimes.Remove(Participant);
		}
		if (AActor* Actor = Participant.Get())
		{
			if (StoryBoundsInfiltrators.Contains(Participant))
			{
				const UTerritoryStealthProfile* Profile = GetActiveStealthProfile();
				const bool bKeepOutsideExposure = !ContainsPoint(Actor->GetActorLocation())
					&& Profile && Profile->bRespondToOutsideThreats
					&& Control->IsStealthInfiltrationEnabled(this)
					&& Control->IsInfiltratorExposed(this, Actor);
				if (!bKeepOutsideExposure) Control->UnregisterInfiltrator(this, Actor);
			}
		}
		StoryBoundsInfiltrators.Remove(Participant);
		StoryBoundsContesters.Remove(Participant);
	}

	// Dialogue state follows the same evaluation: Hostile or Ally from the owner's relationship to whoever
	// is inside, Wary while a holstered warning is being delivered, otherwise no Territory dialogue state.
	SyncDefenderDialogueStates(OwnerRelationshipTag);
}

void ATerritoryVolume::ReleaseStoryBoundsContesters()
{
	UWorld* World = GetWorld();
	UTerritoryControlSubsystem* Control = World
		? World->GetSubsystem<UTerritoryControlSubsystem>() : nullptr;
	if (Control)
	{
		for (const TPair<TWeakObjectPtr<AActor>, FGameplayTag>& Pair : StoryBoundsContesters)
		{
			if (AActor* Participant = Pair.Key.Get())
			{
				Control->UnregisterStoryBoundsContester(this, Participant, Pair.Value);
			}
		}
		for (const TPair<TWeakObjectPtr<AActor>, FGameplayTag>& Pair : StoryBoundsInfiltrators)
		{
			if (AActor* Participant = Pair.Key.Get())
			{
				Control->UnregisterInfiltrator(this, Participant);
			}
		}
	}
	StoryBoundsContesters.Empty();
	StoryBoundsInfiltrators.Empty();
}

void ATerritoryVolume::ReconcileAvailabilityDependentSystems(bool bAllowFreshStaffing)
{
	if (!HasAuthority()) return;

	// City/District availability gates descendants without rewriting their local
	// availability or political ownership. Reconcile all loaded Places because
	// World Partition may leave an intermediate parent represented only by WorldState.
	if (ControlMode == ETerritoryControlMode::AggregateOnly)
	{
		UTerritoryRegistrySubsystem* Registry = GetWorld()
			? GetWorld()->GetSubsystem<UTerritoryRegistrySubsystem>() : nullptr;
		if (!Registry) return;
		ATerritoryWorldState* WorldState =
			ATerritoryWorldState::FindTerritoryWorldState(this);
		const FGameplayTag ChangedAncestorTag = GetTerritoryTag();
		auto IsExactDescendant = [Registry, WorldState, ChangedAncestorTag](
			const ATerritoryVolume* Candidate)
		{
			if (!Candidate || !ChangedAncestorTag.IsValid()) return false;
			const UTerritoryDefinition* CandidateDefinition =
				Candidate->GetTerritoryDefinition();
			if (!CandidateDefinition
				|| CandidateDefinition->TerritoryTag != Candidate->GetTerritoryTag())
			{
				return false;
			}
			TSet<FGameplayTag> Visited;
			FGameplayTag ChildTag = Candidate->GetTerritoryTag();
			FGameplayTag ParentTag = Candidate->GetParentTerritoryTag();
			while (ParentTag.IsValid() && !Visited.Contains(ParentTag))
			{
				Visited.Add(ParentTag);
				if (const ATerritoryVolume* Parent =
					Registry->GetTerritoryByTag(ParentTag))
				{
					bool bAuthorsChild = false;
					if (const UTerritoryCityDefinition* City =
						Cast<UTerritoryCityDefinition>(Parent->GetTerritoryDefinition()))
					{
						bAuthorsChild = City->Districts.ContainsByPredicate(
							[ChildTag](const UTerritoryDistrictDefinition* District)
							{
								return District && District->TerritoryTag == ChildTag;
							});
					}
					else if (const UTerritoryDistrictDefinition* District =
						Cast<UTerritoryDistrictDefinition>(Parent->GetTerritoryDefinition()))
					{
						bAuthorsChild = District->Places.ContainsByPredicate(
							[ChildTag](const UTerritoryPlaceDefinition* Place)
							{
								return Place && Place->TerritoryTag == ChildTag;
							});
					}
					if (!bAuthorsChild) return false;
					if (ParentTag == ChangedAncestorTag) return true;
					ChildTag = ParentTag;
					ParentTag = Parent->GetParentTerritoryTag();
					continue;
				}
				if (!WorldState) return false;
				const FReplicatedCaptureSummary Summary =
					WorldState->GetCaptureSummary(ParentTag);
				if (Summary.TerritoryTag != ParentTag) return false;
				if (ParentTag == ChangedAncestorTag) return true;
				ChildTag = ParentTag;
				ParentTag = Summary.ParentTerritoryTag;
			}
			return false;
		};
		for (ATerritoryVolume* Territory : Registry->GetAllTerritories())
		{
			if (Territory && Territory != this
				&& Territory->GetControlMode() == ETerritoryControlMode::Independent
				&& IsExactDescendant(Territory))
			{
				Territory->ReconcileAvailabilityDependentSystems(bAllowFreshStaffing);
			}
		}
		return;
	}

	bool bWaitingForAncestors = false;
	if (!ResolveGameplayAvailability(bWaitingForAncestors))
	{
		if (bWaitingForAncestors)
		{
			// A missing City/District row is a load-order wait, not an authored lock.
			// Preserve living slots, exhausted reserves and pending timer delay.
			RetireGuards(EGuardRemovalReason::StreamingRetirement);
			return;
		}
		if (UTerritoryControlSubsystem* Control = GetWorld()
			? GetWorld()->GetSubsystem<UTerritoryControlSubsystem>() : nullptr)
		{
			if (!IsLocked() && GetTerritoryState() == ETerritoryState::Contested)
			{
				Control->ResetCapture(this);
			}
			else
			{
				Control->ClearCaptureTrackingOnly(this);
			}
		}
		ReleaseStoryBoundsContesters();
		CancelPendingReserveDeployments();
		DespawnGuards();
		RefreshGarrisonSnapshot();
		return;
	}

	if (bAllowFreshStaffing && GetTerritoryState() == ETerritoryState::Claimed
		&& GetOwningFaction().IsValid() && GetDesiredGuardCount() > 0)
	{
		SpawnGuardsToCount(GetDesiredGuardCount());
	}
	// Ancestor registration can make already-loaded posts eligible for the first
	// time. Reconcile exact saved/fresh slots without retiring a live cohort or
	// reloading old campaign records over casualties sustained since the load.
	const uint64 ReconcileGeneration = GarrisonLoadGeneration;
	const FGameplayTag ReconcileOwner = OwnershipData.OwningFaction;
	for (ATerritoryGuardSpawnPoint* Post : GetGuardSpawnPoints())
	{
		ReconcileRestoredGuardPost(Post);
		if (!IsGameplayCallbackStateCurrent(ReconcileGeneration)
			|| OwnershipData.OwningFaction != ReconcileOwner) return;
		if (IsValid(Post)) Post->ResumePendingReserveSpawn();
	}
	RefreshGarrisonSnapshot();
}

ETerritoryState ATerritoryVolume::ResolveInitialTerritoryState() const
{
	// Political control only — who holds the ground at the start of a new campaign. Availability
	// ("may this participate at all") is a separate question, answered by
	// ResolveInitialTerritoryAvailability().
	return TerritoryResolveInitialPoliticalState(InitialState, InitialOwningFaction.IsValid());
}

ETerritoryAvailability ATerritoryVolume::ResolveInitialTerritoryAvailability() const
{
	return TerritoryResolveInitialAvailability(InitialState, InitialAvailability);
}

void ATerritoryVolume::SetOwningFaction(const FGameplayTag& NewFaction)
{
	if (!HasAuthority() || bTransitionInProgress
		|| (ControlMode == ETerritoryControlMode::AggregateOnly && !bApplyingDerivedOwnership))
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		UTerritoryControlSubsystem* Control =
			World->GetSubsystem<UTerritoryControlSubsystem>();
		if (!Control)
		{
			UE_LOG(LogTerritory, Error,
				TEXT("SetOwningFaction rejected for %s: TerritoryControlSubsystem is unavailable"),
				*GetNameSafe(this));
			return;
		}

		FTerritoryMutationRequest Request;
		Request.Territory = this;
		Request.NewOwner = NewFaction;
		Request.DesiredState = NewFaction.IsValid()
			? ETerritoryState::Claimed : ETerritoryState::Unclaimed;
		const FTerritoryMutationResponse Response =
			Control->ApplyTerritoryMutation(Request);
		if (Response.Result != ETerritoryMutationResult::Success
			&& Response.Result != ETerritoryMutationResult::Rejected_StateUnchanged)
		{
			UE_LOG(LogTerritory, Warning,
				TEXT("SetOwningFaction rejected for %s: %s (result=%d)"),
				*GetNameSafe(this), *Response.Explanation.ToString(),
				static_cast<int32>(Response.Result));
		}
		return;
	}

	// Detached objects are used by focused native policy tests and have no gameplay
	// subsystem to notify. A placed/runtime actor always has a world and therefore
	// must use the validated transaction above.
	SetOwningFactionWithContext(NewFaction, FTerritoryTransitionContext());
}

void ATerritoryVolume::SetOwningFactionWithContext(const FGameplayTag& NewFaction,
	const FTerritoryTransitionContext& TransitionContext)
{
	// P0-04: Thin wrapper — delegate to CommitOwnershipData for single authoritative path
	if (!HasAuthority() || bTransitionInProgress
		|| (ControlMode == ETerritoryControlMode::AggregateOnly && !bApplyingDerivedOwnership)) return;
	if (IsLocked() && !bBypassTransitionConditions) return;

	FGameplayTag OldOwner = OwnershipData.OwningFaction;
	if (OldOwner == NewFaction) return;

	const ETerritoryState NewState = NewFaction.IsValid() ? ETerritoryState::Claimed : ETerritoryState::Unclaimed;

	// Build candidate and commit atomically
	FTerritoryOwnershipData Candidate = OwnershipData;
	Candidate.OwningFaction = NewFaction;
	Candidate.State = NewState;
	Candidate.ContestingFaction = FGameplayTag();
	Candidate.ControlProgress = NewFaction.IsValid() ? 1.f : 0.f;
	Candidate.DesiredGuardCount = NewFaction.IsValid()
		? GetPostCaptureGuardCountForOwner(TransitionContext, NewFaction)
		: 0;
	if (OwnershipData.Availability == ETerritoryAvailability::Unlocked)
	{
		Candidate.LockReason = FText();
	}

	CommitOwnershipData(Candidate, TransitionContext);
}

void ATerritoryVolume::SetDerivedOwningFaction(const FGameplayTag& NewFaction)
{
	SetDerivedOwningFaction(NewFaction, FTerritoryTransitionContext());
}

void ATerritoryVolume::SetDerivedOwningFaction(const FGameplayTag& NewFaction,
	const FTerritoryTransitionContext& TransitionContext)
{
	SetDerivedControl(NewFaction,
		NewFaction.IsValid() ? ETerritoryState::Claimed : ETerritoryState::Unclaimed,
		TransitionContext);
}

bool ATerritoryVolume::SetDerivedControl(const FGameplayTag& SecuredOwner,
	ETerritoryState DerivedState, const FTerritoryTransitionContext& TransitionContext)
{
	if (!HasAuthority() || ControlMode != ETerritoryControlMode::AggregateOnly
		|| bTransitionInProgress)
	{
		return false;
	}

	if (DerivedState == ETerritoryState::Locked)
	{
		DerivedState = SecuredOwner.IsValid()
			? ETerritoryState::Claimed : ETerritoryState::Unclaimed;
	}
	if (DerivedState == ETerritoryState::Claimed && !SecuredOwner.IsValid())
	{
		DerivedState = ETerritoryState::Unclaimed;
	}

	FTerritoryOwnershipData Candidate = OwnershipData;
	Candidate.OwningFaction = DerivedState == ETerritoryState::Claimed
		? SecuredOwner : FGameplayTag();
	Candidate.State = DerivedState;
	Candidate.ContestingFaction = FGameplayTag();
	Candidate.ControlProgress = DerivedState == ETerritoryState::Claimed ? 1.f : 0.f;
	Candidate.DesiredGuardCount = 0;
	Candidate.DefenderCount = 0;

	const bool bWasApplyingDerivedOwnership = bApplyingDerivedOwnership;
	const bool bWasBypassing = bBypassTransitionConditions;
	bApplyingDerivedOwnership = true;
	bBypassTransitionConditions = true;
	const bool bCommitted = CommitOwnershipData(Candidate, TransitionContext);
	bBypassTransitionConditions = bWasBypassing;
	bApplyingDerivedOwnership = bWasApplyingDerivedOwnership;
	return bCommitted;
}

void ATerritoryVolume::ForceSetOwningFaction(const FGameplayTag& NewFaction)
{
	ForceSetOwningFactionWithContext(NewFaction, FTerritoryTransitionContext());
}

void ATerritoryVolume::ForceSetOwningFactionWithContext(const FGameplayTag& NewFaction,
	const FTerritoryTransitionContext& TransitionContext)
{
	if (!HasAuthority() || ControlMode == ETerritoryControlMode::AggregateOnly) return;
	const bool bWasBypassing = bBypassTransitionConditions;
	const bool bWasApplyingDerivedOwnership = bApplyingDerivedOwnership;
	bBypassTransitionConditions = true;
	bApplyingDerivedOwnership = true;
	SetOwningFactionWithContext(NewFaction, TransitionContext);
	bBypassTransitionConditions = bWasBypassing;
	bApplyingDerivedOwnership = bWasApplyingDerivedOwnership;
}

FGameplayTag ATerritoryVolume::ResolveCaptureInstigatorFaction(
	const FTerritoryTransitionContext& TransitionContext,
	const FGameplayTag& NewOwner) const
{
	if (AActor* CapturingActor = TransitionContext.Instigator.Get())
	{
		const FGameplayTag InstigatorFaction =
			UTerritoryBlueprintLibrary::GetActorPrimaryFaction(this, CapturingActor);
		if (InstigatorFaction.IsValid()) return InstigatorFaction;
	}
	// No resolvable actor faction: an AI capture, a scripted handover, or an editor-time
	// commit. The requesting faction is the next best statement of intent; the new owner
	// is the last resort so the field is never left half-filled.
	return TransitionContext.RequestingFaction.IsValid()
		? TransitionContext.RequestingFaction : NewOwner;
}

bool ATerritoryVolume::CommitOwnershipData(const FTerritoryOwnershipData& NewData,
	const FTerritoryTransitionContext& TransitionContext, bool bBypassConditionsForCommit)
{
	return CommitOwnershipDataValidated(NewData, TransitionContext, bBypassConditionsForCommit, [] { return true; });
}

bool ATerritoryVolume::CommitOwnershipDataValidated(const FTerritoryOwnershipData& NewData,
	const FTerritoryTransitionContext& TransitionContext, bool bBypassConditionsForCommit,
	TFunctionRef<bool()> FinalAdmission)
{
	if (!HasAuthority()) return false;
	if (NewData.State == ETerritoryState::Locked)
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[CommitOwnership] %s rejected legacy Locked control state; use LockTerritoryWithContext"),
			*GetTerritoryTag().ToString());
		return false;
	}
	const bool bPoliticalControlChanged = OwnershipData.OwningFaction != NewData.OwningFaction
		|| OwnershipData.State != NewData.State
		|| OwnershipData.ContestingFaction != NewData.ContestingFaction
		|| !FMath::IsNearlyEqual(OwnershipData.ControlProgress, NewData.ControlProgress);
	if (ControlMode == ETerritoryControlMode::AggregateOnly
		&& bPoliticalControlChanged && !bApplyingDerivedOwnership)
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[CommitOwnership] %s rejected direct aggregate control mutation; parent control is reduced from authored children"),
			*GetTerritoryTag().ToString());
		return false;
	}

	// Prevent reentrant commits during the synchronous event bundle.
	// A delegate listener that calls back into CommitOwnershipData mid-broadcast
	// would overwrite OwnershipData while the outer call is still firing events.
	if (IsGameplayMutationInProgress()) return false;
	// Conditions are callbacks too. The final ownership candidate must not be
	// validated across a second commit that the outer call would then overwrite.
	TGuardValue<bool> ValidationGuard(bValidatingOwnershipData, true);
	const uint64 CommitLoadGeneration = GarrisonLoadGeneration;
	const auto IsCommitCurrent = [this, CommitLoadGeneration]()
	{
		return IsGameplayCallbackStateCurrent(CommitLoadGeneration);
	};

	const FGameplayTag OldOwner = OwnershipData.OwningFaction;
	const ETerritoryState OldState = OwnershipData.State;
	const ETerritoryAvailability OldAvailability = OwnershipData.Availability;
	const FGameplayTag NewOwner = NewData.OwningFaction;
	const ETerritoryState NewState = NewData.State;
	const ETerritoryAvailability NewAvailability = NewData.Availability;
	const bool bCapturedByDifferentOwner =
		OldState == ETerritoryState::Claimed
		&& NewState == ETerritoryState::Claimed
		&& NewOwner.IsValid() && OldOwner != NewOwner;

	if ((OldState != NewState || bCapturedByDifferentOwner)
		&& !bBypassTransitionConditions && !bBypassConditionsForCommit)
	{
		FText ConditionFailure;
		const bool bConditionsPass = CheckStateExitConditions(OldState,
			ConditionFailure, TransitionContext, &OldOwner)
			&& CheckStateConditions(NewState, ConditionFailure, TransitionContext, &NewOwner);
		if (!bConditionsPass)
		{
			if (const UTerritoryDeveloperSettings* Settings =
				GetDefault<UTerritoryDeveloperSettings>();
				Settings && Settings->ShouldDebugStateTransitions())
			{
				UE_LOG(LogTerritory, Log, TEXT("[StateChange] %s: %d -> %d blocked - %s"),
					*GetTerritoryTag().ToString(), static_cast<int32>(OldState),
					static_cast<int32>(NewState), *ConditionFailure.ToString());
			}
			return false;
		}
	}

	// Conditions can restore a campaign too. Never write the old candidate over that load.
	if (!IsCommitCurrent()) return false;
	// All Narrative conditions have returned. Recheck physical/policy admission at
	// the write boundary, while the existing ownership transaction lock is held.
	if (!FinalAdmission() || !IsCommitCurrent()) return false;

	// P2-N01: Compare all ownership data fields, not just owner/state/contest/progress
	if (OldOwner == NewOwner && OldState == NewState
		&& OldAvailability == NewAvailability
		&& OwnershipData.ContestingFaction == NewData.ContestingFaction
		&& FMath::IsNearlyEqual(OwnershipData.ControlProgress, NewData.ControlProgress)
		&& OwnershipData.DesiredGuardCount == NewData.DesiredGuardCount
		&& OwnershipData.PeriodicIncome == NewData.PeriodicIncome
		&& OwnershipData.GuardCost == NewData.GuardCost
		&& OwnershipData.GuardRecruitmentCost == NewData.GuardRecruitmentCost
		&& OwnershipData.MaxConcurrentAttackers == NewData.MaxConcurrentAttackers
		&& OwnershipData.DefenderCount == NewData.DefenderCount
		&& OwnershipData.LockReason.EqualTo(NewData.LockReason))
	{
		return false;
	}

	TGuardValue<bool> TransitionGuard(bTransitionInProgress, true);
	TGuardValue<FTerritoryTransitionContext> ContextGuard(ActiveTransitionContext, TransitionContext);

	// Declared AFTER the guards above, deliberately. Destruction runs in reverse declaration order,
	// so this scope closes FIRST - while ActiveTransitionContext still holds this child's context.
	// The deferred ancestor commits drained on close read that context off the child, so declaring
	// this before the guards would drain with a default context and any cutscene authored on
	// OnCityLost would find no audience. RAII rather than paired calls because this function has
	// several early returns below, and every one of them has to close the frame.
	ATerritoryWorldState::FTransitionFrameScope TransitionFrameScope(
		ATerritoryWorldState::FindTerritoryWorldState(this));

	// Cache previous values for RepNotify diff
	PreviousOwningFaction = OldOwner;
	PreviousState = OldState;
	PreviousAvailability = OldAvailability;

	// ─── Atomic struct write ───
	FTerritoryOwnershipData CommittedData = NewData;
	// History belongs to this authority, not the caller's proposed read model.
	// Conditions/failed commits cannot invent a tenure; Native save loading restores
	// this field directly with the rest of OwnershipData.
	CommittedData.FormerOwningFactions = OwnershipData.FormerOwningFactions;
	if (OldOwner.IsValid() && OldOwner != NewOwner)
	{
		CommittedData.FormerOwningFactions.AddTag(OldOwner);
	}
	// Capture provenance is authority-owned history too, derived here for the same reason:
	// a caller's proposed read model must not be able to invent who took this Place.
	if (bApplyingDerivedOwnership)
	{
		// Aggregate City/District control is reduced from authored children, not captured.
		CommittedData.CapturedBy = OwnershipData.CapturedBy;
		CommittedData.CapturedFor = OwnershipData.CapturedFor;
	}
	else if (!NewOwner.IsValid())
	{
		// Nobody owns it, so there is nothing to attribute.
		CommittedData.CapturedBy = FGameplayTag();
		CommittedData.CapturedFor = FGameplayTag();
	}
	else if (OldOwner != NewOwner)
	{
		CommittedData.CapturedBy = ResolveCaptureInstigatorFaction(TransitionContext, NewOwner);
		CommittedData.CapturedFor = NewOwner;
	}
	else
	{
		// Same owner: this is a progress/state update, not a new capture. Preserve the
		// original tenure so "who won this for whom" survives garrison changes and
		// contested-to-claimed transitions.
		CommittedData.CapturedBy = OwnershipData.CapturedBy;
		CommittedData.CapturedFor = OwnershipData.CapturedFor;
	}
	if (!IsCommitCurrent()) return false;
	OwnershipData = MoveTemp(CommittedData);
	// Keep the replicated World Partition read model current before state events
	// evaluate cross-territory conflict protection.
	PublishCaptureSummary();
	if (!IsCommitCurrent()) return false;

	const UTerritoryDeveloperSettings* Settings = GetDefault<UTerritoryDeveloperSettings>();
	if (Settings && Settings->ShouldDebugOwnership())
	{
		UE_LOG(LogTerritory, Log, TEXT("[CommitOwnership] %s: owner %s→%s, state %d→%d, progress %.2f"),
			*GetTerritoryTag().ToString(),
			*OldOwner.ToString(), *NewOwner.ToString(),
			static_cast<int32>(OldState), static_cast<int32>(NewState),
			NewData.ControlProgress);
	}

	// Apply the post-owned reserve policy before spawning the new owner's guards.
	// Doing this from OnOwnershipChanged would erase guards registered during SpawnGuards.
	if (OldOwner != NewOwner)
	{
		const EOwnershipTransitionReason Reason = NewOwner.IsValid()
			? EOwnershipTransitionReason::OwnerChanged
			: EOwnershipTransitionReason::RevertedToUnclaimed;
		for (ATerritoryGuardSpawnPoint* SpawnPoint : GetGuardSpawnPoints())
		{
			if (SpawnPoint) SpawnPoint->HandleOwnershipTransition(Reason);
			if (!IsCommitCurrent()) return false;
		}
	}

	// ─── Guard lifecycle (BEFORE BP virtuals so BP sees final guard state) ───
	// This switch owns owner-change and claim/contest garrison churn only. There is
	// no Locked case by design: a Locked control state cannot reach here (rejected by
	// CommitOwnershipData above), and lock/unlock garrison changes are applied by
	// ReconcileAvailabilityDependentSystems() below, before transition events.
	// See TerritoryGuardLifecyclePolicy.h.
	switch (TerritoryGuardLifecyclePolicy::DetermineAction(
		OldOwner, NewOwner, OldState, NewState))
	{
	case ETerritoryGuardLifecycleAction::ReplaceForNewOwner:
		RetireGuards(EGuardRemovalReason::OwnerChanged);
		if (!IsCommitCurrent()) return false;
		if (NewOwner.IsValid() && ResolveGuardDefinition(NewOwner)
			&& NewData.DesiredGuardCount > 0)
		{
			SpawnGuards();
		}
		break;
	case ETerritoryGuardLifecycleAction::Preserve:
	default:
		break;
	}

	if (!IsCommitCurrent()) return false;
	if (OldAvailability != NewAvailability)
	{
		ReconcileAvailabilityDependentSystems();
	}
	if (!IsCommitCurrent()) return false;
	if (OldOwner != NewOwner)
	{
		if (UTerritoryControlSubsystem* Control = GetWorld()
			? GetWorld()->GetSubsystem<UTerritoryControlSubsystem>() : nullptr)
		{
			Control->ClearCaptureTrackingOnly(this);
		}
		ReconcileOwnershipDependentSystems(OldOwner, NewOwner);
	}
	if (!IsCommitCurrent()) return false;
	RefreshGarrisonSnapshot();
	if (!IsCommitCurrent()) return false;
	PublishCaptureSummary();
	if (!IsCommitCurrent()) return false;

	// ─── ONE ordered event bundle, observing reconciled dependencies ───
	if (OldState != NewState)
	{
		FireStateEvents(OldState, false, TransitionContext, &OldOwner);
		if (!IsCommitCurrent()) return false;
		FireStateEvents(NewState, true, TransitionContext, &NewOwner);
		if (!IsCommitCurrent()) return false;
	}
	else if (bCapturedByDifferentOwner)
	{
		// A story handover and some trusted capture events can atomically replace
		// Faction A with Faction B without first writing Contested. Politically the
		// enum remains Claimed, but the old ownership tenure ended and a new one
		// started. Run both Claimed lifecycle sides exactly once so
		// designers can author On Lost and On Captured behavior in the same row.
		// Same-owner resets are excluded by the owner comparison above.
		FireStateEvents(ETerritoryState::Claimed, false, TransitionContext, &OldOwner);
		if (!IsCommitCurrent()) return false;
		FireStateEvents(ETerritoryState::Claimed, true, TransitionContext, &NewOwner);
		if (!IsCommitCurrent()) return false;
	}
	if (OldAvailability != NewAvailability)
	{
		// Locked state config remains the authoring home for lock/unlock events,
		// but lock availability no longer replaces political control state.
		FireStateEvents(ETerritoryState::Locked,
			NewAvailability == ETerritoryAvailability::Locked, TransitionContext);
		if (!IsCommitCurrent()) return false;
	}

	if (OldOwner != NewOwner)
	{
		OnOwnershipChanged(OldOwner, NewOwner);
		if (!IsCommitCurrent()) return false;
		OnTerritoryOwnershipChanged.Broadcast(this, OldOwner, NewOwner);
		if (!IsCommitCurrent()) return false;
	}

	if (OldState != NewState)
	{
		OnStateChanged(OldState, NewState);
		if (!IsCommitCurrent()) return false;
		OnTerritoryStateChangedDelegate.Broadcast(this, NewState);
		if (!IsCommitCurrent()) return false;
	}
	if (OldAvailability != NewAvailability)
	{
		OnTerritoryAvailabilityChanged.Broadcast(this, NewAvailability);
		if (!IsCommitCurrent()) return false;
	}

	RefreshGarrisonSnapshot();
	if (!IsCommitCurrent()) return false;
	ForceNetUpdate();
	return true;
}

void ATerritoryVolume::ForceSetTerritoryState(ETerritoryState NewState)
{
	if (!HasAuthority()) return;
	if (NewState == ETerritoryState::Locked)
	{
		const bool bWasBypassingLock = bBypassTransitionConditions;
		bBypassTransitionConditions = true;
		LockTerritoryWithContext(FText(), FTerritoryTransitionContext());
		bBypassTransitionConditions = bWasBypassingLock;
		return;
	}
	if (ControlMode == ETerritoryControlMode::AggregateOnly && !bApplyingDerivedOwnership)
	{
		return;
	}

	FTerritoryOwnershipData Candidate = OwnershipData;
	Candidate.State = NewState;
	Candidate.ContestingFaction = NewState == ETerritoryState::Contested
		? Candidate.ContestingFaction : FGameplayTag();
	if (NewState == ETerritoryState::Unclaimed)
	{
		Candidate.OwningFaction = FGameplayTag();
		Candidate.ControlProgress = 0.f;
		Candidate.DesiredGuardCount = 0;
	}
	else if (NewState == ETerritoryState::Claimed)
	{
		// A claimed state without an owner is contradictory. Trusted callers must
		// set the owner atomically through ForceCapture/ApplyTerritoryMutation.
		if (!Candidate.OwningFaction.IsValid())
		{
			UE_LOG(LogTerritory, Warning,
				TEXT("[ForceState] %s rejected Claimed without an owning faction"),
				*GetTerritoryTag().ToString());
			return;
		}
		Candidate.ControlProgress = 1.f;
	}
	if (OwnershipData.Availability == ETerritoryAvailability::Unlocked)
	{
		Candidate.LockReason = FText();
	}

	const bool bWasBypassing = bBypassTransitionConditions;
	bBypassTransitionConditions = true;
	CommitOwnershipData(Candidate, FTerritoryTransitionContext());
	bBypassTransitionConditions = bWasBypassing;
}

bool ATerritoryVolume::CheckStateConditions(ETerritoryState State, FText& OutFailureReason, const FTerritoryTransitionContext& TransitionContext, const FGameplayTag* RuleOwner) const
{
	const uint64 EvaluationLoadGeneration = GarrisonLoadGeneration;
	const int32 EvaluationKey = static_cast<int32>(State) * 2;
	if (EvaluatingStateConditionKeys.Contains(EvaluationKey))
	{
		OutFailureReason = NSLOCTEXT("TerritoryVolume", "RecursiveEntryCondition",
			"An entry condition recursively requested the same state evaluation.");
		return false;
	}
	EvaluatingStateConditionKeys.Add(EvaluationKey);
	ON_SCOPE_EXIT { EvaluatingStateConditionKeys.Remove(EvaluationKey); };
	if (IsPrimaryRuntimeRuleSuspendedWithContext(
		ETerritoryQuestOverrideEffect::StateRules,
		TransitionContext.TalesComponent, &OutFailureReason))
	{
		// Quest-owned transitions deliberately bypass the primary state rule. The
		// mutation itself still runs through the authoritative ownership reducer.
		OutFailureReason = FText::GetEmpty();
		return true;
	}
	const FTerritoryStateGameplayRules* Config = GetStateGameplayRules(State,
		RuleOwner ? *RuleOwner : ((State == ETerritoryState::Claimed && TransitionContext.RequestingFaction.IsValid()) ? TransitionContext.RequestingFaction : GetOwningFaction()));
	if (!Config || Config->EntryConditions.IsEmpty())
	{
		OutFailureReason = FText::GetEmpty();
		return true;
	}

	// Use explicit transition context
	APlayerController* ContextPC = TransitionContext.PlayerController;
	APawn* ContextPawn = TransitionContext.TargetPawn;
	// P2-N02: No fallback to GetFirstPlayerController. If TransitionContext is empty,
	// conditions requiring a pawn/controller will evaluate against null and fail.
	// Callers must provide explicit TransitionContext for player-dependent conditions.

	const TArray<TObjectPtr<UNarrativeCondition>> Conditions = Config->EntryConditions;
	for (const TObjectPtr<UNarrativeCondition>& Cond : Conditions)
	{
		if (!Cond) continue;
		// P0-02: Pass TalesComponent from transition context for full Narrative condition evaluation
		const bool bPasses = TerritoryTales::DoesConditionPass(Cond, ContextPawn, ContextPC,
			TransitionContext.TalesComponent);
		if (!IsGameplayCallbackStateCurrent(EvaluationLoadGeneration))
		{
			OutFailureReason = NSLOCTEXT("TerritoryVolume", "InvalidatedStateCondition",
				"The Territory was restored or destroyed while evaluating a state condition.");
			return false;
		}
		if (!bPasses)
		{
			OutFailureReason = FText::FromString(FString::Printf(TEXT("Condition '%s' not met."),
				*Cond->GetGraphDisplayText()));
			return false;
		}
	}

	OutFailureReason = FText::GetEmpty();
	return true;
}

bool ATerritoryVolume::CheckStateExitConditions(ETerritoryState State, FText& OutFailureReason,
	const FTerritoryTransitionContext& TransitionContext, const FGameplayTag* RuleOwner) const
{
	const uint64 EvaluationLoadGeneration = GarrisonLoadGeneration;
	const int32 EvaluationKey = static_cast<int32>(State) * 2 + 1;
	if (EvaluatingStateConditionKeys.Contains(EvaluationKey))
	{
		OutFailureReason = NSLOCTEXT("TerritoryVolume", "RecursiveExitCondition",
			"An exit condition recursively requested the same state evaluation.");
		return false;
	}
	EvaluatingStateConditionKeys.Add(EvaluationKey);
	ON_SCOPE_EXIT { EvaluatingStateConditionKeys.Remove(EvaluationKey); };
	if (IsPrimaryRuntimeRuleSuspendedWithContext(
		ETerritoryQuestOverrideEffect::StateRules,
		TransitionContext.TalesComponent, &OutFailureReason))
	{
		OutFailureReason = FText::GetEmpty();
		return true;
	}
	const FTerritoryStateGameplayRules* Config = GetStateGameplayRules(State,
		RuleOwner ? *RuleOwner : GetOwningFaction());
	if (!Config || Config->ExitConditions.IsEmpty())
	{
		OutFailureReason = FText::GetEmpty();
		return true;
	}

	const TArray<TObjectPtr<UNarrativeCondition>> Conditions = Config->ExitConditions;
	for (const TObjectPtr<UNarrativeCondition>& Cond : Conditions)
	{
		if (!Cond) continue;
		const bool bPasses = TerritoryTales::DoesConditionPass(Cond, TransitionContext.TargetPawn,
			TransitionContext.PlayerController, TransitionContext.TalesComponent);
		if (!IsGameplayCallbackStateCurrent(EvaluationLoadGeneration))
		{
			OutFailureReason = NSLOCTEXT("TerritoryVolume", "InvalidatedStateCondition",
				"The Territory was restored or destroyed while evaluating a state condition.");
			return false;
		}
		if (!bPasses)
		{
			OutFailureReason = FText::FromString(FString::Printf(
				TEXT("Exit condition '%s' not met."), *Cond->GetGraphDisplayText()));
			return false;
		}
	}

	OutFailureReason = FText::GetEmpty();
	return true;
}

bool ATerritoryVolume::CheckStateTransitionConditions(ETerritoryState OldState,
	ETerritoryState NewState, FText& OutFailureReason,
	const FTerritoryTransitionContext& TransitionContext) const
{
	if (OldState == NewState)
	{
		OutFailureReason = FText::GetEmpty();
		return true;
	}
	return CheckStateExitConditions(OldState, OutFailureReason, TransitionContext)
		&& CheckStateConditions(NewState, OutFailureReason, TransitionContext);
}

void ATerritoryVolume::FireStateEvents(ETerritoryState State, bool bEntering, const FTerritoryTransitionContext& TransitionContext, const FGameplayTag* RuleOwner)
{
	if (!HasAuthority()) return;
	const uint64 EventLoadGeneration = GarrisonLoadGeneration;
	if (IsPrimaryRuntimeRuleSuspendedWithContext(
		ETerritoryQuestOverrideEffect::StateRules,
		TransitionContext.TalesComponent))
	{
		// Do not queue these events for replay. When the Quest ends, future primary
		// transitions continue from the live state produced by the Quest.
		return;
	}
	const FTerritoryStateGameplayRules* Config = GetStateGameplayRules(State,
		RuleOwner ? *RuleOwner : GetOwningFaction());
	if (!Config) return;

	const TArray<TObjectPtr<UNarrativeEvent>> Events = bEntering ? Config->EntryEvents : Config->ExitEvents;
	if (Events.IsEmpty()) return;

	// Use explicit transition context
	APlayerController* ContextPC = TransitionContext.PlayerController;
	APawn* ContextPawn = TransitionContext.TargetPawn;
	// P2-N02: No fallback to GetFirstPlayerController. If TransitionContext is empty,
	// conditions requiring a pawn/controller will evaluate against null and fail.
	// Callers must provide explicit TransitionContext for player-dependent conditions.

	// State-config arrays contain one-shot Narrative events. Narrative's own quest and
	// dialogue Start/End paths both call ExecuteEvent; base OnDeactivate is empty.
	// Execute both arrays the same way so Exit Events cannot silently do nothing.
	for (const TObjectPtr<UNarrativeEvent>& Event : Events)
	{
		if (!Event) continue;
		FString FailedCondition;
		const bool bConditionsPass = TerritoryTales::DoEventConditionsPass(Event, ContextPawn, ContextPC,
			TransitionContext.TalesComponent, &FailedCondition);
		if (!IsGameplayCallbackStateCurrent(EventLoadGeneration)) return;
		if (!bConditionsPass)
		{
			const UTerritoryDeveloperSettings* Settings =
				GetDefault<UTerritoryDeveloperSettings>();
			if (Settings && Settings->ShouldDebugTales()
				&& Settings->IsDebugLevelEnabled(6))
			{
				UE_LOG(LogTerritory, Log,
					TEXT("[StateEvent] %s skipped on %s because condition '%s' failed"),
					*Event->GetGraphDisplayText(), *TerritoryTag.ToString(), *FailedCondition);
			}
			continue;
		}
		TerritoryTales::FScopedPrevalidatedEvent Prevalidated(Event);
		// The context is passed through in full. The 2.5 adaptation that routed these calls
		// through TerritoryTales::ExecuteEvent kept only the pawn, which silently starved every
		// event that resolves its faction from the controller (ControllerPawnFaction) or that
		// needs the Tales component for party policy and task-context recovery. Conditions above
		// already ran against all three, so dropping them at dispatch time was never intended.
		TerritoryTales::ExecuteEvent(Event, ContextPawn, ContextPC,
			TransitionContext.TalesComponent);
		if (!IsGameplayCallbackStateCurrent(EventLoadGeneration)) return;
	}
}

// ─── Lock System ───

bool ATerritoryVolume::IsLocked() const
{
	// The state check keeps detached legacy test objects readable until they pass
	// through BeginPlay's save/config migration.
	return OwnershipData.Availability == ETerritoryAvailability::Locked
		|| OwnershipData.State == ETerritoryState::Locked;
}

bool ATerritoryVolume::CanUnlock() const
{
	return CanUnlockWithContext(FTerritoryTransitionContext());
}

bool ATerritoryVolume::CanUnlockWithContext(const FTerritoryTransitionContext& TransitionContext) const
{
	if (!IsLocked()) return true;

	FText FailureReason;
	return CheckStateExitConditions(ETerritoryState::Locked, FailureReason, TransitionContext);
}

void ATerritoryVolume::LockTerritory(const FText& Reason)
{
	LockTerritoryWithContext(Reason, FTerritoryTransitionContext());
}

bool ATerritoryVolume::LockTerritoryWithContext(
	const FText& Reason,
	const FTerritoryTransitionContext& TransitionContext)
{
	if (!HasAuthority()) return false;
	if (!bBypassTransitionConditions)
	{
		FText FailureReason;
		if (!CheckStateConditions(ETerritoryState::Locked, FailureReason, TransitionContext))
		{
			const UTerritoryDeveloperSettings* Settings =
				GetDefault<UTerritoryDeveloperSettings>();
			if (Settings && Settings->ShouldDebugAvailability())
			{
				UE_LOG(LogTerritory, Log, TEXT("[Lock] %s was not locked: %s"),
					*GetTerritoryTag().ToString(), *FailureReason.ToString());
			}
			return false;
		}
	}

	FTerritoryOwnershipData Candidate = OwnershipData;
	Candidate.Availability = ETerritoryAvailability::Locked;
	if (ControlMode == ETerritoryControlMode::Independent
		&& (Candidate.State == ETerritoryState::Locked
			|| Candidate.State == ETerritoryState::Contested))
	{
		Candidate.State = Candidate.OwningFaction.IsValid()
			? ETerritoryState::Claimed : ETerritoryState::Unclaimed;
		Candidate.ControlProgress = Candidate.OwningFaction.IsValid() ? 1.f : 0.f;
	}
	Candidate.ContestingFaction = FGameplayTag();
	Candidate.LockReason = Reason;
	if (!CommitOwnershipData(Candidate, TransitionContext)) return false;

	if (const UTerritoryDeveloperSettings* Settings =
		GetDefault<UTerritoryDeveloperSettings>();
		Settings && Settings->ShouldDebugAvailability())
	{
		UE_LOG(LogTerritory, Log, TEXT("[Lock] %s locked: %s"),
			*GetTerritoryTag().ToString(), *Reason.ToString());
	}
	return true;
}

bool ATerritoryVolume::TryUnlock(bool bForce)
{
	return TryUnlockWithContext(FTerritoryTransitionContext(), bForce);
}

bool ATerritoryVolume::TryUnlockWithContext(
	const FTerritoryTransitionContext& TransitionContext,
	bool bForce)
{
	if (!HasAuthority()) return false;
	if (!IsLocked()) return true;

	if (!bForce)
	{
		FText FailureReason;
		if (!CheckStateExitConditions(ETerritoryState::Locked, FailureReason, TransitionContext))
		{
			const UTerritoryDeveloperSettings* Settings =
				GetDefault<UTerritoryDeveloperSettings>();
			if (Settings && Settings->ShouldDebugAvailability())
			{
				UE_LOG(LogTerritory, Log, TEXT("[Lock] %s remains locked: %s"),
					*GetTerritoryTag().ToString(), *FailureReason.ToString());
			}
			return false;
		}
	}

	FTerritoryOwnershipData Candidate = OwnershipData;
	Candidate.Availability = ETerritoryAvailability::Unlocked;
	if (Candidate.State == ETerritoryState::Locked)
	{
		Candidate.State = Candidate.OwningFaction.IsValid()
			? ETerritoryState::Claimed : ETerritoryState::Unclaimed;
	}
	Candidate.ContestingFaction = FGameplayTag();
	Candidate.LockReason = FText();
	const bool bWasBypassing = bBypassTransitionConditions;
	bBypassTransitionConditions = bWasBypassing || bForce;
	const bool bCommitted = CommitOwnershipData(Candidate, TransitionContext);
	bBypassTransitionConditions = bWasBypassing;
	if (!bCommitted) return false;

	if (const UTerritoryDeveloperSettings* Settings =
		GetDefault<UTerritoryDeveloperSettings>();
		Settings && Settings->ShouldDebugAvailability())
	{
		UE_LOG(LogTerritory, Log, TEXT("[Lock] %s unlocked"),
			*GetTerritoryTag().ToString());
	}
	return true;
}

void ATerritoryVolume::RegisterDefender(AActor* Defender)
{
	if (!Defender || !HasAuthority() || ControlMode == ETerritoryControlMode::AggregateOnly) return;

	if (!FTerritoryNarrativeProAdapter::ResolveAbilitySystem(Defender))
	{
		UE_LOG(LogTerritory, Warning, TEXT("RegisterDefender: %s has no AbilitySystemComponent — death will not be detected, defender may become immortal in %s"),
			*GetNameSafe(Defender), *GetTerritoryTag().ToString());
	}

	RegisteredDefenders.AddUnique(Defender);
	OwnershipData.DefenderCount = RegisteredDefenders.Num();
	if (!BindDefenderDeath(Defender))
	{
		ScheduleDefenderDeathBindingRetry(Defender);
	}
}

void ATerritoryVolume::UnregisterDefender(AActor* Defender)
{
	if (!Defender || !HasAuthority()) return;

	UnbindDefenderDeath(Defender);
	PendingDefenderDeathBindAttempts.Remove(Defender);
	RegisteredDefenders.Remove(Defender);
	CleanupInvalidDefenders();
	OwnershipData.DefenderCount = RegisteredDefenders.Num();
}

TArray<AActor*> ATerritoryVolume::GetRegisteredDefenders() const
{
	TArray<AActor*> Result;
	for (const TWeakObjectPtr<AActor>& Ptr : RegisteredDefenders)
	{
		if (Ptr.IsValid())
		{
			Result.Add(Ptr.Get());
		}
	}
	return Result;
}

void ATerritoryVolume::OnOwnershipChanged_Implementation(FGameplayTag OldOwner, FGameplayTag NewOwner)
{
	// Guard lifecycle invariants are handled in SetOwningFaction (non-virtual).
	// This virtual exists for BP subclasses to add behavior — calling Super is optional.
}

void ATerritoryVolume::OnStateChanged_Implementation(ETerritoryState OldState, ETerritoryState NewState)
{
	// Guard lifecycle invariants are handled in SetTerritoryState (non-virtual).
	// This virtual exists for BP subclasses to add behavior — calling Super is optional.
}

void ATerritoryVolume::OnAllGuardsDefeated_Implementation()
{
	if (const UTerritoryDeveloperSettings* Settings =
		GetDefault<UTerritoryDeveloperSettings>();
		Settings && Settings->ShouldDebugGuardDeaths())
	{
		UE_LOG(LogTerritory, Log, TEXT("[GuardDeath] All guards defeated in %s — territory is now undefended"),
			*GetTerritoryTag().ToString());
	}

	if (HasAuthority())
	{
		// Defence reaching zero makes the territory vulnerable; ownership remains
		// authoritative until physical attackers complete the existing capture flow.
		OwnershipData.DefenderCount = 0;
		ForceNetUpdate();
	}
}

void ATerritoryVolume::RecordGuardKilledEvidence(AActor* KilledActor, AActor* Killer)
{
	UWorld* World = GetWorld();
	if (!World || !KilledActor) return;

	UTerritoryEvidenceLedgerSubsystem* Ledger =
		World->GetSubsystem<UTerritoryEvidenceLedgerSubsystem>();
	if (!Ledger) return;

	// An authored person is one subject however many times they spawn, so a named defender is
	// stamped with their subject id. A guard nobody named falls back to the durable actor GUID; a
	// defender with neither (a transient summon rather than a saved guard) has no identity a reload
	// could restore, so the fact would become unattributable later and is deliberately not recorded.
	FGuid DefenderGuid = UTerritorySubjectLibrary::ResolveAuthoredSubjectId(this, KilledActor);
	if (!DefenderGuid.IsValid())
	{
		if (!KilledActor->GetClass()->ImplementsInterface(UNarrativeStableActor::StaticClass())) return;
		DefenderGuid = INarrativeStableActor::Execute_GetActorGUID(KilledActor);
	}
	if (!DefenderGuid.IsValid()) return;

	// Kill credit belongs to the killer's faction when it is resolvable. An environmental or
	// unknown killer leaves it empty, which the ledger accepts because the defender's GUID
	// already makes the row attributable.
	FGameplayTag KillerFaction;
	if (Killer)
	{
		const FGameplayTagContainer KillerFactions =
			UTerritoryBlueprintLibrary::GetActorFactions(this, Killer);
		KillerFaction = KillerFactions.IsEmpty() ? FGameplayTag() : KillerFactions.First();
	}

	const double GameTimeSeconds = UTerritoryEvidenceLedgerSubsystem::ResolveCampaignGameTime(this);

	FTerritoryEvidenceRecord Record;
	Record.EvidenceTag = TerritoryEvidenceTags::GuardKilled.GetTag();
	Record.SubjectId = DefenderGuid;
	Record.InstigatorFaction = KillerFaction;
	Record.SourceTerritory = GetTerritoryTag();
	// A defender instance dies once, so its GUID plus the campaign instant is a replay-safe
	// key: a duplicated death callback de-duplicates, while a different defender - or the
	// same guard dying again later - still records its own fact.
	Record.ContextId = UTerritoryEvidenceLedgerSubsystem::MakeEvidenceContextId(
		FString::Printf(TEXT("GuardKilled|%s|%s|%lld"),
			*DefenderGuid.ToString(EGuidFormats::Digits),
			*KillerFaction.ToString(),
			static_cast<int64>(GameTimeSeconds * 1000.0)));
	Record.Weight = 1;
	Record.GameTimeSeconds = GameTimeSeconds;

	const FTerritoryEvidenceMutationResult Result = Ledger->RecordEvidenceRecord(Record);
	if (!Result.bSuccess && !Result.bAlreadyRecorded)
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[Evidence] Defender death in %s committed but was not recorded: %s"),
			*GetTerritoryTag().ToString(), *Result.FailureReason.ToString());
	}
}

void ATerritoryVolume::OnTerritoryInitialized_Implementation()
{
}

void ATerritoryVolume::OnDefenderDied(AActor* KilledActor,
	UNarrativeAbilitySystemComponent* KilledASC, const bool bIsDead)
{
	if (!HasAuthority() || !bIsDead) return;
	// Early return if nothing useful — actor already GC'd or delegate fired with null.
	if (!KilledActor && !KilledASC) return;
	// Death hooks describe registered Territory defenders. Reject a duplicate or
	// unrelated callback before it can refire story mutations or all-defeated logic.
	if (!KilledActor || !RegisteredDefenders.Contains(KilledActor))
	{
		if (const UTerritoryDeveloperSettings* Settings =
			GetDefault<UTerritoryDeveloperSettings>();
			Settings && Settings->ShouldDebugGuardDeaths()
			&& Settings->IsDebugLevelEnabled(6))
		{
			UE_LOG(LogTerritory, Log,
				TEXT("[GuardDeath] Ignoring unregistered or duplicate defender callback in %s"),
				*GetTerritoryTag().ToString());
		}
		return;
	}

	// Open this death's conclusion cascade. Everything below is arbitrary Blueprint and may kill the
	// next defender synchronously, and that death concludes the fight from inside this frame, so
	// this is the outermost scope for the nested conclusion that follows. The depth is guarded first
	// and the announcement bookkeeping cleared second on purpose: destructors run in reverse, so the
	// clear runs while the depth still holds this frame's value, and "== 1" there means this frame
	// was the outermost one - the frame that owns the cascade. See FloorsAnnouncedInDefeatCascade.
	TGuardValue<int32> CascadeDepth(DefeatCascadeDepth, DefeatCascadeDepth + 1);
	ON_SCOPE_EXIT
	{
		if (DefeatCascadeDepth == 1)
		{
			FloorsAnnouncedInDefeatCascade.Reset();
			bPlaceDefeatAnnouncedInDefeatCascade = false;
		}
	};

	// Narrative Pro 2.4.2 added a Boolean to its BlueprintNativeEvent death path.
	// Reconcile the physical pawn from the ASC before Territory removes its defender
	// registration, so old Blueprint-generated classes cannot remain walking when dead.
	if (ATerritoryGuardCharacter* Guard = Cast<ATerritoryGuardCharacter>(KilledActor))
	{
		Guard->ReconcileNarrativeDeathState(KilledASC, bIsDead);
	}

	UnregisterDefender(KilledActor);

	const UTerritoryDeveloperSettings* Settings = GetDefault<UTerritoryDeveloperSettings>();
	const bool bDebugDeaths = Settings && Settings->ShouldDebugGuardDeaths();

	if (bDebugDeaths)
	{
		UE_LOG(LogTerritory, Log, TEXT("[GuardDeath] %s died in %s (remaining: %d)"),
			KilledActor ? *KilledActor->GetName() : TEXT("null"),
			*GetTerritoryTag().ToString(),
			GetDefenderCount());
	}

	// Remove the dead guard before any replacement attempt so capacity checks are accurate.
	SpawnedGuards.RemoveAll([KilledActor](const TWeakObjectPtr<ATerritoryGuardCharacter>& Ptr)
	{
		return !Ptr.IsValid() || Ptr.Get() == KilledActor;
	});

	// Floors as they stood while this defender was still alive, kept so the fight conclusion
	// below can tell "this floor just lost its last defender" apart from "this floor has
	// never held one". Captured before the refresh at the end of this block overwrites it.
	const TArray<FTerritoryFloorSnapshot> FloorsBeforeLoss = GarrisonSnapshot.Floors;

	// Queue reserve deployment before broadcasting so a manual Blueprint listener can
	// satisfy the same request without racing a synchronous automatic spawn.
	if (ATerritoryGuardCharacter* Guard = Cast<ATerritoryGuardCharacter>(KilledActor))
	{
		TArray<ATerritoryGuardSpawnPoint*> Posts = GetGuardSpawnPoints();
		// The bound post may itself be streamed out. Its living pawn still carries
		// the binding, and its finite reserve must receive this death exactly once.
		if (IsValid(Guard->OwningTerritorySpawnPoint))
		{
			Posts.AddUnique(Guard->OwningTerritorySpawnPoint);
		}
		for (ATerritoryGuardSpawnPoint* SP : Posts)
		{
			if (IsValid(SP))
			{
				SP->UnregisterGuard(Guard);
			}
		}
	}
	RefreshGarrisonSnapshot();

	// Determine the killer from the guard's tracked last damaging instigator.
	// This is populated only after Narrative's ASC reports positive Gameplay
	// Effect damage, so invulnerable/blocked hits cannot become kill credit.
	AActor* Killer = nullptr;
	if (ATerritoryGuardCharacter* Guard = Cast<ATerritoryGuardCharacter>(KilledActor))
	{
		Killer = Guard->LastDamagingInstigator.Get();
	}
	if (Killer)
	{
		if (UTerritoryControlSubsystem* Control =
			GetWorld()->GetSubsystem<UTerritoryControlSubsystem>())
		{
			Control->ForgetStealthObserver(this, KilledActor);
			if (UTerritoryStealthProfile* Profile = GetActiveStealthProfile())
			{
				const bool bKillSeen = Control->IsTargetCurrentlySeen(this, Killer);
				if (bKillSeen && Profile->bSeenDefenderKillExposes)
				{
					Control->ReportStealthEvidence(this, Killer, nullptr,
						ETerritoryStealthEvidence::DefenderKilledSeen, 1.f,
						KilledActor->GetActorLocation(), FVector::ZeroVector, true);
				}
				else if (!bKillSeen
					&& Profile->bUnseenDefenderDeathStartsInvestigation)
				{
					// The damage hook knows a suspect internally, but surviving guards
					// receive only a corpse/search location until perception confirms identity.
					Control->ReportStealthEvidence(this, Killer, nullptr,
						ETerritoryStealthEvidence::Corpse,
						Profile->CorpseSuspicion, KilledActor->GetActorLocation(),
						FVector::ZeroVector, false);
				}
			}
		}
	}
	// AGENTS.md 4.3 step 7: the death above is verified (authority, a registered defender,
	// bIsDead) and the killer comes from Narrative's damage accounting, so the physical
	// consequence is recorded before any Blueprint listener reacts to the broadcast below.
	RecordGuardKilledEvidence(KilledActor, Killer);
	OnGuardKilled.Broadcast(this, KilledActor, Killer, GetDefenderCount());

	// Defender-death story hooks use the same explicit context rules as State Config.
	// The killer pawn is the Narrative target when one exists; no first-player fallback.
	FTerritoryTransitionContext DefenderEventContext;
	DefenderEventContext.Instigator = Killer ? Killer : KilledActor;
	DefenderEventContext.TargetPawn = Cast<APawn>(Killer);
	if (DefenderEventContext.TargetPawn)
	{
		DefenderEventContext.PlayerController = Cast<APlayerController>(
			DefenderEventContext.TargetPawn->GetController());
		AActor* TalesTarget = DefenderEventContext.PlayerController
			? static_cast<AActor*>(DefenderEventContext.PlayerController.Get())
			: static_cast<AActor*>(DefenderEventContext.TargetPawn.Get());
		DefenderEventContext.TalesComponent =
			UNarrativeFunctionLibrary::GetTalesComponentFromTarget(TalesTarget);
	}

	auto FireDefenderEvents = [this, &DefenderEventContext](
		const TArray<TObjectPtr<UNarrativeEvent>>& Events, const TCHAR* HookName)
	{
		const TArray<TObjectPtr<UNarrativeEvent>> EventSnapshot = Events;
		for (UNarrativeEvent* Event : EventSnapshot)
		{
			if (!Event) continue;
			FString FailedCondition;
			if (!TerritoryTales::DoEventConditionsPass(Event,
				DefenderEventContext.TargetPawn, DefenderEventContext.PlayerController,
				DefenderEventContext.TalesComponent, &FailedCondition))
			{
				const UTerritoryDeveloperSettings* Settings =
					GetDefault<UTerritoryDeveloperSettings>();
				if (Settings && Settings->ShouldDebugTales()
					&& Settings->IsDebugLevelEnabled(6))
				{
					UE_LOG(LogTerritory, Log,
						TEXT("[%s] %s skipped on %s because condition '%s' failed"),
						HookName, *Event->GetGraphDisplayText(), *TerritoryTag.ToString(),
						*FailedCondition);
				}
				continue;
			}
			TerritoryTales::FScopedPrevalidatedEvent Prevalidated(Event);
			// Full context (see FireStateEvents): the defender-death events are authored with
			// controller-derived faction sources, and the conditions above were evaluated with
			// exactly these three handles.
			TerritoryTales::ExecuteEvent(Event, DefenderEventContext.TargetPawn,
				DefenderEventContext.PlayerController, DefenderEventContext.TalesComponent);
		}
	};
	FireDefenderEvents(GetDefenderDiedEvents(), TEXT("DefenderDiedEvent"));

	TryCompleteDefenderDefeat(DefenderEventContext, FloorsBeforeLoss);
}

void ATerritoryVolume::TryCompleteDefenderDefeat(
	const FTerritoryTransitionContext& EventContext,
	const TArray<FTerritoryFloorSnapshot>& FloorsBeforeLoss)
{
	// The second conclusion entry, and the outermost scope of its own cascade when a post abandons
	// its queued reserves - that path concludes a fight with no death to open a scope, so without
	// this the announcements it records would never be cleared again. Same discipline as
	// OnDefenderDied: the clear runs while the depth is still incremented, so "== 1" means this
	// frame owns the cascade. See FloorsAnnouncedInDefeatCascade.
	TGuardValue<int32> CascadeDepth(DefeatCascadeDepth, DefeatCascadeDepth + 1);
	ON_SCOPE_EXIT
	{
		if (DefeatCascadeDepth == 1)
		{
			FloorsAnnouncedInDefeatCascade.Reset();
			bPlaceDefeatAnnouncedInDefeatCascade = false;
		}
	};

	// Check ALL registered defenders (includes non-guard defenders registered via
	// RegisterDefender Blueprint API), not just SpawnedGuards. Pending reserves remain
	// part of the fight unless their bounded deployment retries were exhausted.
	CleanupInvalidDefenders();

	// Per-floor conclusions are announced from here because this function is the one place a
	// fight is concluded: the defender death path and a post abandoning its queued reserves.
	// A floor can be cleared while other floors still fight, so this runs before the
	// whole-Place early return below.
	DispatchClearedFloors(FloorsBeforeLoss, EventContext);

	if (RegisteredDefenders.Num() != 0 || HasPendingReserveDeployments()) return;

	// The same cascade rule, for the whole-Place beat: a nested conclusion reaches this terminal
	// read first, because the frame before it had already unregistered its own defender. The state
	// mutation below is idempotent, but the delegate and the authored events are not, so the outer
	// frame must not repeat a conclusion that has already been broadcast.
	if (bPlaceDefeatAnnouncedInDefeatCascade) return;
	bPlaceDefeatAnnouncedInDefeatCascade = true;

	if (const UTerritoryDeveloperSettings* Settings =
		GetDefault<UTerritoryDeveloperSettings>();
		Settings && Settings->ShouldDebugGuardDeaths())
	{
		UE_LOG(LogTerritory, Log, TEXT("[GuardDeath] All defenders defeated in %s"),
			*GetTerritoryTag().ToString());
	}
	OnAllGuardsDefeated();
	OnAllGuardsDefeatedDelegate.Broadcast(this);
	for (UNarrativeEvent* Event : GetAllDefendersDefeatedEvents())
	{
		if (!Event) continue;
		FString FailedCondition;
		if (!TerritoryTales::DoEventConditionsPass(Event,
			EventContext.TargetPawn, EventContext.PlayerController,
			EventContext.TalesComponent, &FailedCondition))
		{
			const UTerritoryDeveloperSettings* Settings =
				GetDefault<UTerritoryDeveloperSettings>();
			if (Settings && Settings->ShouldDebugTales()
				&& Settings->IsDebugLevelEnabled(6))
			{
				UE_LOG(LogTerritory, Log,
					TEXT("[AllDefendersDefeatedEvent] %s skipped on %s because condition '%s' failed"),
					*Event->GetGraphDisplayText(), *TerritoryTag.ToString(), *FailedCondition);
			}
			continue;
		}
		TerritoryTales::FScopedPrevalidatedEvent Prevalidated(Event);
		// Full context (see FireStateEvents).
		TerritoryTales::ExecuteEvent(Event, EventContext.TargetPawn,
			EventContext.PlayerController, EventContext.TalesComponent);
	}
}

void ATerritoryVolume::DispatchClearedFloors(
	const TArray<FTerritoryFloorSnapshot>& FloorsBeforeLoss,
	const FTerritoryTransitionContext& TransitionContext)
{
	// Read the committed snapshot, not a fresh build: a listener may act on this inside
	// GetGarrisonSnapshot(), and it must never see a floor reported cleared while the
	// replicated read model still counts a guard standing on it.
	//
	// Iterate a copy of it. Everything this announces is arbitrary Blueprint and may conclude
	// another fight synchronously, which reaches RefreshGarrisonSnapshot and reassigns the live
	// member this loop would otherwise be walking. The copy also keeps every announcement in this
	// pass decided against one consistent read of the committed snapshot.
	//
	// The announcement set is consulted only while a conclusion cascade is open, because that is
	// the only time it can be trusted: it is cleared by the frame that owns the cascade, so outside
	// one it is either empty or stale from a call that never opened a scope. A dispatch with no
	// open cascade is not a conclusion this frame owns and announces exactly as it did before.
	const TArray<FTerritoryFloorSnapshot> ClearedCandidates = GarrisonSnapshot.Floors;
	const bool bInDefeatCascade = DefeatCascadeDepth > 0;
	for (const FTerritoryFloorSnapshot& Floor : ClearedCandidates)
	{
		if (!Floor.IsCleared()) continue;

		// A floor first seen with no defenders was never cleared by anyone: a freshly claimed
		// Territory, a Place whose posts hold no reserve, or a save loaded after the fight.
		// Requiring an observed, still-defended previous read is what stops a story beat from
		// replaying on every load or announcing a fight nobody fought.
		const FTerritoryFloorSnapshot* Previous = FloorsBeforeLoss.FindByPredicate(
			[&Floor](const FTerritoryFloorSnapshot& Entry)
			{
				return Entry.FloorIndex == Floor.FloorIndex;
			});
		if (!Previous || Previous->IsCleared()) continue;

		// One conclusion per cascade announces a floor. A nested frame observes the same real
		// transition, because the floor did empty, and the frame that observes it first is the one
		// whose death emptied it - so it is the frame that carries the right context and the one
		// that announces. Without this, the outer frame announces the floor a second time off its
		// own pre-loss read and the authored reward runs twice for one fight.
		if (bInDefeatCascade)
		{
			if (FloorsAnnouncedInDefeatCascade.Contains(Floor.FloorIndex)) continue;
			FloorsAnnouncedInDefeatCascade.Add(Floor.FloorIndex);
		}

		OnFloorCleared.Broadcast(this, Floor.FloorIndex);
		DispatchFloorClearedEvents(Floor.FloorIndex, TransitionContext);
	}
}

void ATerritoryVolume::AnnounceDefenderSpawned(AActor* Guard,
	ATerritoryGuardSpawnPoint* SpawnPoint)
{
	// A guard deployed without a post is still an arrival, but it belongs to no authored
	// floor, so it reports INDEX_NONE rather than being silently attributed to ground.
	OnDefenderSpawned.Broadcast(this, Guard,
		SpawnPoint ? SpawnPoint->GetFloorIndex() : INDEX_NONE);
}

void ATerritoryVolume::DispatchFloorClearedEvents(int32 FloorIndex,
	const FTerritoryTransitionContext& TransitionContext)
{
	// Read the per-Territory clones, never the Definition's own objects. A Definition-owned event is a
	// shared authoring template: executing it would run one asset for every Territory that references
	// the Definition, and its outer chain holds no gameplay world, so TerritoryTales::ResolveWorld
	// finds none and a world-dependent beat (a cutscene) returns before it ever resolves an audience.
	// The clone's outer is this actor, so both problems go away and the event behaves like the
	// defender arrays already do. An undeclared floor, or one with no authored events, has no entry.
	const FTerritoryFloorRuntimeEvents* RuntimeEvents = RuntimeFloorClearedEvents.Find(FloorIndex);
	if (!RuntimeEvents) return;

	// Copy first: an authored event may legitimately re-author the Definition while it runs.
	const TArray<TObjectPtr<UNarrativeEvent>> EventSnapshot = RuntimeEvents->Events;
	for (UNarrativeEvent* Event : EventSnapshot)
	{
		if (!Event) continue;
		FString FailedCondition;
		if (!TerritoryTales::DoEventConditionsPass(Event,
			TransitionContext.TargetPawn, TransitionContext.PlayerController,
			TransitionContext.TalesComponent, &FailedCondition))
		{
			const UTerritoryDeveloperSettings* Settings =
				GetDefault<UTerritoryDeveloperSettings>();
			if (Settings && Settings->ShouldDebugTales()
				&& Settings->IsDebugLevelEnabled(6))
			{
				UE_LOG(LogTerritory, Log,
					TEXT("[FloorClearedEvent] %s skipped on %s floor %d because condition '%s' failed"),
					*Event->GetGraphDisplayText(), *TerritoryTag.ToString(), FloorIndex,
					*FailedCondition);
			}
			continue;
		}
		TerritoryTales::FScopedPrevalidatedEvent Prevalidated(Event);
		// Full context (see FireStateEvents).
		TerritoryTales::ExecuteEvent(Event, TransitionContext.TargetPawn,
			TransitionContext.PlayerController, TransitionContext.TalesComponent);
	}
}

bool ATerritoryVolume::BindDefenderDeath(AActor* Defender)
{
	if (!Defender) return false;
	if (UNarrativeAbilitySystemComponent* ASC =
		FTerritoryNarrativeProAdapter::ResolveAbilitySystem(Defender))
	{
		if (const TWeakObjectPtr<UNarrativeAbilitySystemComponent>* Existing =
			BoundDefenderASCs.Find(Defender))
		{
			if (UNarrativeAbilitySystemComponent* Previous = Existing->Get(); Previous && Previous != ASC)
			{
				Previous->OnDeathStateChanged.RemoveDynamic(this, &ATerritoryVolume::OnDefenderDied);
			}
		}
		ASC->OnDeathStateChanged.AddUniqueDynamic(this, &ATerritoryVolume::OnDefenderDied);
		BoundDefenderASCs.Add(Defender, ASC);
		PendingDefenderDeathBindAttempts.Remove(Defender);
		if (ASC->IsDead())
		{
			OnDefenderDied(Defender, ASC, true);
		}
		return true;
	}
	return false;
}

void ATerritoryVolume::UnbindDefenderDeath(AActor* Defender)
{
	if (!Defender) return;
	if (const TWeakObjectPtr<UNarrativeAbilitySystemComponent>* Existing =
		BoundDefenderASCs.Find(Defender))
	{
		if (UNarrativeAbilitySystemComponent* ASC = Existing->Get())
		{
			ASC->OnDeathStateChanged.RemoveDynamic(this, &ATerritoryVolume::OnDefenderDied);
		}
	}
	BoundDefenderASCs.Remove(Defender);
}

void ATerritoryVolume::ScheduleDefenderDeathBindingRetry(AActor* Defender)
{
	if (!Defender || !HasAuthority()) return;
	PendingDefenderDeathBindAttempts.FindOrAdd(Defender) = 0;
	if (!GetWorldTimerManager().IsTimerActive(DefenderDeathBindRetryTimer))
	{
		GetWorldTimerManager().SetTimer(DefenderDeathBindRetryTimer, this,
			&ATerritoryVolume::RetryPendingDefenderDeathBindings, 0.25f, true);
	}
}

void ATerritoryVolume::RetryPendingDefenderDeathBindings()
{
	constexpr int32 MaxBindingAttempts = 40;
	TArray<TWeakObjectPtr<AActor>> Pending;
	PendingDefenderDeathBindAttempts.GetKeys(Pending);
	for (const TWeakObjectPtr<AActor>& DefenderPtr : Pending)
	{
		AActor* Defender = DefenderPtr.Get();
		if (!Defender || !RegisteredDefenders.Contains(DefenderPtr))
		{
			PendingDefenderDeathBindAttempts.Remove(DefenderPtr);
			continue;
		}
		if (BindDefenderDeath(Defender))
		{
			continue;
		}
		int32& Attempts = PendingDefenderDeathBindAttempts.FindChecked(DefenderPtr);
		if (++Attempts >= MaxBindingAttempts)
		{
			UE_LOG(LogTerritory, Error,
				TEXT("RegisterDefender: Narrative ASC was not ready after %d attempts for %s in %s"),
				MaxBindingAttempts, *GetNameSafe(Defender), *GetTerritoryTag().ToString());
			PendingDefenderDeathBindAttempts.Remove(DefenderPtr);
		}
	}
	if (PendingDefenderDeathBindAttempts.IsEmpty())
	{
		GetWorldTimerManager().ClearTimer(DefenderDeathBindRetryTimer);
	}
}

void ATerritoryVolume::CleanupInvalidDefenders()
{
	RegisteredDefenders.RemoveAll([](const TWeakObjectPtr<AActor>& Ptr) { return !Ptr.IsValid(); });
	for (auto It = BoundDefenderASCs.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid()) It.RemoveCurrent();
	}
	for (auto It = PendingDefenderDeathBindAttempts.CreateIterator(); It; ++It)
	{
		if (!It.Key().IsValid()) It.RemoveCurrent();
	}
}

bool ATerritoryVolume::HasPendingReserveDeployments() const
{
	for (ATerritoryGuardSpawnPoint* SpawnPoint : GetGuardSpawnPoints())
	{
		if (SpawnPoint && SpawnPoint->HasPendingReserveSpawn())
		{
			return true;
		}
	}
	return false;
}

void ATerritoryVolume::CancelPendingReserveDeployments()
{
	for (ATerritoryGuardSpawnPoint* SpawnPoint : GetGuardSpawnPoints())
	{
		if (SpawnPoint)
		{
			SpawnPoint->CancelPendingReserveSpawns();
		}
	}
	RefreshGarrisonSnapshot();
}

void ATerritoryVolume::RefreshGarrisonSnapshot()
{
	if (!HasAuthority() || bGarrisonMutationInProgress)
	{
		return;
	}

	const FTerritoryGarrisonSnapshot NewSnapshot = BuildGarrisonSnapshot();
	if (NewSnapshot != GarrisonSnapshot)
	{
		GarrisonSnapshot = NewSnapshot;
		OnGarrisonChanged.Broadcast(this, GarrisonSnapshot);
		ForceNetUpdate();
	}
}

FTerritoryGarrisonSnapshot ATerritoryVolume::BuildGarrisonSnapshot() const
{
	FTerritoryGarrisonSnapshot NewSnapshot;
	NewSnapshot.ActiveGuards = GetSpawnedGuardCount();
	NewSnapshot.DesiredGuards = GetDesiredGuardCount();
	NewSnapshot.MaximumGuards = GetMaxGuardCount();
	int64 ReserveGuards = 0;
	int64 PendingDeployments = 0;
	for (const ATerritoryGuardSpawnPoint* SpawnPoint : GetGuardSpawnPoints())
	{
		if (!SpawnPoint) continue;
		ReserveGuards += SpawnPoint->GetReserveCount();
		PendingDeployments += SpawnPoint->GetPendingReserveCount();
	}
	// Posts retain exact saved counts; the replicated int32 read model saturates.
	NewSnapshot.ReserveGuards = static_cast<int32>(FMath::Min<int64>(ReserveGuards, MAX_int32));
	NewSnapshot.PendingDeployments = static_cast<int32>(FMath::Min<int64>(PendingDeployments, MAX_int32));

	BuildFloorSnapshots(NewSnapshot);

	return NewSnapshot;
}

void ATerritoryVolume::BuildFloorSnapshots(FTerritoryGarrisonSnapshot& OutSnapshot) const
{
	OutSnapshot.Floors.Reset();
	if (!TerritoryDefinition)
	{
		return;
	}

	// Mirror GetMaxGuardCount: the Definition owns physical slot identities even while a
	// post actor sits in an unloaded cell, so counting only loaded actors would drop a
	// floor's capacity whenever its posts stream out. Aggregate parents own no guards at
	// all, so they contribute no floor capacity here either.
	const bool bCountsPhysicalSlots = ControlMode != ETerritoryControlMode::AggregateOnly;
	TMap<int32, TSet<FGuid>> FloorSlotIDs;
	TMap<int32, int32> FloorUnidentifiedSlots;
	// Completeness needs the authored set and the observed set kept apart, because FloorSlotIDs
	// above is their union and cannot answer "is anything missing". AuthoredFloorSlots is every
	// post the Definition declares, loaded or not; LiveFloorPostIDs is the subset observed
	// standing this pass. A floor is complete when the second covers the first.
	TMap<int32, TSet<FGuid>> AuthoredFloorSlots;
	TMap<int32, TSet<FGuid>> LiveFloorPostIDs;
	if (bCountsPhysicalSlots)
	{
		for (const FTerritoryGuardPostTemplate& Post : TerritoryDefinition->GuardPosts)
		{
			if (Post.GuardPostID.IsNone() || !Post.StableGuardPostGUID.IsValid()) continue;
			FloorSlotIDs.FindOrAdd(Post.FloorIndex).Add(Post.StableGuardPostGUID);
			AuthoredFloorSlots.FindOrAdd(Post.FloorIndex).Add(Post.StableGuardPostGUID);
		}
	}

	TMap<int32, int64> FloorActive;
	TMap<int32, int64> FloorReserve;
	TMap<int32, int64> FloorPending;
	for (const ATerritoryGuardSpawnPoint* SpawnPoint : GetGuardSpawnPoints())
	{
		if (!SpawnPoint) continue;
		const int32 FloorIndex = SpawnPoint->GetFloorIndex();
		// int64 accumulation matches the whole-Territory totals so a crowded floor
		// cannot wrap before the saturating clamp below.
		FloorActive.FindOrAdd(FloorIndex) += SpawnPoint->GetActiveGuardCount();
		// Every post's reserve counts, which is what makes a floor read as defended before anyone
		// has deployed to it: without it a floor objective marked bCompleteIfAlreadySatisfied
		// would satisfy the moment its quest began. The cost is an authoring constraint worth
		// knowing - a reserve leaves a post only through the slot that post's own guard vacates by
		// dying (TrySpawnReserveGuard requires HasAvailableSlot()), so a post the Territory's
		// DesiredGuardCount never reaches keeps its reserve for the whole run and pins its floor
		// uncleared, which stops that floor's FloorClearedEvents from ever firing. Keep the
		// staffing target at or above the number of posts on any floor you expect to clear.
		FloorReserve.FindOrAdd(FloorIndex) += SpawnPoint->GetReserveCount();
		FloorPending.FindOrAdd(FloorIndex) += SpawnPoint->GetPendingReserveCount();
		// A guard whose post is gone still counts in the whole-Territory total but cannot
		// be attributed to a floor, so per-floor active counts need not sum to it.
		if (!bCountsPhysicalSlots) continue;
		// ApplyTerritoryDefinition assigns the post its template's StableGuardPostGUID, so a
		// standing post's identity is its authored slot identity and the two sets are comparable.
		const FGuid PostID = SpawnPoint->GetActorGUID_Implementation();
		if (PostID.IsValid())
		{
			FloorSlotIDs.FindOrAdd(FloorIndex).Add(PostID);
			LiveFloorPostIDs.FindOrAdd(FloorIndex).Add(PostID);
		}
		else ++FloorUnidentifiedSlots.FindOrAdd(FloorIndex);
	}

	// Whole-Territory completeness, computed over every authored post rather than over the declared
	// floor rows: a post whose FloorIndex is not a declared floor still belongs to this Territory's
	// totals, so the Place flag must not depend on Floors being non-empty. The totals above are
	// accumulated from live posts, so a fully streamed-out Place reports zero defenders and zero
	// pending deployments; without this flag the whole-Place AllDefendersDefeated objective would
	// satisfy with every guard still standing in the unloaded cell.
	TSet<FGuid> AuthoredAll;
	TSet<FGuid> LiveAll;
	for (const TPair<int32, TSet<FGuid>>& Pair : AuthoredFloorSlots) AuthoredAll.Append(Pair.Value);
	for (const TPair<int32, TSet<FGuid>>& Pair : LiveFloorPostIDs) LiveAll.Append(Pair.Value);
	OutSnapshot.bCountsKnown = bCountsPhysicalSlots && LiveAll.Includes(AuthoredAll);

	// Floors are authored on the Place. A City or a District declares none and reports no floor
	// entries, which every consumer already treats as "no floor grouping" rather than "unknown".
	const UTerritoryPlaceDefinition* PlaceDefinition =
		Cast<UTerritoryPlaceDefinition>(TerritoryDefinition);
	if (!PlaceDefinition || PlaceDefinition->Floors.IsEmpty())
	{
		return;
	}

	OutSnapshot.Floors.Reserve(PlaceDefinition->Floors.Num());
	for (const FTerritoryFloorTemplate& Floor : PlaceDefinition->Floors)
	{
		FTerritoryFloorSnapshot& Entry = OutSnapshot.Floors.AddDefaulted_GetRef();
		Entry.FloorIndex = Floor.FloorIndex;
		Entry.ActiveGuards = static_cast<int32>(FMath::Min<int64>(
			FloorActive.FindOrAdd(Floor.FloorIndex), MAX_int32));
		Entry.ReserveGuards = static_cast<int32>(FMath::Min<int64>(
			FloorReserve.FindOrAdd(Floor.FloorIndex), MAX_int32));
		Entry.PendingDeployments = static_cast<int32>(FMath::Min<int64>(
			FloorPending.FindOrAdd(Floor.FloorIndex), MAX_int32));

		const int32 MaximumGuards = FloorSlotIDs.FindOrAdd(Floor.FloorIndex).Num()
			+ FloorUnidentifiedSlots.FindOrAdd(Floor.FloorIndex);
		Entry.MaximumGuards = MaximumGuards;
		// A zero quota means "every post on this floor", so a designer may declare a floor
		// without restating its post count. The rule itself lives on FTerritoryFloorTemplate so that
		// the deployment fill cannot read the same authored number differently.
		Entry.DesiredGuards = FTerritoryFloorTemplate::ResolveGuardQuota(Floor.DesiredGuards, MaximumGuards);

		// Complete when every authored post on this floor was observed standing. A floor that
		// authors no post is complete with MaximumGuards 0 - "known to hold nothing" is a
		// different statement from "unknown", and IsCleared() already refuses the former on its
		// own MaximumGuards > 0 gate. AggregateOnly owns no physical counts, so it reports
		// unknown rather than claiming a completeness it cannot observe.
		const TSet<FGuid>& Authored = AuthoredFloorSlots.FindOrAdd(Floor.FloorIndex);
		const TSet<FGuid>& Live = LiveFloorPostIDs.FindOrAdd(Floor.FloorIndex);
		Entry.bCountsKnown = bCountsPhysicalSlots && Live.Includes(Authored);
	}
}

void ATerritoryVolume::RemoveGuardWithoutReplacement(ATerritoryGuardCharacter* Guard)
{
	if (!Guard) return;
	if (ATerritoryGuardSpawnPoint* SpawnPoint = Guard->OwningTerritorySpawnPoint)
	{
		SpawnPoint->UnregisterGuard(Guard, EGuardRemovalReason::ManualRemoval);
	}
	UnbindDefenderDeath(Guard);
	RegisteredDefenders.Remove(Guard);
	SpawnedGuards.RemoveAllSwap([Guard](const TWeakObjectPtr<ATerritoryGuardCharacter>& GuardPtr)
	{
		return GuardPtr.Get() == Guard;
	});
	TerritoryNarrativeDeathSupport::PrepareForRemoval(*Guard);
	Guard->Destroy();
}

void ATerritoryVolume::CheckBoundsForReindex()
{
	FBox CurrentBounds = GetTerritoryBounds();
	if (!CurrentBounds.Equals(LastKnownBounds))
	{
		LastKnownBounds = CurrentBounds;
		if (UWorld* World = GetWorld())
		{
			if (UTerritoryRegistrySubsystem* Registry = World->GetSubsystem<UTerritoryRegistrySubsystem>())
			{
				Registry->UpdateTerritoryBounds(this);
			}
		}
	}
}

// ═══════════════════════════════════════════════════════════════════════════════
// Guard Spawning
// ═══════════════════════════════════════════════════════════════════════════════

UNPCDefinition* ATerritoryVolume::GetResolvedGuardDefinition(const FGameplayTag& Faction) const
{
	return ResolveGuardDefinition(Faction);
}

UNPCDefinition* ATerritoryVolume::ResolveGuardDefinition(const FGameplayTag& Faction) const
{
	// Check faction-specific definitions first
	for (const FTerritoryFactionGuardDefinition& Entry : FactionGuardDefinitions)
	{
		if (Entry.Faction == Faction && Entry.NPCDefinition)
		{
			return Entry.NPCDefinition;
		}
	}
	// Fall back to default
	return GuardNPCDefinition;
}

// ═══════════════════════════════════════════════════════════════════════════════
// P0-07: Unified narrative override resolver
// Cascade: SP inline override → GuardPostDefinition → territory default
// ═══════════════════════════════════════════════════════════════════════════════
void ATerritoryVolume::ResolveSpawnPointNarrativeOverrides(
	ATerritoryGuardSpawnPoint* SpawnPoint,
	UNPCDefinition*& OutDef,
	UClass*& OutNPCClass,
	UNPCActivityConfiguration*& OutActivityConfig,
	const TArray<TSoftObjectPtr<UTriggerSet>>*& OutTriggerSets,
	const TArray<TSoftObjectPtr<UTriggerSet>>& DefaultTriggerSets)
{
	OutActivityConfig = nullptr;
	OutTriggerSets = &DefaultTriggerSets;

	if (!SpawnPoint) return;

	// NPCDefinition cascade: inline > GuardPostDefinition > (territory default already in OutDef)
	if (SpawnPoint->NPCDefinitionOverride)
	{
		OutDef = SpawnPoint->NPCDefinitionOverride;
	}
	else if (SpawnPoint->GuardPostDefinition && SpawnPoint->GuardPostDefinition->NPCDefinition)
	{
		OutDef = SpawnPoint->GuardPostDefinition->NPCDefinition;
	}

	// NPCClass from resolved definition
	if (OutDef)
	{
		UClass* ResolvedClass = OutDef->NPCClassPath.LoadSynchronous();
		if (ResolvedClass && ResolvedClass->IsChildOf(ATerritoryGuardCharacter::StaticClass()))
		{
			OutNPCClass = ResolvedClass;
		}
	}

	// ActivityConfig cascade: inline > GuardPostDefinition > nullptr
	if (SpawnPoint->ActivityConfigurationOverride)
	{
		OutActivityConfig = SpawnPoint->ActivityConfigurationOverride;
	}
	else if (SpawnPoint->GuardPostDefinition && SpawnPoint->GuardPostDefinition->ActivityConfiguration)
	{
		OutActivityConfig = SpawnPoint->GuardPostDefinition->ActivityConfiguration;
	}

	// TriggerSets cascade: inline > GuardPostDefinition > empty default
	if (!SpawnPoint->TriggerSetOverrides.IsEmpty())
	{
		OutTriggerSets = &SpawnPoint->TriggerSetOverrides;
	}
	else if (SpawnPoint->GuardPostDefinition && !SpawnPoint->GuardPostDefinition->TriggerSetOverrides.IsEmpty())
	{
		OutTriggerSets = &SpawnPoint->GuardPostDefinition->TriggerSetOverrides;
	}
}

void ATerritoryVolume::SpawnGuards()
{
	if (ControlMode == ETerritoryControlMode::AggregateOnly) return;
	SpawnGuardsToCount(GetDesiredGuardCount());
}

void ATerritoryVolume::SpawnGuardsToCount(int32 RequestedGuardCount)
{
	if (!IsValid(this) || IsActorBeingDestroyed() || !HasAuthority() || ControlMode == ETerritoryControlMode::AggregateOnly
		|| !IsAvailableForGameplay()) return;
	if (bSpawningGuards)
	{
		UE_LOG(LogTerritory, Warning, TEXT("SpawnGuards: reentrant call blocked for %s"), *GetTerritoryTag().ToString());
		return;
	}
	bSpawningGuards = true;
	struct FScopeGuard { bool& Ref; ~FScopeGuard() { Ref = false; } } GuardRef{bSpawningGuards};

	const FGameplayTag OwnerFaction = OwnershipData.OwningFaction;
	if (!OwnerFaction.IsValid() || !ResolveGuardDefinition(OwnerFaction) || !GetWorld()) return;
	UWorld* const SpawnWorld = GetWorld();
	const FGuid SpawnTerritoryGUID = TerritoryGUID;
	const auto IsDeploymentCurrent = [&]()
	{
		return IsValid(this) && !IsActorBeingDestroyed() && HasAuthority()
			&& GetWorld() == SpawnWorld && TerritoryGUID == SpawnTerritoryGUID
			&& OwnershipData.OwningFaction == OwnerFaction && IsAvailableForGameplay()
			&& ControlMode != ETerritoryControlMode::AggregateOnly
			&& ATerritoryGuardSpawnPoint::IsOwnerReserveDeploymentStateValid(
				OwnershipData.State, OwnerFaction, OwnershipData.ContestingFaction);
	};
	const UTerritoryDeveloperSettings* Settings = GetDefault<UTerritoryDeveloperSettings>();
	const bool bDebug = Settings && Settings->ShouldDebugGuards();

	const int32 TargetGuardCount = FMath::Clamp(RequestedGuardCount, 0, GetMaxGuardCount());
	const int32 ExistingGuardCount = GetSpawnedGuardCount();
	if (TargetGuardCount <= ExistingGuardCount)
	{
		return;
	}

	// The unique spawn-point union defines both placement and capacity: one point,
	// one active guard. There is deliberately no random fallback.
	TArray<ATerritoryGuardSpawnPoint*> SpawnPointActors = GetGuardSpawnPoints();
	ATerritoryGuardSpawnPoint::SortForDeployment(SpawnPointActors);
	if (SpawnPointActors.IsEmpty())
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("SpawnGuards: %s has no loaded guard spawn points; deployment waits for its authored posts"),
			*GetTerritoryTag().ToString());
		return;
	}

	if (ExistingGuardCount == 0)
	{
		for (ATerritoryGuardSpawnPoint* SpawnPoint : SpawnPointActors)
		{
			if (SpawnPoint)
			{
				SpawnPoint->ResetReserveState();
			}
		}
	}
	if (bDebug)
	{
		UE_LOG(LogTerritory, Log, TEXT("SpawnGuards: %s spawning %d guards, faction=%s, spawn points=%d"),
			*GetTerritoryTag().ToString(), TargetGuardCount, *OwnerFaction.ToString(),
			SpawnPointActors.Num());
	}

	// ─── Per-floor claims, then the global surplus ───
	//
	// A floor row that authors a DesiredGuards count claims that many guards out of the target
	// before the global Priority order is consulted. Without this the fill is one flat order, so a
	// low-Priority upper floor loses every post to a high-Priority ground floor and reads as a floor
	// with no defenders however its quota is authored - the dead floor the validator already reports.
	//
	// Floors are served in the order of their best-placed post, which is SortForDeployment's own
	// comparison, so Priority still decides between floors. It is cut per floor, never replaced.
	//
	// Nothing here runs for content that authors no quota: the claim list comes out empty and the
	// loop below is then exactly the single loop it has always been, so an existing project's
	// staffing is unchanged by this feature.
	const UTerritoryPlaceDefinition* const FloorPlace =
		Cast<UTerritoryPlaceDefinition>(TerritoryDefinition);
	if (FloorPlace && FloorPlace->HasAuthoredFloors()
		&& IsDeploymentCurrent() && GetSpawnedGuardCount() < TargetGuardCount)
	{
		// Which posts stand on which floor, and each post's floor in deployment order. Keyed on
		// GetFloorIndex, which ApplyTerritoryDefinition copies from the post's row at BeginPlay, so it
		// is the same floor the editor check resolves from that row.
		TMap<int32, TArray<ATerritoryGuardSpawnPoint*>> PostsByFloor;
		TArray<int32> ResolvedFloorByRank;
		ResolvedFloorByRank.Reserve(SpawnPointActors.Num());
		for (ATerritoryGuardSpawnPoint* const SpawnPoint : SpawnPointActors)
		{
			if (!IsValid(SpawnPoint) || SpawnPoint->IsActorBeingDestroyed()) continue;
			const int32 FloorIndex = SpawnPoint->GetFloorIndex();
			PostsByFloor.FindOrAdd(FloorIndex).Add(SpawnPoint);
			ResolvedFloorByRank.Add(FloorIndex);
		}

		// The split comes from the post class, shared with the editor rule that predicts which floors
		// this fill reaches. That rule can only be trusted if it spends this same plan.
		TArray<ATerritoryGuardSpawnPoint::FTerritoryFloorClaim> Claims;
		ATerritoryGuardSpawnPoint::PlanFloorClaims(
			ResolvedFloorByRank, FloorPlace->Floors, TargetGuardCount, Claims);

		for (const ATerritoryGuardSpawnPoint::FTerritoryFloorClaim& Claim : Claims)
		{
			if (!IsDeploymentCurrent()) return;
			if (GetSpawnedGuardCount() >= TargetGuardCount) break;

			const TArray<ATerritoryGuardSpawnPoint*>* const Posts = PostsByFloor.Find(Claim.FloorIndex);
			if (!Posts) continue;

			// Counted as "posts whose slot is already taken" rather than as live guards, so the claim
			// is a floor total and not a per-call increment: a later call for the same floor - a
			// reserve refilling a dead guard's post, a re-reconcile - tops the floor up to its quota
			// instead of deploying a second copy of it.
			int32 CommittedOnFloor = 0;
			for (const ATerritoryGuardSpawnPoint* const Post : *Posts)
			{
				if (Post && !Post->HasAvailableSlot()) ++CommittedOnFloor;
			}

			int32 DeployedHere = 0;
			for (ATerritoryGuardSpawnPoint* Post : *Posts)
			{
				if (CommittedOnFloor + DeployedHere >= Claim.Guards) break;
				if (!IsDeploymentCurrent()) return;
				if (GetSpawnedGuardCount() >= TargetGuardCount) break;
				if (!IsValid(Post) || Post->IsActorBeingDestroyed() || !Post->HasAvailableSlot()) continue;
				if (TrySpawnSingleGuard(Post, false)) ++DeployedHere;
			}
		}
	}

	while (IsDeploymentCurrent() && GetSpawnedGuardCount() < TargetGuardCount)
	{
		bool bSpawnedAtAuthoredPoint = false;
		for (ATerritoryGuardSpawnPoint* SpawnPoint : SpawnPointActors)
		{
			if (!IsDeploymentCurrent()) return;
			if (IsValid(SpawnPoint) && !SpawnPoint->IsActorBeingDestroyed() && SpawnPoint->HasAvailableSlot()
				&& TrySpawnSingleGuard(SpawnPoint, false))
			{
				bSpawnedAtAuthoredPoint = true;
				break;
			}
		}
		if (!IsDeploymentCurrent()) return;
		if (!bSpawnedAtAuthoredPoint)
		{
			UE_LOG(LogTerritory, Warning,
				TEXT("SpawnGuards: %s has no free collision-safe authored slot (%d/%d active)"),
				*GetTerritoryTag().ToString(), GetSpawnedGuardCount(), TargetGuardCount);
			break;
		}
	}
	RefreshGarrisonSnapshot();
}

void ATerritoryVolume::SpawnSingleGuard(ATerritoryGuardSpawnPoint* SpawnPoint)
{
	TrySpawnSingleGuard(SpawnPoint, false);
}

bool ATerritoryVolume::TrySpawnSingleGuard(ATerritoryGuardSpawnPoint* SpawnPoint, bool bRequireConcealment)
{
	if (!IsValid(this) || IsActorBeingDestroyed() || !HasAuthority() || ControlMode == ETerritoryControlMode::AggregateOnly
		|| !IsAvailableForGameplay()
		|| !ATerritoryGuardSpawnPoint::IsOwnerReserveDeploymentStateValid(
		OwnershipData.State, OwnershipData.OwningFaction, OwnershipData.ContestingFaction))
	{
		return false;
	}

	UWorld* World = GetWorld();
	if (!World) return false;

	const FGameplayTag OwnerFaction = OwnershipData.OwningFaction;
	const FGuid SpawnTerritoryGUID = TerritoryGUID;
	const uint64 SpawnLoadGeneration = GarrisonLoadGeneration;
	if (!OwnerFaction.IsValid()) return false;
	if (GetSpawnedGuardCount() >= GetMaxGuardCount()) return false;

	const TArray<ATerritoryGuardSpawnPoint*> AuthoredSpawnPoints = GetGuardSpawnPoints();
	if (!IsValid(SpawnPoint) || SpawnPoint->IsActorBeingDestroyed()
		|| !SpawnPoint->HasAuthority() || SpawnPoint->GetWorld() != World
		|| !AuthoredSpawnPoints.Contains(SpawnPoint)
		|| SpawnPoint->GetOwningTerritory() != this || !SpawnPoint->HasAvailableSlot())
	{
		return false;
	}

	// P0-07: Resolve territory-level default, then per-SP overrides via unified cascade
	UNPCDefinition* EffectiveDef = ResolveGuardDefinition(OwnerFaction);
	if (!EffectiveDef) return false;

	const TArray<TSoftObjectPtr<UTriggerSet>> DefaultSingleTriggerSets;
	UClass* NPCClass = nullptr;

	UNPCActivityConfiguration* SingleActivityConfig = nullptr;
	const TArray<TSoftObjectPtr<UTriggerSet>>* SingleTriggerSetsPtr = &DefaultSingleTriggerSets;
	ResolveSpawnPointNarrativeOverrides(SpawnPoint, EffectiveDef, NPCClass, SingleActivityConfig, SingleTriggerSetsPtr, DefaultSingleTriggerSets);
	FText SpawnDefinitionFailure;
	if (!ATerritoryGuardCharacter::ValidateNarrativeSpawnDefinition(
		EffectiveDef, GetMaxGuardCount(), SpawnDefinitionFailure))
	{
		UE_LOG(LogTerritory, Error,
			TEXT("Guard definition %s is not physically spawn-ready for %s: %s"),
			*GetNameSafe(EffectiveDef), *GetTerritoryTag().ToString(),
			*SpawnDefinitionFailure.ToString());
		return false;
	}
	NPCClass = EffectiveDef->NPCClassPath.LoadSynchronous();

	FTransform SpawnTransform;
	if (!FindGuardSpawnTransform(SpawnPoint, NPCClass, bRequireConcealment, SpawnTransform))
	{
		return false;
	}

	FGuid GuardSaveGUID = FGuid::NewGuid();

	// Determine effective faction: spawn point override > territory owner
	FGameplayTag EffectiveFaction = OwnerFaction;
	if (SpawnPoint && SpawnPoint->GetEffectiveFactionOverride().IsValid())
	{
		EffectiveFaction = SpawnPoint->GetEffectiveFactionOverride();
	}

	UNarrativeCharacterSubsystem* CharacterSubsystem =
		World->GetSubsystem<UNarrativeCharacterSubsystem>();
	ATerritoryGuardCharacter* Guard = ATerritoryGuardCharacter::SpawnThroughNarrative(
		CharacterSubsystem, EffectiveDef, EffectiveFaction, TerritoryGUID,
		GuardSaveGUID, SpawnTransform, SpawnPoint->GetFName(), SingleActivityConfig,
		*SingleTriggerSetsPtr, this, SpawnPoint);
	if (!IsValid(Guard) || Guard->IsActorBeingDestroyed())
	{
		return false;
	}
	// Native definition, BeginPlay and OnNPCSpawned callbacks may change the owner,
	// remove/rebind the post, or kill the NPC before this deployment is admitted.
	const UNarrativeAbilitySystemComponent* GuardASC =
		FTerritoryNarrativeProAdapter::ResolveAbilitySystem(Guard);
	const bool bDeploymentCurrent = IsValid(this) && !IsActorBeingDestroyed() && HasAuthority()
		&& GetWorld() == World && TerritoryGUID == SpawnTerritoryGUID
		&& GarrisonLoadGeneration == SpawnLoadGeneration
		&& OwnershipData.OwningFaction == OwnerFaction && IsAvailableForGameplay()
		&& ControlMode != ETerritoryControlMode::AggregateOnly
		&& ATerritoryGuardSpawnPoint::IsOwnerReserveDeploymentStateValid(
			OwnershipData.State, OwnerFaction, OwnershipData.ContestingFaction)
		&& IsValid(SpawnPoint) && !SpawnPoint->IsActorBeingDestroyed()
		&& SpawnPoint->HasAuthority() && SpawnPoint->GetWorld() == World
		&& SpawnPoint->GetOwningTerritory() == this && SpawnPoint->HasAvailableSlot()
		&& GetGuardSpawnPoints().Contains(SpawnPoint)
		&& GetSpawnedGuardCount() < GetMaxGuardCount()
		&& Guard->GetWorld() == World && Guard->HasAuthority()
		&& (!GuardASC || !GuardASC->IsDead());
	if (!bDeploymentCurrent)
	{
		TerritoryNarrativeDeathSupport::ScheduleRemoval(*Guard);
		return false;
	}
	// Narrative's public subsystem uses AdjustIfPossibleButAlwaysSpawn and CharacterMovement
	// may settle a capsule a few centimetres onto the floor during initialization. Preserve
	// authored horizontal placement and facing while accepting that bounded floor snap.
	const bool bValidStagedPlacement = TerritoryGuardSpawnValidation::IsPlacementAcceptable(
		SpawnTransform, Guard->GetActorTransform());
	const bool bNarrativeControllerReady = Guard->GetNPCController()
		&& Guard->GetActivityComponent();
	if (!bValidStagedPlacement || !bNarrativeControllerReady)
	{
		UE_LOG(LogTerritory, Error,
			TEXT("Guard %s failed post-spawn verification for %s (placement=%s expected=%s actual=%s controller=%s activity=%s)"),
			*GetNameSafe(Guard), *GetTerritoryTag().ToString(),
			bValidStagedPlacement ? TEXT("ready") : TEXT("invalid-adjustment"),
			*SpawnTransform.ToHumanReadableString(),
			*Guard->GetActorTransform().ToHumanReadableString(),
			*GetNameSafe(Guard->GetNPCController()),
			*GetNameSafe(Guard->GetActivityComponent()));
		TerritoryNarrativeDeathSupport::ScheduleRemoval(*Guard);
		return false;
	}

	SpawnedGuards.Add(Guard);
	RegisterDefender(Guard);
	if (SpawnPoint)
	{
		SpawnPoint->RegisterSpawnedGuard(Guard);
	}
	RefreshGarrisonSnapshot();

	// Announce only after the guard is fully configured and already counted in the committed
	// snapshot: spawn info filled, definition validated, activity configuration and TriggerSets
	// applied and the Narrative controller live. Firing earlier would hand story a half-built
	// NPC, and a listener reading GetGarrisonSnapshot() would not yet see it.
	AnnounceDefenderSpawned(Guard, SpawnPoint);

	if (const UTerritoryDeveloperSettings* Settings =
		GetDefault<UTerritoryDeveloperSettings>();
		Settings && Settings->ShouldDebugGuards())
	{
		UE_LOG(LogTerritory, Log, TEXT("[GuardReserve] 1 replacement spawned at %s for %s (faction=%s)"),
			SpawnPoint ? *SpawnPoint->GetName() : TEXT("random"),
			*GetTerritoryTag().ToString(), *OwnerFaction.ToString());
	}
	return true;
}

bool ATerritoryVolume::FindGuardSpawnTransform(ATerritoryGuardSpawnPoint* SpawnPoint, UClass* GuardClass,
	bool bRequireConcealment, FTransform& OutTransform) const
{
	if (!SpawnPoint)
	{
		return false;
	}

	if (!bRequireConcealment)
	{
		if (!SpawnPoint->ResolveGuardDeploymentTransform(GuardClass, OutTransform)
			|| !IsGuardSpawnLocationClear(GuardClass, OutTransform.GetLocation()))
		{
			UE_LOG(LogTerritory, Warning,
				TEXT("Guard spawn point %s is blocked at its authored location; no relocation was attempted"),
				*SpawnPoint->GetPathName());
			return false;
		}
		return true;
	}

	UWorld* World = GetWorld();
	UNavigationSystemV1* NavSystem = World
		? FNavigationSystem::GetCurrent<UNavigationSystemV1>(World)
		: nullptr;
	if (!World || !NavSystem || !GuardClass)
	{
		return false;
	}

	float CapsuleHalfHeight = 88.f;
	if (const ATerritoryGuardCharacter* GuardCDO = GuardClass->GetDefaultObject<ATerritoryGuardCharacter>())
	{
		if (const UCapsuleComponent* Capsule = GuardCDO->GetCapsuleComponent())
		{
			CapsuleHalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		}
	}

	struct FPlayerView
	{
		FVector Location;
		FVector Forward;
	};
	TArray<FPlayerView> PlayerViews;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PlayerController = It->Get();
		if (!PlayerController) continue;

		FVector ViewLocation;
		FRotator ViewRotation;
		PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);
		FVector ViewForward = ViewRotation.Vector();
		ViewForward.Z = 0.f;
		if (!ViewForward.Normalize()) continue;
		PlayerViews.Add({ViewLocation, ViewForward});
	}

	const FVector Origin = SpawnPoint->GetSpawnTransform().GetLocation();
	const int32 Attempts = FMath::Clamp(SpawnPoint->GetEffectiveCandidateCount(), 1, 64);
	const float Radius = FMath::Max(100.f, SpawnPoint->GetEffectiveReserveRadius());
	const float MinimumPlayerDistanceSq = FMath::Square(FMath::Max(0.f, SpawnPoint->GetEffectiveMinimumPlayerDistance()));
	float BestFacingScore = TNumericLimits<float>::Max();
	bool bFoundCandidate = false;
	FVector BestLocation = FVector::ZeroVector;

	for (int32 Attempt = 0; Attempt < Attempts; ++Attempt)
	{
		FNavLocation NavLocation;
		if (!NavSystem->GetRandomReachablePointInRadius(Origin, Radius, NavLocation))
		{
			continue;
		}

		const FVector Candidate = NavLocation.Location + FVector(0.f, 0.f, CapsuleHalfHeight + 2.f);
		if (!IsGuardSpawnLocationClear(GuardClass, Candidate))
		{
			continue;
		}

		bool bConcealed = true;
		float WorstFacingScore = -1.f;
		for (const FPlayerView& View : PlayerViews)
		{
			FVector ToCandidate = Candidate - View.Location;
			if (ToCandidate.SizeSquared() < MinimumPlayerDistanceSq)
			{
				bConcealed = false;
				break;
			}

			ToCandidate.Z = 0.f;
			if (!ToCandidate.Normalize())
			{
				bConcealed = false;
				break;
			}

			const float FacingScore = FVector::DotProduct(View.Forward, ToCandidate);
			WorstFacingScore = FMath::Max(WorstFacingScore, FacingScore);
			if (FacingScore > 0.f)
			{
				bConcealed = false;
				break;
			}
		}

		if (bConcealed && WorstFacingScore < BestFacingScore)
		{
			BestFacingScore = WorstFacingScore;
			BestLocation = Candidate;
			bFoundCandidate = true;
		}
	}

	if (!bFoundCandidate)
	{
		return false;
	}

	OutTransform = FTransform(FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), BestLocation);
	return true;
}

bool ATerritoryVolume::IsGuardSpawnLocationClear(UClass* GuardClass, const FVector& Location) const
{
	const UWorld* World = GetWorld();
	const ATerritoryGuardCharacter* GuardCDO = GuardClass
		? GuardClass->GetDefaultObject<ATerritoryGuardCharacter>()
		: nullptr;
	const UCapsuleComponent* Capsule = GuardCDO ? GuardCDO->GetCapsuleComponent() : nullptr;
	if (!World || !Capsule)
	{
		return false;
	}

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TerritoryReserveSpawn), false, this);
	return !World->OverlapBlockingTestByProfile(
		Location,
		FQuat::Identity,
		Capsule->GetCollisionProfileName(),
		FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight()),
		QueryParams);
}

int32 ATerritoryVolume::GetGuardRecruitmentCostFor(const AActor* Requester, int32 Count) const
{
	const int32 BaseCost = GetGuardRecruitmentCost(Count);
	const UTerritoryDefinition* Definition = GetTerritoryDefinition();
	if (!Definition || !Definition->bAttitudeAffectsPrices
		|| !Requester || !OwnershipData.OwningFaction.IsValid())
	{
		return BaseCost;
	}
	const FGameplayTag RequesterFaction =
		UTerritoryBlueprintLibrary::GetActorPrimaryFaction(this, const_cast<AActor*>(Requester));
	if (!RequesterFaction.IsValid()) return BaseCost;
	const UWorld* World = GetWorld();
	const UTerritoryDiplomacySubsystem* Diplomacy = World
		? World->GetSubsystem<UTerritoryDiplomacySubsystem>() : nullptr;
	if (!Diplomacy) return BaseCost;
	// Alliance and Trade are friendly; War is hostile; everything else (Neutral,
	// Non-Aggression, Ceasefire) uses the neutral rate. A Ceasefire is deliberately
	// NOT priced as war: the fighting has stopped, so the prices have too.
	float Multiplier = Definition->NeutralPriceMultiplier;
	switch (Diplomacy->GetDiplomacyState(OwnershipData.OwningFaction, RequesterFaction))
	{
	case EDiplomacyState::Alliance:
	case EDiplomacyState::TradeAgreement:
		Multiplier = Definition->FriendlyPriceMultiplier;
		break;
	case EDiplomacyState::War:
		Multiplier = Definition->WarPriceMultiplier;
		break;
	default:
		Multiplier = Definition->NeutralPriceMultiplier;
		break;
	}
	const int64 Scaled = FMath::RoundToInt64(
		static_cast<double>(BaseCost) * FMath::Max(0.f, Multiplier));
	return Scaled > MAX_int32 ? MAX_int32 : static_cast<int32>(Scaled);
}

int32 ATerritoryVolume::GetGuardPurchaseCost(int32 Count) const
{
	return GetGuardRecruitmentCost(Count);
}

int32 ATerritoryVolume::GetGuardPurchaseCostFor(const AActor* Requester, int32 Count) const
{
	return GetGuardRecruitmentCostFor(Requester, Count);
}

bool ATerritoryVolume::CanPurchaseGuards(const AActor* Requester, int32 Count, FText& OutFailureReason) const
{
	if (Count <= 0 || Count > GetMaxGuardCount() - GetDesiredGuardCount())
	{
		OutFailureReason = FText::FromString(TEXT("The requested guard increase exceeds capacity."));
		return false;
	}
	int32 RecruitmentCost = 0;
	return CanSetDesiredGuardCount(Requester, GetDesiredGuardCount() + Count,
		OutFailureReason, RecruitmentCost);
}

bool ATerritoryVolume::TryPurchaseGuards(AActor* Requester, int32 Count, FText& OutResult)
{
	if (Count <= 0 || Count > GetMaxGuardCount() - GetDesiredGuardCount())
	{
		OutResult = FText::FromString(TEXT("The requested guard increase exceeds capacity."));
		return false;
	}
	const FTerritoryGarrisonMutationResult Result =
		TrySetDesiredGuardCount(Requester, GetDesiredGuardCount() + Count);
	OutResult = Result.Message;
	return Result.bSuccess;
}

bool ATerritoryVolume::CanRemoveGuards(const AActor* Requester, int32 Count, FText& OutFailureReason) const
{
	if (Count <= 0 || Count > GetDesiredGuardCount())
	{
		OutFailureReason = FText::FromString(TEXT("The garrison target cannot be reduced by that amount."));
		return false;
	}
	int32 RecruitmentCost = 0;
	return CanSetDesiredGuardCount(Requester, GetDesiredGuardCount() - Count,
		OutFailureReason, RecruitmentCost);
}

bool ATerritoryVolume::TryRemoveGuards(AActor* Requester, int32 Count, FText& OutResult)
{
	if (Count <= 0 || Count > GetDesiredGuardCount())
	{
		OutResult = FText::FromString(TEXT("The garrison target cannot be reduced by that amount."));
		return false;
	}
	const FTerritoryGarrisonMutationResult Result =
		TrySetDesiredGuardCount(Requester, GetDesiredGuardCount() - Count);
	OutResult = Result.Message;
	return Result.bSuccess;
}

bool ATerritoryVolume::CanSetDesiredGuardCount(const AActor* Requester,
	int32 NewDesiredGuardCount, FText& OutFailureReason, int32& OutRecruitmentCost) const
{
	OutFailureReason = FText::GetEmpty();
	OutRecruitmentCost = 0;
	if (IsGameplayMutationInProgress())
	{
		OutFailureReason = FText::FromString(TEXT("A territory mutation is already being committed."));
		return false;
	}
	if (!IsValid(Requester) || !GetWorld() || Requester->GetWorld() != GetWorld()
		|| NewDesiredGuardCount < 0 || NewDesiredGuardCount > GetMaxGuardCount())
	{
		OutFailureReason = FText::FromString(TEXT("The requested garrison target is invalid."));
		return false;
	}
	if (!IsAvailableForGameplay() || OwnershipData.State != ETerritoryState::Claimed)
	{
		OutFailureReason = FText::FromString(TEXT("The territory must be unlocked and claimed."));
		return false;
	}
	if (!UTerritoryBlueprintLibrary::IsActorInFaction(
		this, const_cast<AActor*>(Requester), OwnershipData.OwningFaction))
	{
		OutFailureReason = FText::FromString(TEXT("Only the owning faction can manage this garrison."));
		return false;
	}
	if (NewDesiredGuardCount == GetDesiredGuardCount())
	{
		OutFailureReason = FText::FromString(TEXT("The garrison already has that staffing target."));
		return false;
	}
	// A missing definition must block new recruitment, but it must never trap the
	// player at an already-authored/saved target. Reducing a target is valid even
	// when no guard can currently be spawned (for example after a data migration).
	if (NewDesiredGuardCount > GetDesiredGuardCount()
		&& !ResolveGuardDefinition(OwnershipData.OwningFaction))
	{
		OutFailureReason = FText::FromString(TEXT("No guard NPC definition is configured for this faction."));
		return false;
	}
	if (NewDesiredGuardCount > GetDesiredGuardCount())
	{
		FText CapabilityFailure;
		if (!UTerritoryBlueprintLibrary::CanFactionUseCommandCapability(
			this, OwnershipData.OwningFaction,
			TerritoryCommandTags::GuardStaffing, CapabilityFailure))
		{
			OutFailureReason = CapabilityFailure;
			return false;
		}
	}

	const int32 Increase = FMath::Max(0, NewDesiredGuardCount - GetDesiredGuardCount());
	// Price for the exact buyer. This is the one place a guard purchase is charged
	// (TrySetDesiredGuardCount reuses it), so attitude pricing is applied once here
	// rather than at each display site.
	OutRecruitmentCost = GetGuardRecruitmentCostFor(Requester, Increase);
	if (OutRecruitmentCost == MAX_int32)
	{
		OutFailureReason = FText::FromString(TEXT("The recruitment cost exceeds the supported currency range."));
		return false;
	}
	if (OutRecruitmentCost > 0)
	{
		const UWorld* World = GetWorld();
		const UTerritoryEconomySubsystem* Economy = World
			? World->GetSubsystem<UTerritoryEconomySubsystem>() : nullptr;
		if (!Economy || !Economy->CanActorAfford(Requester, OutRecruitmentCost))
		{
			OutFailureReason = FText::FromString(TEXT("Your Narrative inventory account cannot afford this staffing target."));
			return false;
		}
	}
	return true;
}

FTerritoryGarrisonMutationResult ATerritoryVolume::TrySetDesiredGuardCount(
	AActor* Requester, int32 NewDesiredGuardCount)
{
	FTerritoryGarrisonMutationResult Result;
	Result.OldDesiredGuards = GetDesiredGuardCount();
	Result.NewDesiredGuards = Result.OldDesiredGuards;
	Result.OldActiveGuards = GetSpawnedGuardCount();
	Result.NewActiveGuards = Result.OldActiveGuards;

	if (!HasAuthority())
	{
		Result.Message = FText::FromString(TEXT("Garrison targets can only be changed by the server."));
		return Result;
	}

	FText FailureReason;
	if (!CanSetDesiredGuardCount(Requester, NewDesiredGuardCount,
		FailureReason, Result.RecruitmentCost))
	{
		Result.Message = FailureReason;
		return Result;
	}

	// Narrative NPC, inventory and UI delegates execute synchronously. Serialize the
	// entire request, including placement, payment and publication, against reentry.
	TGuardValue<bool> MutationGuard(bGarrisonMutationInProgress, true);
	const FGameplayTag OwnerFaction = GetOwningFaction();
	const FGuid OriginalGUID = TerritoryGUID;
	const uint64 OriginalLoadGeneration = GarrisonLoadGeneration;
	const FTerritoryGarrisonSnapshot OriginalSnapshot = GarrisonSnapshot;
	const auto IsCurrent = [&]()
	{
		return IsValid(this) && !IsActorBeingDestroyed() && HasAuthority()
			&& TerritoryGUID == OriginalGUID && GarrisonLoadGeneration == OriginalLoadGeneration
			&& GetOwningFaction() == OwnerFaction && IsAvailableForGameplay()
			&& GetTerritoryState() == ETerritoryState::Claimed;
	};
	const auto Finish = [&](bool bSuccess, const FText& Message)
	{
		Result.bSuccess = bSuccess && IsCurrent();
		Result.Message = Message;
		if (IsValid(this) && !IsActorBeingDestroyed())
		{
			GarrisonSnapshot = BuildGarrisonSnapshot();
			if (GarrisonSnapshot != OriginalSnapshot)
			{
				// The lock remains held until all observers finish. A reload may still
				// supersede us; expose its final read model without writing old fields back.
				OnGarrisonChanged.Broadcast(this, GarrisonSnapshot);
				GarrisonSnapshot = BuildGarrisonSnapshot();
			}
			ForceNetUpdate();
		}
		if (!IsCurrent())
		{
			Result.bSuccess = false;
			Result.Message = FText::FromString(TEXT("The garrison request was superseded by a load or territory change."));
		}
		Result.NewDesiredGuards = GetDesiredGuardCount();
		Result.NewActiveGuards = GetSpawnedGuardCount();
		return Result;
	};

	const int32 Increase = FMath::Max(0, NewDesiredGuardCount - Result.OldDesiredGuards);
	const int32 GuardsToDeploy = FMath::Min(Increase,
		FMath::Max(0, NewDesiredGuardCount - Result.OldActiveGuards));
	const int32 GuardsToWithdraw = FMath::Max(0, Result.OldActiveGuards - NewDesiredGuardCount);

	TArray<ATerritoryGuardCharacter*> WithdrawalPlan;
	WithdrawalPlan.Reserve(GuardsToWithdraw);
	for (int32 Index = SpawnedGuards.Num() - 1;
		Index >= 0 && WithdrawalPlan.Num() < GuardsToWithdraw; --Index)
	{
		if (ATerritoryGuardCharacter* Guard = SpawnedGuards[Index].Get())
		{
			WithdrawalPlan.Add(Guard);
		}
	}
	if (WithdrawalPlan.Num() != GuardsToWithdraw)
	{
		Result.Message = FText::FromString(TEXT("The live garrison changed before the target could be committed."));
		return Result;
	}

	UTerritoryEconomySubsystem* Economy = GetWorld()
		? GetWorld()->GetSubsystem<UTerritoryEconomySubsystem>() : nullptr;

	TSet<ATerritoryGuardCharacter*> GuardsBeforeDeployment;
	for (const TWeakObjectPtr<ATerritoryGuardCharacter>& GuardPtr : SpawnedGuards)
	{
		if (GuardPtr.IsValid()) GuardsBeforeDeployment.Add(GuardPtr.Get());
	}

	TArray<ATerritoryGuardSpawnPoint*> SpawnPoints = GetGuardSpawnPoints();
	ATerritoryGuardSpawnPoint::SortForDeployment(SpawnPoints);
	for (int32 Index = 0; Index < GuardsToDeploy; ++Index)
	{
		if (!IsCurrent()) return Finish(false, FText::GetEmpty());
		bool bDeployed = false;
		for (ATerritoryGuardSpawnPoint* Point : SpawnPoints)
		{
			if (!IsCurrent()) return Finish(false, FText::GetEmpty());
			if (Point && Point->HasAvailableSlot()
				&& TrySpawnSingleGuard(Point, false))
			{
				if (!IsCurrent()) return Finish(false, FText::GetEmpty());
				++Result.GuardsDeployed;
				bDeployed = true;
				break;
			}
		}
		if (!bDeployed)
		{
			break;
		}
	}

	if (!IsCurrent()) return Finish(false, FText::GetEmpty());
	const auto RollbackDeployment = [&]()
	{
		TArray<ATerritoryGuardCharacter*> RollbackGuards;
		for (const TWeakObjectPtr<ATerritoryGuardCharacter>& GuardPtr : SpawnedGuards)
		{
			if (GuardPtr.IsValid() && !GuardsBeforeDeployment.Contains(GuardPtr.Get()))
			{
				RollbackGuards.Add(GuardPtr.Get());
			}
		}
		for (ATerritoryGuardCharacter* Guard : RollbackGuards)
		{
			if (!IsCurrent()) break;
			RemoveGuardWithoutReplacement(Guard);
		}
		Result.GuardsDeployed = 0;
	};
	if (Result.GuardsDeployed != GuardsToDeploy || NewDesiredGuardCount > GetMaxGuardCount())
	{
		RollbackDeployment();
		return Finish(false, FText::FromString(TEXT("The complete garrison deployment could not be placed; no recruitment payment was taken.")));
	}

	if (NewDesiredGuardCount < Result.OldDesiredGuards)
	{
		CancelPendingReserveDeployments();
	}
	for (ATerritoryGuardCharacter* Guard : WithdrawalPlan)
	{
		if (!IsCurrent()) return Finish(false, FText::GetEmpty());
		RemoveGuardWithoutReplacement(Guard);
		++Result.GuardsWithdrawn;
	}

	if (!IsCurrent()) return Finish(false, FText::GetEmpty());
	OwnershipData.DesiredGuardCount = NewDesiredGuardCount;
	CleanupInvalidDefenders();
	OwnershipData.DefenderCount = RegisteredDefenders.Num();
	// Publishable fields are staged before Native AddCurrency invokes observers.
	// A rejected debit runs no currency callback, so only our uncharged deployment
	// is rolled back. Placement failure never needs a fallible faction-based refund.
	GarrisonSnapshot = BuildGarrisonSnapshot();
	if (Result.RecruitmentCost > 0)
	{
		const FString Reason = FString::Printf(TEXT("Raised garrison target for %s from %d to %d"),
			*GetTerritoryTag().ToString(), Result.OldDesiredGuards, NewDesiredGuardCount);
		const FTerritoryCurrencyMutationResult Payment = Economy
			? Economy->DebitCurrencyWithResult(Requester, Result.RecruitmentCost,
				OwnerFaction, Reason, ETerritoryTransactionType::Purchase)
			: FTerritoryCurrencyMutationResult();
		if (Payment.Status == ETerritoryCurrencyMutationStatus::Superseded)
			return Finish(false, Payment.FailureReason);
		if (Payment.Status == ETerritoryCurrencyMutationStatus::Rejected)
		{
			if (IsCurrent())
			{
				OwnershipData.DesiredGuardCount = Result.OldDesiredGuards;
				RollbackDeployment();
				if (IsCurrent()) OwnershipData.DefenderCount = RegisteredDefenders.Num();
			}
			return Finish(false, FText::FromString(TEXT("The Narrative account could not pay the recruitment cost; the unpaid deployment was cancelled.")));
		}
	}
	if (!IsCurrent() || GetDesiredGuardCount() != NewDesiredGuardCount)
	{
		return Finish(false, FText::FromString(TEXT("The paid garrison request was superseded by a subsequent state change.")));
	}
	if (Economy)
	{
		Economy->RecalculateIncome(OwnershipData.OwningFaction);
	}

	Result.bSuccess = true;
	Result.NewDesiredGuards = NewDesiredGuardCount;
	Result.NewActiveGuards = GetSpawnedGuardCount();
	Result.Message = FText::Format(
		NSLOCTEXT("TerritoryVolume", "GarrisonTargetChanged",
			"{0} staffing target set to {1}. Active {2}; recruitment {3}; upkeep {4} per cycle."),
		GetTerritoryDisplayName(),
		FText::AsNumber(NewDesiredGuardCount),
		FText::AsNumber(Result.NewActiveGuards),
		FText::AsNumber(Result.RecruitmentCost),
		FText::AsNumber(static_cast<int64>(FMath::Max(0, OwnershipData.GuardCost)) * NewDesiredGuardCount));
	return Finish(true, Result.Message);
}

bool ATerritoryVolume::CanSendReinforcements(const AActor* Requester, int32 Count,
	FText& OutFailureReason) const
{
	OutFailureReason = FText::GetEmpty();
	if (!Requester || Count <= 0)
	{
		OutFailureReason = NSLOCTEXT("TerritoryCommand", "InvalidReinforcementRequest",
			"Choose a valid owned garrison and reinforcement count.");
		return false;
	}
	if (!ATerritoryGuardSpawnPoint::IsOwnerReserveDeploymentStateValid(
		OwnershipData.State, OwnershipData.OwningFaction,
		OwnershipData.ContestingFaction))
	{
		OutFailureReason = NSLOCTEXT("TerritoryCommand", "ReinforcementStateBlocked",
			"Reinforcements require an owned claimed garrison or an owned garrison under enemy contest.");
		return false;
	}
	if (!UTerritoryBlueprintLibrary::IsActorInFaction(
		this, const_cast<AActor*>(Requester), OwnershipData.OwningFaction))
	{
		OutFailureReason = NSLOCTEXT("TerritoryCommand", "ReinforcementNotOwner",
			"Only the owning faction can reinforce this garrison.");
		return false;
	}

	FText CapabilityFailure;
	if (!UTerritoryBlueprintLibrary::CanFactionUseCommandCapability(
		this, OwnershipData.OwningFaction,
		TerritoryCommandTags::Reinforcements, CapabilityFailure))
	{
		OutFailureReason = CapabilityFailure;
		return false;
	}

	const int32 Shortfall = FMath::Max(0, GetDesiredGuardCount() - GetSpawnedGuardCount());
	if (Shortfall < Count)
	{
		OutFailureReason = Shortfall <= 0
			? NSLOCTEXT("TerritoryCommand", "NoReinforcementShortfall",
				"This garrison already has every assigned guard active.")
			: NSLOCTEXT("TerritoryCommand", "ReinforcementExceedsShortfall",
				"The requested reinforcements exceed the current staffing shortfall.");
		return false;
	}

	int32 DeployableReserves = 0;
	for (const ATerritoryGuardSpawnPoint* SpawnPoint : GetGuardSpawnPoints())
	{
		if (SpawnPoint && SpawnPoint->HasReserveAvailable() && SpawnPoint->HasAvailableSlot())
		{
			++DeployableReserves;
		}
	}
	if (DeployableReserves < Count)
	{
		OutFailureReason = DeployableReserves <= 0
			? NSLOCTEXT("TerritoryCommand", "NoDeployableReserves",
				"No reserve guard has a free authored post in this garrison.")
			: NSLOCTEXT("TerritoryCommand", "InsufficientDeployableReserves",
				"Not enough reserve guards have free authored posts for this order.");
		return false;
	}
	return true;
}

FTerritoryGarrisonMutationResult ATerritoryVolume::TrySendReinforcements(
	AActor* Requester, int32 Count)
{
	FTerritoryGarrisonMutationResult Result;
	Result.OldDesiredGuards = GetDesiredGuardCount();
	Result.NewDesiredGuards = Result.OldDesiredGuards;
	Result.OldActiveGuards = GetSpawnedGuardCount();
	Result.NewActiveGuards = Result.OldActiveGuards;
	if (!HasAuthority())
	{
		Result.Message = NSLOCTEXT("TerritoryCommand", "ReinforcementServerOnly",
			"Reinforcement orders can only be executed by the server.");
		return Result;
	}

	FText FailureReason;
	if (!CanSendReinforcements(Requester, Count, FailureReason))
	{
		Result.Message = FailureReason;
		return Result;
	}

	TArray<ATerritoryGuardSpawnPoint*> SpawnPoints = GetGuardSpawnPoints();
	ATerritoryGuardSpawnPoint::SortForDeployment(SpawnPoints);
	for (ATerritoryGuardSpawnPoint* SpawnPoint : SpawnPoints)
	{
		if (Result.GuardsDeployed >= Count)
		{
			break;
		}
		if (SpawnPoint && SpawnPoint->HasReserveAvailable()
			&& SpawnPoint->HasAvailableSlot() && SpawnPoint->SpawnReserveGuard())
		{
			++Result.GuardsDeployed;
		}
	}

	RefreshGarrisonSnapshot();
	ForceNetUpdate();
	Result.NewActiveGuards = GetSpawnedGuardCount();
	Result.bSuccess = Result.GuardsDeployed > 0;
	Result.Message = Result.bSuccess
		? FText::Format(NSLOCTEXT("TerritoryCommand", "ReinforcementsDeployed",
			"{0}: {1} reserve reinforcement(s) deployed. Active guards: {2}/{3}."),
			GetTerritoryDisplayName(), FText::AsNumber(Result.GuardsDeployed),
			FText::AsNumber(Result.NewActiveGuards), FText::AsNumber(Result.NewDesiredGuards))
		: NSLOCTEXT("TerritoryCommand", "ReinforcementPlacementFailed",
			"Reserve deployment could not find a safe free authored post.");
	return Result;
}

void ATerritoryVolume::DespawnGuards()
{
	RetireGuards(EGuardRemovalReason::ManualRemoval);
}

void ATerritoryVolume::RetireGuards(EGuardRemovalReason Reason, ATerritoryGuardSpawnPoint* OnlyPost)
{
	if (!HasAuthority()) return;
	TArray<ATerritoryGuardSpawnPoint*> CachedSpawnPoints = GetGuardSpawnPoints();
	for (ATerritoryGuardSpawnPoint* SpawnPoint : CachedSpawnPoints)
	{
		if (SpawnPoint && (!OnlyPost || SpawnPoint == OnlyPost))
		{
			if (Reason == EGuardRemovalReason::LoadReconcile || Reason == EGuardRemovalReason::StreamingRetirement)
				SpawnPoint->PauseReserveSpawn();
			else
				SpawnPoint->CancelPendingReserveSpawns();
		}
	}

	// Native activity deactivation can synchronously load another campaign or
	// spawn replacement guards. Detach only the old cohort before any callbacks.
	TArray<TWeakObjectPtr<ATerritoryGuardCharacter>> GuardsToRetire;
	SpawnedGuards.RemoveAll([&](const TWeakObjectPtr<ATerritoryGuardCharacter>& Entry)
	{
		ATerritoryGuardCharacter* Guard = Entry.Get();
		if (!Guard) return true;
		if (OnlyPost && Guard->OwningTerritorySpawnPoint != OnlyPost) return false;
		GuardsToRetire.Add(Entry);
		return true;
	});
	for (const TWeakObjectPtr<ATerritoryGuardCharacter>& GuardPtr : GuardsToRetire)
	{
		if (ATerritoryGuardCharacter* Guard = GuardPtr.Get())
		{
			UnbindDefenderDeath(Guard);
			PendingDefenderDeathBindAttempts.Remove(Guard);
			RegisteredDefenders.Remove(GuardPtr);
			if (IsValid(Guard->OwningTerritorySpawnPoint))
			{
				Guard->OwningTerritorySpawnPoint->UnregisterGuard(Guard, Reason);
			}
		}
	}
	CleanupInvalidDefenders();
	OwnershipData.DefenderCount = RegisteredDefenders.Num();
	for (const TWeakObjectPtr<ATerritoryGuardCharacter>& GuardPtr : GuardsToRetire)
	{
		if (ATerritoryGuardCharacter* Guard = GuardPtr.Get())
		{
			if (bDeferGuardDestructionForRecordLoad)
			{
				TerritoryNarrativeDeathSupport::ScheduleRemoval(*Guard);
			}
			else
			{
				TerritoryNarrativeDeathSupport::PrepareForRemoval(*Guard);
				if (IsValid(Guard) && !Guard->IsActorBeingDestroyed()) Guard->Destroy();
			}
		}
	}
	if (IsActorBeingDestroyed()) return;
	CleanupInvalidDefenders();
	OwnershipData.DefenderCount = RegisteredDefenders.Num();
	RefreshGarrisonSnapshot();

	if (const UTerritoryDeveloperSettings* Settings =
		GetDefault<UTerritoryDeveloperSettings>();
		Settings && Settings->ShouldDebugGuards())
	{
		UE_LOG(LogTerritory, Log, TEXT("Retired %d previous guard registrations for %s"),
			GuardsToRetire.Num(), *GetTerritoryTag().ToString());
	}
}

int32 ATerritoryVolume::GetSpawnedGuardCount() const
{
	if (!HasAuthority())
	{
		return FMath::Max(0, GarrisonSnapshot.ActiveGuards);
	}
	int32 Count = 0;
	for (const TWeakObjectPtr<ATerritoryGuardCharacter>& Ptr : SpawnedGuards)
	{
		const ATerritoryGuardCharacter* Guard = Ptr.Get();
		if (IsValid(Guard) && !Guard->IsActorBeingDestroyed()) ++Count;
	}
	return Count;
}

bool ATerritoryVolume::HasGuardsAlive() const
{
	return GetSpawnedGuardCount() > 0;
}

TArray<ATerritoryGuardSpawnPoint*> ATerritoryVolume::GetGuardSpawnPoints() const
{
	TArray<ATerritoryGuardSpawnPoint*> Result;
	if (ControlMode == ETerritoryControlMode::AggregateOnly)
	{
		return Result;
	}
	for (const TObjectPtr<AActor>& Ptr : GuardSpawnPoints)
	{
		if (ATerritoryGuardSpawnPoint* SP = Cast<ATerritoryGuardSpawnPoint>(Ptr))
		{
			Result.AddUnique(SP);
		}
	}
	for (const TWeakObjectPtr<ATerritoryGuardSpawnPoint>& SpawnPointPtr : ResolvedGuardSpawnPoints)
	{
		if (ATerritoryGuardSpawnPoint* SpawnPoint = SpawnPointPtr.Get())
		{
			Result.AddUnique(SpawnPoint);
		}
	}
	return Result;
}

void ATerritoryVolume::RegisterResolvedGuardSpawnPoint(ATerritoryGuardSpawnPoint* SpawnPoint)
{
	if (!SpawnPoint) return;
	ResolvedGuardSpawnPoints.RemoveAllSwap([](const TWeakObjectPtr<ATerritoryGuardSpawnPoint>& Entry)
	{
		return !Entry.IsValid();
	});
	if (!ResolvedGuardSpawnPoints.Contains(SpawnPoint))
	{
		ResolvedGuardSpawnPoints.Add(SpawnPoint);
	}

	if (HasAuthority() && HasActorBegunPlay() && !bReconcilingGuardRestore)
	{
		ReconcileRestoredGuardPost(SpawnPoint);
		SpawnPoint->ResumePendingReserveSpawn();
		RefreshGarrisonSnapshot();
	}
}

void ATerritoryVolume::UnregisterResolvedGuardSpawnPoint(ATerritoryGuardSpawnPoint* SpawnPoint)
{
	ResolvedGuardSpawnPoints.RemoveAllSwap([SpawnPoint](
		const TWeakObjectPtr<ATerritoryGuardSpawnPoint>& Entry)
	{
		return !Entry.IsValid() || Entry.Get() == SpawnPoint;
	});
	if (HasAuthority() && HasActorBegunPlay())
	{
		RefreshGarrisonSnapshot();
	}
}

UTerritoryNavigationMarkerComponent* ATerritoryVolume::GetMapMarkerComponent() const
{
	return MapMarkerComponent;
}

FString ATerritoryVolume::GetDebugString() const
{
	const UEnum* AvailabilityEnum = StaticEnum<ETerritoryAvailability>();
	const UEnum* StateEnum = StaticEnum<ETerritoryState>();
	return FString::Printf(
		TEXT("%s | Owner=%s | Availability=%s | PoliticalState=%s | Progress=%.2f | Guards=%d/%d | Defenders=%d | Source=%s | Initial=%s/%s"),
		*TerritoryTag.ToString(),
		*OwnershipData.OwningFaction.ToString(),
		AvailabilityEnum ? *AvailabilityEnum->GetDisplayNameTextByValue(
			static_cast<int64>(OwnershipData.Availability)).ToString() : TEXT("Unknown"),
		StateEnum ? *StateEnum->GetDisplayNameTextByValue(
			static_cast<int64>(OwnershipData.State)).ToString() : TEXT("Unknown"),
		OwnershipData.ControlProgress,
		GetSpawnedGuardCount(),
		GetMaxGuardCount(),
		GetDefenderCount(),
		bLoadedFromSave ? TEXT("CampaignSave")
			: HasAuthority() ? TEXT("DefinitionOrGameplay") : TEXT("Replication"),
		AvailabilityEnum ? *AvailabilityEnum->GetDisplayNameTextByValue(
			static_cast<int64>(ResolveInitialTerritoryAvailability())).ToString() : TEXT("Unknown"),
		StateEnum ? *StateEnum->GetDisplayNameTextByValue(
			static_cast<int64>(ResolveInitialTerritoryState())).ToString() : TEXT("Unknown"));
}

bool ATerritoryVolume::IsPrimaryRuntimeRuleSuspended(
	ETerritoryQuestOverrideEffect Effect, FText& OutReason) const
{
	return IsPrimaryRuntimeRuleSuspendedWithContext(Effect, nullptr, &OutReason);
}

bool ATerritoryVolume::IsPrimaryRuntimeRuleSuspendedWithContext(
	ETerritoryQuestOverrideEffect Effect,
	const UTalesComponent* OptionalContextTales,
	FText* OutReason) const
{
	if (OutReason) *OutReason = FText::GetEmpty();

	const UWorld* World = GetWorld();
	const UTerritoryRegistrySubsystem* Registry = World
		? World->GetSubsystem<UTerritoryRegistrySubsystem>() : nullptr;
	const ATerritoryVolume* Current = this;
	bool bCheckingSelf = true;
	for (int32 Depth = 0; Current && Depth < 32; ++Depth)
	{
		const UTerritoryDefinition* Definition =
			Current->GetTerritoryDefinition();
		if (Definition)
		{
			for (const FTerritoryQuestRuntimeOverrideRule& Rule :
				Definition->QuestRuntimeOverrides)
			{
				if (!Rule.QuestClass || !Rule.Pauses(Effect)
					|| (!bCheckingSelf && !Rule.bIncludeChildTerritories))
				{
					continue;
				}
				if (UTerritoryQuestRulesLibrary::DoesAnyOnlinePlayerMatchQuestState(
					World, Rule.QuestClass, Rule.ActiveQuestState,
					OptionalContextTales))
				{
					if (OutReason)
					{
						*OutReason = FText::Format(NSLOCTEXT(
							"TerritoryQuestOverride", "PrimaryRulePaused",
							"Narrative Quest {0} temporarily owns {1} through the override authored on {2}."),
							FText::FromString(GetNameSafe(Rule.QuestClass.Get())),
							FText::FromString(UEnum::GetDisplayValueAsText(Effect).ToString()),
							FText::FromName(Current->GetTerritoryTag().GetTagName()));
					}
					return true;
				}
			}
		}

		bCheckingSelf = false;
		if (!Registry || !Current->GetParentTerritoryTag().IsValid()) break;
		Current = Registry->GetTerritoryByTag(
			Current->GetParentTerritoryTag());
	}
	return false;
}
