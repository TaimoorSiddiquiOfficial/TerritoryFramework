#include "TerritoryFrameworkEditor.h"
#include "AI/TerritoryDiplomacyDialogue.h"
#include "Assets/TerritoryAssetTypeActions.h"
#include "Assets/TerritoryAuthoringMenu.h"
#include "Core/TerritoryDefinition.h"
#include "Core/TerritoryCollectibleDefinition.h"
#include "Core/TerritoryAchievementDefinition.h"
#include "Core/TerritorySubjectDefinition.h"
#include "UI/TerritoryRelationshipConsequenceSet.h"
#include "Core/TerritoryFloorVolume.h"
#include "Core/TerritoryGuardSpawnPoint.h"
#include "Core/TerritoryDeveloperSettings.h"
#include "Cinematics/TerritoryCinematicLightRig.h"
#include "Cinematics/TerritoryDialogueShotPackSpec.h"
#include "Tales/TerritoryReplyTimeoutProfile.h"
#include "Cinematics/TerritoryLightRigEditorLibrary.h"
#include "Misc/MessageDialog.h"
#include "Core/TerritoryDisguiseProfile.h"
#include "Core/TerritoryGuardPostDefinition.h"
#include "Core/TerritoryStealthProfile.h"
#include "Core/TerritoryUpgradeDefinition.h"
#include "Core/TerritoryGuardPerceptionProfile.h"
#include "Core/TerritoryNoiseProfile.h"
#include "Core/TerritoryVolume.h"
#include "Combat/TerritoryCounterAttackProfile.h"
#include "Combat/TerritoryFloorCombatPolicy.h"
#include "Economy/TerritoryProductionProfile.h"
#include "Navigation/TerritoryRoadGuide.h"
#include "Navigation/TerritoryRoadTrafficActors.h"
#include "Tales/TerritoryDiplomacyEvent.h"
#include "Tales/TerritoryStoryEvents.h"
#include "Tales/TerritoryQuestCascadeRecipe.h"
#include "Tales/Quest.h"
#include "Tales/TerritoryDialogueRecipe.h"
#include "Social/TerritoryConversationProfile.h"
#include "Tales/TerritorySituationCondition.h"
#include "Tales/TerritoryQuestCascadeEditorLibrary.h"
#include "TerritoryDefinitionEditorLibrary.h"
#include "Vehicles/Mass/MassVehicleSpawner.h"
#include "MassEntitySpawnDataGeneratorBase.h"
#include "MassSpawnerTypes.h"
#include "MassEntityConfigAsset.h"
#include "Vehicles/Mass/QuestRoadControls.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "UObject/UnrealType.h"
#include "IDetailCustomization.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "QuestBlueprint.h"
#include "Styling/AppStyle.h"
#include "Story/STerritoryStoryOutcomePanel.h"
#include "Tales/STerritoryQuestMissionSummaryPanel.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	void AddFloorSyncControl(IDetailLayoutBuilder& Builder, UTerritoryPlaceDefinition* Definition)
	{
		const TWeakObjectPtr<UTerritoryPlaceDefinition> WeakDefinition = Definition;
		auto& Category = Builder.EditCategory(TEXT("00 Floor Setup"), FText::GetEmpty(), ECategoryPriority::Important);
		Category.AddCustomRow(FText::FromString(TEXT("Floor authoring ownership"))).WholeRowContent()
		[
			SNew(STextBlock).AutoWrapText(true).Text(FText::FromString(
				TEXT("Floor Volume boxes own floor geometry. Place Definition rows own floor names, quotas and events. Detect & Sync binds unassigned boxes and writes contained posts' floor assignments into those rows. Review and save changed assets afterward.")))
		];
		Category.AddCustomRow(FText::FromString(TEXT("Detect Sync Floors"))).WholeRowContent()
		[
			SNew(SButton).Text(FText::FromString(Definition ? TEXT("Detect & Sync Floors") : TEXT("Detect & Sync Loaded Floors")))
			.IsEnabled_Lambda([] { return GEditor && !GEditor->PlayWorld; })
			.OnClicked_Lambda([WeakDefinition, bRequireDefinition = Definition != nullptr, BuilderPtr = &Builder]()
			{
				if (!GEditor || (bRequireDefinition && !WeakDefinition.IsValid())) return FReply::Handled();
				TerritoryAuthoringMenu::SynchronizeFloorsWithDialog(WeakDefinition.Get());
				BuilderPtr->ForceRefreshDetails();
				return FReply::Handled();
			})
		];
		if (Definition)
		{
			Category.AddCustomRow(FText::FromString(TEXT("Edit owning Place Definition"))).WholeRowContent()
			[
				SNew(SButton).Text(FText::FromString(TEXT("Open Place Definition")))
				.OnClicked_Lambda([WeakDefinition]()
				{
					if (GEditor && WeakDefinition.IsValid())
						GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(WeakDefinition.Get());
					return FReply::Handled();
				})
			];
		}
	}

	class FTerritoryFloorAuthoringDetails final : public IDetailCustomization
	{
	public:
		static TSharedRef<IDetailCustomization> MakeInstance() { return MakeShared<FTerritoryFloorAuthoringDetails>(); }
		virtual void CustomizeDetails(IDetailLayoutBuilder& Builder) override
		{
			TArray<TWeakObjectPtr<UObject>> Objects;
			Builder.GetObjectsBeingCustomized(Objects);
			if (Objects.Num() != 1) return;
			UTerritoryPlaceDefinition* Definition = nullptr;
			if (ATerritoryFloorVolume* Floor = Cast<ATerritoryFloorVolume>(Objects[0].Get()))
				Definition = Floor->GetPlaceDefinition();
			else if (ATerritoryGuardSpawnPoint* Post = Cast<ATerritoryGuardSpawnPoint>(Objects[0].Get()))
			{
				Definition = Cast<UTerritoryPlaceDefinition>(Post->GetTerritoryDefinition());
				Builder.HideProperty(TEXT("FloorIndex"), ATerritoryGuardSpawnPoint::StaticClass());
				const FTerritoryGuardPostTemplate* Row = Definition ? Definition->FindGuardPost(Post->GetGuardPostID()) : nullptr;
				Builder.EditCategory(TEXT("00 Floor Setup")).AddCustomRow(FText::FromString(TEXT("Resolved Floor"))).WholeRowContent()
				[
					SNew(STextBlock).AutoWrapText(true).Text(FText::FromString(Row
						? FString::Printf(TEXT("Assigned floor: %d (Place Definition / Guard Posts / %s). This actor has no independent floor setting."), Row->FloorIndex, *Row->GuardPostID.ToString())
						: TEXT("No valid Place Definition post binding. Bind this post before detecting its floor.")))
				];
				if (!Row) return;
			}
			else if (ATerritoryVolume* Territory = Cast<ATerritoryVolume>(Objects[0].Get()))
			{
				Definition = Cast<UTerritoryPlaceDefinition>(Territory->GetTerritoryDefinition());
				if (!Definition) return;
			}
			AddFloorSyncControl(Builder, Definition);
		}
	};

	void SortTerritoryDataAssetCategories(IDetailLayoutBuilder& DetailBuilder)
	{
		// Unreal's default order follows derived properties before their base class.
		// Sort the generated categories, including custom rows, by their authored keys.
		DetailBuilder.SortCategories([](const TMap<FName, IDetailCategoryBuilder*>& Categories)
		{
			TArray<FName> Names;
			Categories.GenerateKeyArray(Names);
			Names.Sort(FNameLexicalLess());
			for (int32 Index = 0; Index < Names.Num(); ++Index)
				Categories.FindChecked(Names[Index])->SetSortOrder(Index);
		});
	}

	class FTerritoryDataAssetDetails final : public IDetailCustomization
	{
	public:
		static TSharedRef<IDetailCustomization> MakeInstance() { return MakeShared<FTerritoryDataAssetDetails>(); }
		virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
		{
			SortTerritoryDataAssetCategories(DetailBuilder);
		}
	};

	class FTerritoryLightRigDetails final : public IDetailCustomization
	{
	public:
		static TSharedRef<IDetailCustomization> MakeInstance() { return MakeShared<FTerritoryLightRigDetails>(); }
		virtual void CustomizeDetails(IDetailLayoutBuilder& Builder) override
		{
			SortTerritoryDataAssetCategories(Builder);
			TArray<TWeakObjectPtr<UObject>> Objects;
			Builder.GetObjectsBeingCustomized(Objects);
			TWeakObjectPtr<UTerritoryCinematicLightRigProfile> Profile = Objects.Num() == 1
				? Cast<UTerritoryCinematicLightRigProfile>(Objects[0].Get()) : nullptr;
			auto& Category = Builder.EditCategory(TEXT("03 Optional Editor Tool"));
			Category.AddCustomRow(FText::FromString(TEXT("Open light rig control panel"))).WholeRowContent()
			[
				SNew(SButton).Text(FText::FromString(TEXT("Open Light Rig Control Panel")))
				.ToolTipText(FText::FromString(TEXT("Open the optional editor tool selected below. Stop Play/Simulate before authoring a look.")))
				.OnClicked_Lambda([Profile]()
				{
					if (!UTerritoryLightRigEditorLibrary::OpenControlPanel(Profile.Get()))
						FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(TEXT("Stop Play/Simulate and assign an installed editor control panel to this profile.")));
					return FReply::Handled();
				})
			];
			Category.AddCustomRow(FText::FromString(TEXT("Save panel look"))).WholeRowContent()
			[
				SNew(SButton).Text(FText::FromString(TEXT("Use Panel Look in Runtime Rig")))
				.ToolTipText(FText::FromString(TEXT("Copy the preview preset to the runtime rig Blueprint. Review and Save All afterward. Camera, character and global post process are not copied.")))
				.OnClicked_Lambda([Profile]()
				{
					FString Result;
					UTerritoryLightRigEditorLibrary::CopyPanelLook(Profile.Get(), Result);
					FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Result));
					return FReply::Handled();
				})
			];
		}
	};

	constexpr TCHAR TerritoryNarrativeTaskSearchPath[] =
		TEXT("/TerritoryFramework/Tales/Tasks/");

	/**
	 * Narrative discovers task Blueprint assets from an editor setting rather than
	 * from native UNarrativeTask classes. Plugin DefaultEngine.ini files do not
	 * participate in the project's Engine config hierarchy, so register our
	 * content-only path on the settings CDO without changing Narrative or the
	 * host project's config file.
	 */
	bool RegisterNarrativeTaskSearchPath()
	{
		FModuleManager::LoadModulePtr<IModuleInterface>(TEXT("NarrativeQuestEditor"));
		UClass* SettingsClass = FindObject<UClass>(
			nullptr, TEXT("/Script/NarrativeQuestEditor.QuestEditorSettings"));
		if (!SettingsClass)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[TerritoryNarrativeTask] Narrative Quest Editor settings class is unavailable; Territory tasks will not appear in its picker."));
			return false;
		}

		FArrayProperty* SearchPathsProperty = FindFProperty<FArrayProperty>(
			SettingsClass, TEXT("QuestTaskSearchPaths"));
		FStrProperty* PathProperty = SearchPathsProperty
			? CastField<FStrProperty>(SearchPathsProperty->Inner) : nullptr;
		UObject* Settings = SettingsClass->GetDefaultObject();
		if (!SearchPathsProperty || !PathProperty || !Settings)
		{
			UE_LOG(LogTemp, Warning,
				TEXT("[TerritoryNarrativeTask] Narrative QuestTaskSearchPaths has an unexpected shape; Territory tasks will not appear in its picker."));
			return false;
		}

		FScriptArrayHelper Paths(SearchPathsProperty,
			SearchPathsProperty->ContainerPtrToValuePtr<void>(Settings));
		for (int32 Index = 0; Index < Paths.Num(); ++Index)
		{
			if (PathProperty->GetPropertyValue(Paths.GetRawPtr(Index)).Equals(
				TerritoryNarrativeTaskSearchPath, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}

		const int32 NewIndex = Paths.AddValue();
		PathProperty->SetPropertyValue(Paths.GetRawPtr(NewIndex),
			TerritoryNarrativeTaskSearchPath);
		return true;
	}

	/**
	 * Narrative's AMassVehicleSpawner constructor creates its generator with no
	 * explicit Outer. Blueprint instances can consequently retain an archetype
	 * reference to a private object owned by the Blueprint CDO, and Unreal then
	 * refuses to save the containing map. Recreate only the placed actor's
	 * generator as a clean instance owned by that actor; Narrative source remains
	 * untouched and the configured generator class/proportion are preserved.
	 */
	bool RepairMassVehicleSpawnGeneratorOwnership(AMassVehicleSpawner* Spawner)
	{
		if (!IsValid(Spawner)) return false;

		FArrayProperty* SpawnGeneratorsProperty = FindFProperty<FArrayProperty>(
			Spawner->GetClass(), TEXT("SpawnDataGenerators"));
		if (!SpawnGeneratorsProperty) return false;

		FScriptArrayHelper SpawnGenerators(SpawnGeneratorsProperty,
			SpawnGeneratorsProperty->ContainerPtrToValuePtr<void>(Spawner));
		bool bRepaired = false;
		for (int32 Index = 0; Index < SpawnGenerators.Num(); ++Index)
		{
			FMassSpawnDataGenerator* Generator =
				reinterpret_cast<FMassSpawnDataGenerator*>(
					SpawnGenerators.GetRawPtr(Index));
			if (!Generator) continue;

			UClass* GeneratorClass = Generator->GeneratorClass.Get();
			if (!GeneratorClass && Generator->GeneratorInstance)
			{
				GeneratorClass = Generator->GeneratorInstance->GetClass();
			}
			if (!GeneratorClass || !GeneratorClass->IsChildOf(
				UMassEntitySpawnDataGeneratorBase::StaticClass()))
			{
				continue;
			}

			const UObject* CurrentArchetype = Generator->GeneratorInstance
				? Generator->GeneratorInstance->GetArchetype() : nullptr;
			const bool bHasPrivateBlueprintArchetype = CurrentArchetype
				&& CurrentArchetype->GetOuter()
				&& CurrentArchetype->GetOuter()->HasAnyFlags(RF_ClassDefaultObject)
				&& CurrentArchetype->GetOuter()->GetClass()->ClassGeneratedBy;
			if (Generator->GeneratorInstance
				&& Generator->GeneratorInstance->GetOuter() == Spawner
				&& !bHasPrivateBlueprintArchetype)
			{
				continue;
			}

			Generator->GeneratorInstance =
				NewObject<UMassEntitySpawnDataGeneratorBase>(Spawner,
					GeneratorClass, NAME_None, RF_Transactional);
			bRepaired = Generator->GeneratorInstance != nullptr || bRepaired;
		}
		return bRepaired;
	}

	class FTerritoryDefinitionDetails final : public IDetailCustomization
	{
	public:
		static TSharedRef<IDetailCustomization> MakeInstance()
		{
			return MakeShared<FTerritoryDefinitionDetails>();
		}

		virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
		{
			SortTerritoryDataAssetCategories(DetailBuilder);
			TArray<TWeakObjectPtr<UObject>> Objects;
			DetailBuilder.GetObjectsBeingCustomized(Objects);
			UTerritoryDefinition* SelectedDefinition = nullptr;
			TWeakObjectPtr<UTerritoryPlaceDefinition> SelectedPlace;
			bool bContainsNonPlace = false;
			for (const TWeakObjectPtr<UObject>& Object : Objects)
			{
				if (!SelectedDefinition)
				{
					SelectedDefinition = Cast<UTerritoryDefinition>(Object.Get());
				}
				if (!SelectedPlace.IsValid())
				{
					SelectedPlace = Cast<UTerritoryPlaceDefinition>(Object.Get());
				}
				if (Object.IsValid() && !Object->IsA<UTerritoryPlaceDefinition>())
				{
					bContainsNonPlace = true;
				}
			}
			if (SelectedDefinition)
			{
				IDetailCategoryBuilder& StoryOutcome = DetailBuilder.EditCategory(
					TEXT("00 Story Outcome (Read Only)"),
					FText::GetEmpty(),
					ECategoryPriority::Important);
				StoryOutcome.InitiallyCollapsed(false);
				StoryOutcome.AddCustomRow(FText::FromString(TEXT("Story Outcome")))
				.WholeRowContent()
				[
					SNew(STerritoryStoryOutcomePanel)
					.Definition(SelectedDefinition)
				];
			}
			if (SelectedPlace.IsValid())
			{
				if (Objects.Num() == 1) AddFloorSyncControl(DetailBuilder, SelectedPlace.Get());
				IDetailCategoryBuilder& Capture = DetailBuilder.EditCategory(
					TEXT("06 Capture"), FText::GetEmpty());
				Capture.AddCustomRow(FText::FromString(TEXT("Active Capture Mode")))
				.NameContent()
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("Active Capture Mode")))
					.ToolTipText(FText::FromString(TEXT("Shows how players can capture this Place. Choose story handover or automatic flag capture in the settings below.")))
					.Font(FAppStyle::GetFontStyle(TEXT("PropertyWindow.NormalFont")))
				]
				.ValueContent()
				.MinDesiredWidth(400.f)
				[
					SNew(STextBlock)
					.Text_Lambda([SelectedPlace]()
					{
						const UTerritoryPlaceDefinition* Place = SelectedPlace.Get();
						if (!Place) return FText::GetEmpty();
						if (Place->bStoryCaptureFromBounds)
						{
							return FText::FromString(
								TEXT("Story Bounds — multi-floor contest + explicit handover; physical automatic progress is off."));
						}
						if (Place->CapturePoint.bEnabled
							&& Place->CapturePoint.bAutomaticCapture)
						{
							return FText::FromString(
								TEXT("Physical Automatic — domination/multiplayer progress inside the Capture Point."));
						}
						if (Place->CapturePoint.bEnabled)
						{
							return FText::FromString(
								TEXT("Manual Capture Point — visible/interactable point; Narrative or server logic owns capture."));
						}
						return FText::FromString(
							TEXT("Explicit Story/Server — no physical point; a Narrative Event, owner handover, or server action captures."));
					})
					.AutoWrapText(true)
					.ToolTipText(FText::FromString(
						TEXT("Shows which capture method this Place uses. Whole-place story capture and automatic flag capture cannot run together.")))
				];
			}
			if (!bContainsNonPlace) return;

			// These legacy serialized fields remain loadable for bounded migration, but
			// City/District authors cannot edit them. Runtime and validation enforce the
			// same Place-only boundary.
			const FName PlaceOnlyProperties[] = {
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, InitialOwningFaction),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, InitialState),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, MaxConcurrentAttackers),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, PeriodicIncome),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, GuardUpkeepPerCycle),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, GuardRecruitmentCost),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, DefaultStealthProfile),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, bStoryCaptureFromBounds),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, CapturePoint),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, DefaultGuardDefinition),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, FactionGuardDefinitions),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, InitialGuardCount),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, PostCaptureGarrisonPolicy),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, GuardBehavior),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, GuardPosts),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, DefenderDiedEvents),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, AllDefendersDefeatedEvents),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, CounterAttackProfile),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, CounterAttackApproaches),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, GuardQuality),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, FortificationStrength),
				GET_MEMBER_NAME_CHECKED(UTerritoryDefinition, NearbyAlliedSupport)
			};
			for (const FName PropertyName : PlaceOnlyProperties)
			{
				DetailBuilder.HideProperty(PropertyName, UTerritoryDefinition::StaticClass());
			}
		}
	};

	class FTerritoryQuestCascadeRecipeDetails final
		: public IDetailCustomization
	{
	public:
		static TSharedRef<IDetailCustomization> MakeInstance()
		{
			return MakeShared<FTerritoryQuestCascadeRecipeDetails>();
		}

		virtual void CustomizeDetails(IDetailLayoutBuilder& DetailBuilder) override
		{
			SortTerritoryDataAssetCategories(DetailBuilder);
			TArray<TWeakObjectPtr<UObject>> Objects;
			DetailBuilder.GetObjectsBeingCustomized(Objects);
			TWeakObjectPtr<UTerritoryQuestCascadeRecipe> Recipe;
			for (const TWeakObjectPtr<UObject>& Object : Objects)
			{
				if (UTerritoryQuestCascadeRecipe* Candidate =
					Cast<UTerritoryQuestCascadeRecipe>(Object.Get()))
				{
					Recipe = Candidate;
					break;
				}
			}
			if (!Recipe.IsValid()) return;

			IDetailCategoryBuilder& MissionSummary = DetailBuilder.EditCategory(
				TEXT("00 Mission Logic (Read Only)"),
				FText::FromString(TEXT("Mission Logic (Read Only)")),
				ECategoryPriority::Important);
			MissionSummary.InitiallyCollapsed(false);
			MissionSummary.AddProperty(DetailBuilder.GetProperty(
				GET_MEMBER_NAME_CHECKED(UTerritoryQuestCascadeRecipe,
					NarrativeQuestGraph)));
			MissionSummary.AddCustomRow(FText::FromString(TEXT("Mission Logic")))
			.WholeRowContent()
			[
				SNew(STerritoryQuestMissionSummaryPanel)
				.Recipe(Recipe)
			];

			IDetailCategoryBuilder& Generate = DetailBuilder.EditCategory(
				TEXT("00 Create Narrative Quest"),
				FText::FromString(TEXT("Create Narrative Quest")),
				ECategoryPriority::Important);
			Generate.InitiallyCollapsed(false);
			Generate.AddCustomRow(FText::FromString(TEXT("Explanation")))
			.WholeRowContent()
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text(FText::FromString(
					TEXT("Creates a new, editable Narrative Quest beside this recipe. "
						"Tasks on one branch are ALL required; separate branches are alternative routes. "
						"The recipe is never used as a second runtime.")))
			];
			Generate.AddCustomRow(FText::FromString(TEXT("Generate Quest")))
			.WholeRowContent()
			[
				SNew(SButton)
				.Text(FText::FromString(TEXT("Create New Narrative Quest From This Recipe")))
				.ToolTipText(FText::FromString(
					TEXT("Validates the recipe, creates a unique NQ_ asset in this folder, "
						"builds its normal Narrative graph, compiles it, and opens it.")))
				.OnClicked_Lambda([Recipe]()
				{
					FTerritoryQuestCascadeBuildReport Report =
						UTerritoryQuestCascadeEditorLibrary::CreateQuestBesideRecipe(
							Recipe.Get());
					for (const FText& Error : Report.Errors)
					{
						UE_LOG(LogTemp, Error,
							TEXT("[TerritoryQuestCascade] %s"), *Error.ToString());
					}
					for (const FText& Warning : Report.Warnings)
					{
						UE_LOG(LogTemp, Warning,
							TEXT("[TerritoryQuestCascade] %s"), *Warning.ToString());
					}
					if (Report.bSucceeded && Report.QuestAsset && GEditor)
					{
						UE_LOG(LogTemp, Display,
							TEXT("[TerritoryQuestCascade] Created %s with %d states, %d branches, %d tasks, %d functional condition gates, and %d automatic checkpoints."),
							*Report.QuestPackageName, Report.CreatedStates,
							Report.CreatedBranches, Report.CreatedTasks,
							Report.CreatedConditionGates,
							Report.CreatedCheckpointEvents);
						GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()
							->OpenEditorForAsset(Report.QuestAsset);
					}
					return FReply::Handled();
				})
			];
			Generate.AddCustomRow(FText::FromString(TEXT("Migrate Quest Conditions")))
			.WholeRowContent()
			[
				SNew(SButton)
				.Text(FText::FromString(
					TEXT("Remove Unsupported Quest-Node Conditions")))
				.ToolTipText(FText::FromString(
					TEXT("Moves State and Branch condition rows from the selected Narrative Quest into hidden Wait For Narrative Conditions Tasks, then clears the unsupported Quest-node arrays. Event conditions are unchanged.")))
				.OnClicked_Lambda([Recipe]()
				{
					UClass* QuestClass = Recipe.IsValid()
						? Recipe->NarrativeQuestGraph.LoadSynchronous() : nullptr;
					UQuestBlueprint* QuestBlueprint = QuestClass
						? Cast<UQuestBlueprint>(QuestClass->ClassGeneratedBy) : nullptr;
					FTerritoryQuestCascadeBuildReport Report =
						UTerritoryQuestCascadeEditorLibrary::
						MigrateQuestNodeConditionsToGateTasks(QuestBlueprint);
					for (const FText& Error : Report.Errors)
					{
						UE_LOG(LogTemp, Error,
							TEXT("[TerritoryQuestCascade] %s"), *Error.ToString());
					}
					for (const FText& Warning : Report.Warnings)
					{
						UE_LOG(LogTemp, Warning,
							TEXT("[TerritoryQuestCascade] %s"), *Warning.ToString());
					}
					if (Report.bSucceeded)
					{
						UE_LOG(LogTemp, Display,
							TEXT("[TerritoryQuestCascade] Removed %d unsupported Quest-node condition rows and copied %d missing requirements into functional gate Tasks."),
							Report.RemovedQuestNodeConditions,
							Report.CopiedConditions);
					}
					return FReply::Handled();
				})
			];
		}
	};
}

#define LOCTEXT_NAMESPACE "FTerritoryFrameworkEditorModule"

void FTerritoryFrameworkEditorModule::StartupModule()
{
	RegisterTerritoryAssetTypes();
	TerritoryAuthoringMenu::Register();
	const bool bNarrativeTasksRegistered = RegisterNarrativeTaskSearchPath();
	FPropertyEditorModule& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(
		TEXT("PropertyEditor"));
	// PropertyEditor queries registered layouts for both the concrete class and
	// its registered parents. Registering this same customization for the base
	// and all three derived Definition classes therefore inserts the complete
	// Story Outcome panel twice. One base registration is inherited by Place,
	// District, and City and still receives the concrete selected objects.
	PropertyEditor.RegisterCustomClassLayout(
		UTerritoryDefinition::StaticClass()->GetFName(),
		FOnGetDetailCustomizationInstance::CreateStatic(
			&FTerritoryDefinitionDetails::MakeInstance));
	for (UClass* ActorClass : {ATerritoryVolume::StaticClass(), ATerritoryFloorVolume::StaticClass(), ATerritoryGuardSpawnPoint::StaticClass()})
		PropertyEditor.RegisterCustomClassLayout(ActorClass->GetFName(),
			FOnGetDetailCustomizationInstance::CreateStatic(&FTerritoryFloorAuthoringDetails::MakeInstance));
	PropertyEditor.RegisterCustomClassLayout(
		UTerritoryQuestCascadeRecipe::StaticClass()->GetFName(),
		FOnGetDetailCustomizationInstance::CreateStatic(
			&FTerritoryQuestCascadeRecipeDetails::MakeInstance));
	for (UClass* AssetClass : {UTerritoryCounterAttackProfile::StaticClass(),
		UTerritoryGuardPostDefinition::StaticClass(), UTerritoryFloorCombatPolicy::StaticClass(),
		UTerritoryProductionProfile::StaticClass(),
		UTerritoryStealthProfile::StaticClass(), UTerritoryDisguiseProfile::StaticClass(),
		UTerritoryDiplomacyDialogueProfile::StaticClass(), UTerritorySituationProfile::StaticClass(),
		UTerritoryDialogueRecipe::StaticClass(), UTerritoryConversationProfile::StaticClass()})
	{
		PropertyEditor.RegisterCustomClassLayout(AssetClass->GetFName(),
			FOnGetDetailCustomizationInstance::CreateStatic(&FTerritoryDataAssetDetails::MakeInstance));
	}
	PropertyEditor.NotifyCustomizationModuleChanged();
	PropertyEditor.RegisterCustomClassLayout(UTerritoryCinematicLightRigProfile::StaticClass()->GetFName(),
		FOnGetDetailCustomizationInstance::CreateStatic(&FTerritoryLightRigDetails::MakeInstance));
	EnsureVehicleRoadsConsoleCommand = IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Territory.Editor.EnsureVehicleRoads"),
		TEXT("Create or update ZoneGraph roads and Blueprint Territory Road Guides for every enabled Narrative Vehicle approach in the loaded editor level."),
		FConsoleCommandDelegate::CreateRaw(
			this, &FTerritoryFrameworkEditorModule::EnsureVehicleRoadsForLoadedLevel),
		ECVF_Default);
	NormalizeClaimedDiplomacyConsoleCommand = IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Territory.Editor.NormalizeClaimedDiplomacy"),
		TEXT("Normalize owner-relative Claimed diplomacy in the loaded editor level: retaliation Wave rows establish War before scheduling; ordinary Claimed rows clean up to Neutral."),
		FConsoleCommandDelegate::CreateRaw(
			this, &FTerritoryFrameworkEditorModule::NormalizeClaimedDiplomacyForLoadedLevel),
		ECVF_Default);
	MigrateFactionSignatureVehiclesConsoleCommand = IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("Territory.Editor.MigrateFactionSignatureVehicles"),
		TEXT("Copy the first authored vehicle-approach Blueprint into each blank faction Signature Vehicle in loaded Territory profiles. Save All after review."),
		FConsoleCommandDelegate::CreateRaw(this,
			&FTerritoryFrameworkEditorModule::MigrateFactionSignatureVehiclesForLoadedLevel),
		ECVF_Default);
	// UEditorValidator subclasses are auto-registered by the DataValidation system
	// when the module loads — no manual registration needed
	UE_LOG(LogTemp, Log,
		TEXT("TerritoryFrameworkEditor module loaded (auto-validators registered, Narrative tasks %s)"),
		bNarrativeTasksRegistered ? TEXT("registered") : TEXT("unavailable"));
}

void FTerritoryFrameworkEditorModule::ShutdownModule()
{
	TerritoryAuthoringMenu::Unregister();
	UnregisterTerritoryAssetTypes();
	if (EnsureVehicleRoadsConsoleCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(
			EnsureVehicleRoadsConsoleCommand, false);
		EnsureVehicleRoadsConsoleCommand = nullptr;
	}
	if (NormalizeClaimedDiplomacyConsoleCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(
			NormalizeClaimedDiplomacyConsoleCommand, false);
		NormalizeClaimedDiplomacyConsoleCommand = nullptr;
	}
	if (MigrateFactionSignatureVehiclesConsoleCommand)
	{
		IConsoleManager::Get().UnregisterConsoleObject(
			MigrateFactionSignatureVehiclesConsoleCommand, false);
		MigrateFactionSignatureVehiclesConsoleCommand = nullptr;
	}
	if (FModuleManager::Get().IsModuleLoaded(TEXT("PropertyEditor")))
	{
		FPropertyEditorModule& PropertyEditor = FModuleManager::GetModuleChecked<FPropertyEditorModule>(
			TEXT("PropertyEditor"));
		PropertyEditor.UnregisterCustomClassLayout(
			UTerritoryDefinition::StaticClass()->GetFName());
		for (UClass* ActorClass : {ATerritoryVolume::StaticClass(), ATerritoryFloorVolume::StaticClass(), ATerritoryGuardSpawnPoint::StaticClass()})
			PropertyEditor.UnregisterCustomClassLayout(ActorClass->GetFName());
		PropertyEditor.UnregisterCustomClassLayout(
			UTerritoryQuestCascadeRecipe::StaticClass()->GetFName());
		PropertyEditor.UnregisterCustomClassLayout(UTerritoryCinematicLightRigProfile::StaticClass()->GetFName());
		for (UClass* AssetClass : {UTerritoryCounterAttackProfile::StaticClass(),
			UTerritoryGuardPostDefinition::StaticClass(), UTerritoryFloorCombatPolicy::StaticClass(),
			UTerritoryProductionProfile::StaticClass(),
			UTerritoryStealthProfile::StaticClass(), UTerritoryDisguiseProfile::StaticClass(),
			UTerritoryDiplomacyDialogueProfile::StaticClass(), UTerritorySituationProfile::StaticClass(),
			UTerritoryDialogueRecipe::StaticClass(), UTerritoryConversationProfile::StaticClass()})
		{
			PropertyEditor.UnregisterCustomClassLayout(AssetClass->GetFName());
		}
	}
	UE_LOG(LogTemp, Log, TEXT("TerritoryFrameworkEditor module unloaded"));
}

void FTerritoryFrameworkEditorModule::RegisterTerritoryAssetTypes()
{
	IAssetTools& AssetTools =
		FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();

	TerritoryAssetCategory = AssetTools.FindAdvancedAssetCategory(
		FName(TEXT("TerritoryFramework")));
	if (TerritoryAssetCategory == EAssetTypeCategories::Misc)
	{
		TerritoryAssetCategory = AssetTools.RegisterAdvancedAssetCategory(
			FName(TEXT("TerritoryFramework")),
			LOCTEXT("TerritoryFrameworkAssetCategory", "Territory Framework"));
	}

	auto Register = [this, &AssetTools](
		UClass* AssetClass,
		const FText& Name,
		const FText& Description,
		const FText& SubMenu,
		const FColor& Color)
	{
		TSharedPtr<IAssetTypeActions> Action =
			MakeShared<FTerritoryAssetTypeActions>(
				AssetClass,
				Name,
				Description,
				SubMenu,
				TerritoryAssetCategory,
				Color);
		AssetTools.RegisterAssetTypeActions(Action.ToSharedRef());
		RegisteredAssetTypeActions.Add(MoveTemp(Action));
	};

	const FText WorldMenu = LOCTEXT("TerritoryWorldAssetSubMenu", "World & Hierarchy");
	const FText CombatMenu = LOCTEXT("TerritoryCombatAssetSubMenu", "Combat & Defence");
	const FText EconomyMenu = LOCTEXT("TerritoryEconomyAssetSubMenu", "Economy");
	const FText StealthMenu = LOCTEXT("TerritoryStealthAssetSubMenu", "Stealth & Disguise");
	const FText DiplomacyMenu = LOCTEXT("TerritoryDiplomacyAssetSubMenu", "AI & Diplomacy");
	const FText StoryMenu = LOCTEXT("TerritoryStoryAssetSubMenu", "Story & Quests");
	const FText UpgradeMenu = LOCTEXT("TerritoryUpgradeAssetSubMenu", "Upgrades & Progression");
	const FText CollectionMenu = LOCTEXT("TerritoryCollectibleAssetSubMenu", "Collectibles & Discovery");
	const FText AchievementMenu = LOCTEXT("TerritoryAchievementAssetSubMenu", "Achievements & Milestones");
	const FText RelationshipMenu = LOCTEXT("TerritoryRelationshipAssetSubMenu", "NPC Relationships");
	Register(UTerritoryCinematicLightRigProfile::StaticClass(),
		LOCTEXT("TerritoryLightRigProfileAsset", "Territory Cinematic Light Rig Profile"),
		LOCTEXT("TerritoryLightRigProfileDescription", "Optional character lights for Narrative shots and cutscenes, with a project control panel for authoring the look."),
		StoryMenu, FColor(223, 180, 99));
	Register(UTerritoryDialogueShotPackSpec::StaticClass(),
		LOCTEXT("TerritoryDialogueShotPackSpecAsset", "Territory Studio Shot Pack"),
		LOCTEXT("TerritoryDialogueShotPackSpecDescription", "Designer-authored dialogue shot rows: camera framing, lens, aperture and the dialogue slot each shot installs into. The shot pack tool builds from this asset instead of its built-in table."),
		StoryMenu, FColor(150, 196, 255));
	Register(UTerritoryReplyTimeoutProfile::StaticClass(),
		LOCTEXT("TerritoryReplyTimeoutProfileAsset", "Territory Reply Timeout Profile"),
		LOCTEXT("TerritoryReplyTimeoutProfileDescription", "Server-owned reply countdown policy: how long a player has to answer a dialogue, and which authored silence reply is selected when they do not."),
		StoryMenu, FColor(214, 160, 120));

	Register(
		UTerritoryPlaceDefinition::StaticClass(),
		LOCTEXT("TerritoryPlaceDefinitionAsset", "Territory Place Definition"),
		LOCTEXT("TerritoryPlaceDefinitionDescription",
			"Creates one capturable location, such as a farm, blacksmith, checkpoint, or police station."),
		WorldMenu,
		FColor(50, 184, 159));
	Register(
		UTerritoryDistrictDefinition::StaticClass(),
		LOCTEXT("TerritoryDistrictDefinitionAsset", "Territory District Definition"),
		LOCTEXT("TerritoryDistrictDefinitionDescription",
			"Groups Place Definitions and calculates district control from those places."),
		WorldMenu,
		FColor(45, 156, 191));
	Register(
		UTerritoryCityDefinition::StaticClass(),
		LOCTEXT("TerritoryCityDefinitionAsset", "Territory City Definition"),
		LOCTEXT("TerritoryCityDefinitionDescription",
			"Groups District Definitions and calculates city control from those districts."),
		WorldMenu,
		FColor(55, 123, 181));
	Register(
		UTerritoryCounterAttackProfile::StaticClass(),
		LOCTEXT("TerritoryCounterAttackProfileAsset", "Territory Counter-Attack Profile"),
		LOCTEXT("TerritoryCounterAttackProfileDescription",
			"Configures faction forces, schedules, reinforcement vehicles, difficulty, and recapture behavior."),
		CombatMenu,
		FColor(216, 103, 52));
	Register(
		UTerritoryGuardPostDefinition::StaticClass(),
		LOCTEXT("TerritoryGuardPostDefinitionAsset", "Territory Guard Post Definition"),
		LOCTEXT("TerritoryGuardPostDefinitionDescription",
			"Creates reusable guard capacity, spawn, patrol, and garrison placement settings."),
		CombatMenu,
		FColor(185, 81, 65));
	Register(
		UTerritoryFloorCombatPolicy::StaticClass(),
		LOCTEXT("TerritoryFloorCombatPolicyAsset", "Territory Floor Combat Policy"),
		LOCTEXT("TerritoryFloorCombatPolicyDescription",
			"Decides whether a defender on one floor engages a target on another: any floor, the same floor, or the same floor and its neighbours."),
		CombatMenu,
		FColor(165, 94, 120));
	Register(
		UTerritoryProductionProfile::StaticClass(),
		LOCTEXT("TerritoryProductionProfileAsset", "Territory Production Profile"),
		LOCTEXT("TerritoryProductionProfileDescription",
			"Defines money or Narrative Item production, required inputs, cycle timing, and ownership gates."),
		EconomyMenu,
		FColor(213, 174, 62));
	Register(
		UTerritoryStealthProfile::StaticClass(),
		LOCTEXT("TerritoryStealthProfileAsset", "Territory Stealth Profile"),
		LOCTEXT("TerritoryStealthProfileDescription",
			"Defines detection, exposure, suspicious actions, gunfire, and stealth-breaking rules."),
		StealthMenu,
		FColor(116, 105, 190));
	Register(
		UTerritoryUpgradeDefinition::StaticClass(),
		LOCTEXT("TerritoryUpgradeDefinitionAsset", "Territory Upgrade Definition"),
		LOCTEXT("TerritoryUpgradeDefinitionDescription",
			"Per-tier Place upgrade recipe: faction perk gate, instanced Narrative requirements, currency/items/quest-condition/free cost routes, and OnUpgraded events."),
		UpgradeMenu,
		FColor(84, 160, 120));
	Register(
		UTerritoryUpgradeBalanceProfile::StaticClass(),
		LOCTEXT("TerritoryUpgradeBalanceProfileAsset", "Territory Upgrade Balance Profile"),
		LOCTEXT("TerritoryUpgradeBalanceProfileDescription",
			"Deterministic AI catch-up: target faction tier = player tier + offset, optional automatic AI Place upgrades, and the server evaluation interval."),
		UpgradeMenu,
		FColor(120, 132, 88));
	Register(
		UTerritoryGuardPerceptionProfile::StaticClass(),
		LOCTEXT("TerritoryGuardPerceptionProfileAsset", "Territory Guard Perception Profile"),
		LOCTEXT("TerritoryGuardPerceptionProfileDescription",
			"Guard quality tier: sight radius, peripheral angle, sight/hearing/damage memory time and hearing range, applied to Narrative's AI Perception per guard."),
		StealthMenu,
		FColor(124, 140, 214));
	Register(
		UTerritoryNoiseProfile::StaticClass(),
		LOCTEXT("TerritoryNoiseProfileAsset", "Territory Noise Profile"),
		LOCTEXT("TerritoryNoiseProfileDescription",
			"Shared loudness, range and stimulus tag for distractions, weapons and scripted noises, so every sound source reads from one authored recipe."),
		StealthMenu,
		FColor(96, 178, 170));
	Register(
		UTerritoryDisguiseProfile::StaticClass(),
		LOCTEXT("TerritoryDisguiseProfileAsset", "Territory Disguise Profile"),
		LOCTEXT("TerritoryDisguiseProfileDescription",
			"Defines which faction a disguise represents and how suspicion can expose the player."),
		StealthMenu,
		FColor(148, 96, 184));
	Register(
		UTerritoryDiplomacyDialogueProfile::StaticClass(),
		LOCTEXT("TerritoryDiplomacyDialogueProfileAsset", "Territory Diplomacy Dialogue Profile"),
		LOCTEXT("TerritoryDiplomacyDialogueProfileDescription",
			"Selects friendly, neutral, suspicious, and hostile dialogue from the current faction relationship."),
		DiplomacyMenu,
		FColor(191, 88, 141));
	Register(
		UTerritoryQuestCascadeRecipe::StaticClass(),
		LOCTEXT("TerritoryQuestCascadeRecipeAsset", "Territory Quest Cascade Recipe"),
		LOCTEXT("TerritoryQuestCascadeRecipeDescription",
			"Builds a normal Narrative Quest from reusable states, route conditions, tasks, events, dialogue settings, and alternative endings."),
		StoryMenu,
		FColor(78, 171, 204));
	Register(UTerritorySituationProfile::StaticClass(),
		LOCTEXT("TerritorySituationProfileAsset", "Territory Situation Profile"),
		LOCTEXT("TerritorySituationProfileDescription", "Binds a Place and requesting faction for shared diplomacy, retake, holdings and defence dialogue conditions."),
		StoryMenu, FColor(78, 171, 204));
	Register(UTerritoryDialogueRecipe::StaticClass(),
		LOCTEXT("TerritoryDialogueRecipeAsset", "Territory Conditional Dialogue Recipe"),
		LOCTEXT("TerritoryDialogueRecipeDescription", "Authors conditional dialogue nodes that generate an editable Narrative Dialogue Blueprint, including two-role ambient meetings."),
		StoryMenu, FColor(78, 171, 204));
	Register(UTerritoryConversationProfile::StaticClass(),
		LOCTEXT("TerritoryConversationProfileAsset", "Territory Conversation Profile"),
		LOCTEXT("TerritoryConversationProfileDescription", "Configures a two-guard ambient dialogue, recruitment tags, meeting distances and bounded session timing."),
		StoryMenu, FColor(78, 171, 204));
	Register(
		UTerritoryCollectibleDefinition::StaticClass(),
		LOCTEXT("TerritoryCollectibleDefinitionAsset", "Territory Collectible"),
		LOCTEXT("TerritoryCollectibleDefinitionDescription",
			"One discoverable item or secret: its identity tag, what the Dossier calls it, and the icon and description it shows after a player finds it."),
		CollectionMenu,
		FColor(206, 158, 86));
	Register(
		UTerritoryCollectibleSet::StaticClass(),
		LOCTEXT("TerritoryCollectibleSetAsset", "Territory Collectible Set"),
		LOCTEXT("TerritoryCollectibleSetDescription",
			"The campaign's completion list: which authored collectibles the Dossier counts, so \"found 7 of 24\" is a real number rather than a guess."),
		CollectionMenu,
		FColor(186, 138, 76));
	Register(
		UTerritoryAchievementDefinition::StaticClass(),
		LOCTEXT("TerritoryAchievementAsset", "Territory Achievement"),
		LOCTEXT("TerritoryAchievementDescription",
			"One milestone: its identity tag, the evidence a campaign must already have recorded, and what the Dossier shows once it unlocks."),
		AchievementMenu,
		FColor(214, 176, 96));
	Register(
		UTerritoryAchievementSet::StaticClass(),
		LOCTEXT("TerritoryAchievementSetAsset", "Territory Achievement Set"),
		LOCTEXT("TerritoryAchievementSetDescription",
			"The campaign's milestone list: which authored achievements the Dossier counts, so \"12 of 30\" is a real number rather than whatever happens to be unlocked."),
		AchievementMenu,
		FColor(196, 158, 84));
	Register(
		UTerritorySubjectDefinition::StaticClass(),
		LOCTEXT("TerritorySubjectAsset", "Territory Subject"),
		LOCTEXT("TerritorySubjectDescription",
			"One person the campaign remembers: the stable id the dialogue choices write, plus the name, role and portrait a page shows for them."),
		RelationshipMenu,
		FColor(206, 148, 108));
	Register(
		UTerritorySubjectRegistry::StaticClass(),
		LOCTEXT("TerritorySubjectRegistryAsset", "Territory Subject Registry"),
		LOCTEXT("TerritorySubjectRegistryDescription",
			"The campaign's list of known people, so the Dossier prints \"Captain Riaz\" instead of an id. Authoring a registry is optional: without one, ids are shown."),
		RelationshipMenu,
		FColor(186, 132, 96));
	Register(
		UTerritoryRelationshipConsequenceSet::StaticClass(),
		LOCTEXT("TerritoryRelationshipConsequenceAsset", "Relationship Consequence Set"),
		LOCTEXT("TerritoryRelationshipConsequenceDescription",
			"What a relationship band means for the player, written per band. This is content, not a rules engine: the Dossier prints these lines and gameplay systems stay off."),
		RelationshipMenu,
		FColor(198, 160, 118));
}

void FTerritoryFrameworkEditorModule::UnregisterTerritoryAssetTypes()
{
	if (FModuleManager::Get().IsModuleLoaded(TEXT("AssetTools")))
	{
		IAssetTools& AssetTools =
			FModuleManager::GetModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		for (const TSharedPtr<IAssetTypeActions>& Action : RegisteredAssetTypeActions)
		{
			if (Action.IsValid())
			{
				AssetTools.UnregisterAssetTypeActions(Action.ToSharedRef());
			}
		}
	}
	RegisteredAssetTypeActions.Reset();
	TerritoryAssetCategory = EAssetTypeCategories::Misc;
}

void FTerritoryFrameworkEditorModule::MigrateFactionSignatureVehiclesForLoadedLevel()
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World || World->IsGameWorld())
	{
		UE_LOG(LogTemp, Error,
			TEXT("[TerritoryVehicleMigration] Load a non-PIE editor level first."));
		return;
	}

	int32 UpdatedForces = 0;
	TSet<UTerritoryCounterAttackProfile*> VisitedProfiles;
	for (TActorIterator<ATerritoryVolume> It(World); It; ++It)
	{
		ATerritoryVolume* Territory = *It;
		UTerritoryCounterAttackProfile* Profile = IsValid(Territory)
			? Territory->GetCounterAttackProfile() : nullptr;
		if (!IsValid(Profile) || VisitedProfiles.Contains(Profile)) continue;
		VisitedProfiles.Add(Profile);

		TSoftClassPtr<ANarrativeVehicleBase> ApproachFallback;
		for (const FTerritoryAssaultApproach& Approach :
			Territory->GetCounterAttackApproaches())
		{
			if (Approach.bEnabled
				&& Approach.EntryType == ETerritoryAssaultEntryType::NarrativeVehicle
				&& !Approach.VehicleClass.IsNull())
			{
				ApproachFallback = Approach.VehicleClass;
				break;
			}
		}
		if (ApproachFallback.IsNull()) continue;

		for (FTerritoryFactionAssaultConfig& Force : Profile->FactionForces)
		{
			if (!Force.Faction.IsValid() || !Force.SignatureVehicleClass.IsNull()) continue;
			Profile->Modify();
			Force.SignatureVehicleClass = ApproachFallback;
			Profile->MarkPackageDirty();
			++UpdatedForces;
			UE_LOG(LogTemp, Display,
				TEXT("[TerritoryVehicleMigration] %s now uses %s as the signature car in %s."),
				*Force.Faction.ToString(), *ApproachFallback.ToString(),
				*Profile->GetPathName());
		}
	}

	UE_LOG(LogTemp, Display,
		TEXT("[TerritoryVehicleMigration] Updated %d faction force(s) in %d profile(s). Review the cars, then Save All."),
		UpdatedForces, VisitedProfiles.Num());
}

void FTerritoryFrameworkEditorModule::NormalizeClaimedDiplomacyForLoadedLevel()
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World || World->IsGameWorld())
	{
		UE_LOG(LogTemp, Error,
			TEXT("[TerritoryDiplomacyMigration] Load a non-PIE editor level first."));
		return;
	}

	int32 UpdatedEvents = 0;
	TSet<UTerritoryDefinition*> VisitedDefinitions;
	for (TActorIterator<ATerritoryVolume> It(World); It; ++It)
	{
		ATerritoryVolume* Territory = *It;
		if (!IsValid(Territory)) continue;

		// Runtime State Configs are deliberately transient clones. Migrate the
		// authoritative Definition template so the correction survives reload,
		// then rebuild the actor clone below.
		UTerritoryDefinition* Definition = Territory->GetTerritoryDefinition();
		if (!IsValid(Definition) || VisitedDefinitions.Contains(Definition)) continue;
		VisitedDefinitions.Add(Definition);

		FTerritoryStateConfig* ClaimedConfig =
			Definition->StateConfigs.Find(ETerritoryState::Claimed);
		if (!ClaimedConfig) continue;

		// A Claimed row which launches a physical retaliation must keep the exact
		// owner/opponent pair at War through admission and deployment. A generic
		// Claimed row may instead clean the completed contest back to Neutral.
		// Derive that policy from the authored row instead of blindly normalizing
		// every captured Place to peace (which configured its Wave out of existence).
		const bool bSchedulesEnemyWave = ClaimedConfig->EntryEvents.ContainsByPredicate(
			[](const UNarrativeEvent* Event)
			{
				return Event && Event->IsA<UTerritoryScheduleEnemyWaveEvent>();
			});
		const EDiplomacyState DesiredClaimedState = bSchedulesEnemyWave
			? EDiplomacyState::War : EDiplomacyState::None;
		const bool bApplyOnFreshInitialState = !bSchedulesEnemyWave;

		// Older Place assets sometimes retained the Contested=War rule but lost
		// the matching owner/opponent Claimed relationship event. Repair that pair
		// only when the author has clearly opted into state-driven diplomacy.
		UTerritorySetDiplomacyEvent* ExistingClaimedDiplomacy = nullptr;
		for (const TObjectPtr<UNarrativeEvent>& Event : ClaimedConfig->EntryEvents)
		{
			if (UTerritorySetDiplomacyEvent* Typed =
				Cast<UTerritorySetDiplomacyEvent>(Event))
			{
				ExistingClaimedDiplomacy = Typed;
				break;
			}
		}
		const UTerritorySetDiplomacyEvent* ContestedWarTemplate = nullptr;
		if (const FTerritoryStateConfig* ContestedConfig =
			Definition->StateConfigs.Find(ETerritoryState::Contested))
		{
			for (const TObjectPtr<UNarrativeEvent>& Event : ContestedConfig->EntryEvents)
			{
				const UTerritorySetDiplomacyEvent* Typed =
					Cast<UTerritorySetDiplomacyEvent>(Event);
				if (Typed && Typed->NewState == EDiplomacyState::War)
				{
					ContestedWarTemplate = Typed;
					break;
				}
			}
		}
		if (!ExistingClaimedDiplomacy && ContestedWarTemplate)
		{
			Definition->Modify();
			UTerritorySetDiplomacyEvent* RelationshipEvent =
				NewObject<UTerritorySetDiplomacyEvent>(Definition, NAME_None,
					RF_Transactional);
			RelationshipEvent->FactionASource =
				ETerritoryDiplomacyFactionSource::CurrentOwningFaction;
			RelationshipEvent->FactionBSource =
				ETerritoryDiplomacyFactionSource::TransitionOpposingFaction;
			RelationshipEvent->FactionA = ContestedWarTemplate->FactionA;
			RelationshipEvent->FactionB = ContestedWarTemplate->FactionB;
			RelationshipEvent->NewState = DesiredClaimedState;
			RelationshipEvent->bApplyWhenStateStartsActive =
				bApplyOnFreshInitialState;
			RelationshipEvent->bRequireContainingTerritoryOwner = true;
			RelationshipEvent->bPreserveOtherActiveTerritoryWars = true;
			// War must be established before a same-row Wave evaluates diplomacy.
			ClaimedConfig->EntryEvents.Insert(RelationshipEvent, 0);
			Definition->MarkPackageDirty();
			++UpdatedEvents;
			ExistingClaimedDiplomacy = RelationshipEvent;
		}

		for (const TObjectPtr<UNarrativeEvent>& EntryEvent :
			ClaimedConfig->EntryEvents)
		{
			UTerritorySetDiplomacyEvent* DiplomacyEvent =
				Cast<UTerritorySetDiplomacyEvent>(EntryEvent);
			if (!DiplomacyEvent
				|| DiplomacyEvent->FactionASource !=
					ETerritoryDiplomacyFactionSource::CurrentOwningFaction
				|| DiplomacyEvent->FactionBSource !=
					ETerritoryDiplomacyFactionSource::TransitionOpposingFaction)
			{
				continue;
			}

			const bool bNeedsMigration =
				DiplomacyEvent->NewState != DesiredClaimedState
				|| DiplomacyEvent->bApplyWhenStateStartsActive
					!= bApplyOnFreshInitialState
				|| !DiplomacyEvent->bRequireContainingTerritoryOwner
				|| !DiplomacyEvent->bPreserveOtherActiveTerritoryWars;
			if (bNeedsMigration)
			{
				Definition->Modify();
				DiplomacyEvent->Modify();
				DiplomacyEvent->NewState = DesiredClaimedState;
				DiplomacyEvent->bApplyWhenStateStartsActive =
					bApplyOnFreshInitialState;
				DiplomacyEvent->bRequireContainingTerritoryOwner = true;
				DiplomacyEvent->bPreserveOtherActiveTerritoryWars = true;
				Definition->MarkPackageDirty();
				++UpdatedEvents;
			}

			if (bSchedulesEnemyWave)
			{
				const int32 DiplomacyIndex =
					ClaimedConfig->EntryEvents.IndexOfByKey(DiplomacyEvent);
				const int32 FirstWaveIndex = ClaimedConfig->EntryEvents.IndexOfByPredicate(
					[](const UNarrativeEvent* Event)
					{
						return Event && Event->IsA<UTerritoryScheduleEnemyWaveEvent>();
					});
				if (DiplomacyIndex != INDEX_NONE && FirstWaveIndex != INDEX_NONE
					&& DiplomacyIndex > FirstWaveIndex)
				{
					Definition->Modify();
					ClaimedConfig->EntryEvents.RemoveAt(DiplomacyIndex);
					ClaimedConfig->EntryEvents.Insert(DiplomacyEvent, FirstWaveIndex);
					Definition->MarkPackageDirty();
					++UpdatedEvents;
				}
			}
		}
	}

	if (UpdatedEvents > 0)
	{
		for (TActorIterator<ATerritoryVolume> It(World); It; ++It)
		{
			if (IsValid(*It) && VisitedDefinitions.Contains((*It)->GetTerritoryDefinition()))
			{
				(*It)->ApplyTerritoryDefinition();
			}
		}
	}
	UE_LOG(LogTemp, Display,
		TEXT("[TerritoryDiplomacyMigration] Normalized %d owner-relative Claimed diplomacy event template(s) in %s. Wave rows keep War and run it first; non-Wave rows clean up to Neutral. Save All to persist the changed Territory Definitions."),
		UpdatedEvents, *World->GetName());
}

void FTerritoryFrameworkEditorModule::EnsureVehicleRoadsForLoadedLevel()
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World || World->IsGameWorld())
	{
		UE_LOG(LogTemp, Error,
			TEXT("[TerritoryRoadSetup] Load a non-PIE editor level first."));
		return;
	}

	int32 Attempted = 0;
	int32 Succeeded = 0;
	for (TActorIterator<ATerritoryVolume> It(World); It; ++It)
	{
		ATerritoryVolume* Territory = *It;
		if (!IsValid(Territory)) continue;
		for (const FTerritoryAssaultApproach& Approach :
			Territory->GetCounterAttackApproaches())
		{
			if (!Approach.bEnabled || Approach.EntryType !=
				ETerritoryAssaultEntryType::NarrativeVehicle)
			{
				continue;
			}
			++Attempted;
			FText Failure;
			if (UTerritoryDefinitionEditorLibrary::EnsureStraightVehicleApproachRoad(
				Territory, Approach.ApproachID, Failure))
			{
				++Succeeded;
			}
			else
			{
				UE_LOG(LogTemp, Error,
					TEXT("[TerritoryRoadSetup] %s / %s failed: %s"),
					*Territory->GetTerritoryTag().ToString(),
					*Approach.ApproachID.ToString(), *Failure.ToString());
			}
		}
	}

	FBox CombinedRoadBounds(ForceInit);
	TArray<ATerritoryRoadGuide*> RoadGuides;
	for (TActorIterator<ATerritoryRoadGuide> It(World); It; ++It)
	{
		if (!IsValid(*It)) continue;
		RoadGuides.Add(*It);
		CombinedRoadBounds += It->GetComponentsBoundingBox(true);
	}
	if (CombinedRoadBounds.IsValid)
	{
		CombinedRoadBounds = CombinedRoadBounds.ExpandBy(
			FVector(2500.f, 2500.f, 1500.f));
	}

	const UTerritoryDeveloperSettings* Settings =
		GetDefault<UTerritoryDeveloperSettings>();
	TArray<AQuestRoadControls*> TrafficControllers;
	for (TActorIterator<AQuestRoadControls> It(World); It; ++It)
	{
		if (IsValid(*It)) TrafficControllers.Add(*It);
	}
	if (TrafficControllers.IsEmpty() && Settings)
	{
		UClass* ControlsClass =
			Settings->RoadTrafficControlsBlueprintClass.LoadSynchronous();
		if (ControlsClass && ControlsClass->IsChildOf(
			ATerritoryRoadTrafficControls::StaticClass()))
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.OverrideLevel = World->PersistentLevel;
			SpawnParams.ObjectFlags = RF_Transactional;
			if (AQuestRoadControls* Controls = World->SpawnActor<AQuestRoadControls>(
				ControlsClass, FTransform::Identity, SpawnParams))
			{
				Controls->SetActorLabel(TEXT("Territory Mission Traffic Controls"));
				TrafficControllers.Add(Controls);
			}
		}
		else
		{
			UE_LOG(LogTemp, Error,
				TEXT("[TerritoryRoadSetup] Create and configure BP_TerritoryRoadTrafficControls as a Blueprint child of TerritoryRoadTrafficControls."));
		}
	}

	TArray<AMassVehicleSpawner*> TrafficSpawners;
	for (TActorIterator<AMassVehicleSpawner> It(World); It; ++It)
	{
		if (IsValid(*It)) TrafficSpawners.Add(*It);
	}
	if (TrafficSpawners.IsEmpty() && Settings)
	{
		UClass* SpawnerClass =
			Settings->RoadTrafficSpawnerBlueprintClass.LoadSynchronous();
		if (SpawnerClass && SpawnerClass->IsChildOf(
			AMassVehicleSpawner::StaticClass()))
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.OverrideLevel = World->PersistentLevel;
			SpawnParams.ObjectFlags = RF_Transactional;
			if (AMassVehicleSpawner* Spawner = World->SpawnActor<AMassVehicleSpawner>(
				SpawnerClass, FTransform::Identity, SpawnParams))
			{
				Spawner->SetActorLabel(TEXT("Territory Mission Traffic Spawner"));
				TrafficSpawners.Add(Spawner);
			}
		}
		else
		{
			UE_LOG(LogTemp, Error,
				TEXT("[TerritoryRoadSetup] Create and configure BP_TerritoryRoadTrafficSpawner as a Blueprint child of Narrative MassVehicleSpawner."));
		}
	}
	if (TrafficSpawners.Num() == 1 && Settings)
	{
		AMassVehicleSpawner* Spawner = TrafficSpawners[0];
		Spawner->Modify();
		if (RepairMassVehicleSpawnGeneratorOwnership(Spawner))
		{
			UE_LOG(LogTemp, Display,
				TEXT("[TerritoryRoadSetup] Re-owned Narrative's Mass spawn generator to the placed traffic spawner so the level can save safely."));
		}
		if (FArrayProperty* EntityTypesProperty = FindFProperty<FArrayProperty>(
			Spawner->GetClass(), TEXT("EntityTypes")))
		{
			FScriptArrayHelper EntityTypes(EntityTypesProperty,
				EntityTypesProperty->ContainerPtrToValuePtr<void>(Spawner));
			EntityTypes.EmptyValues();
			const int32 NewIndex = EntityTypes.AddValue();
			if (FMassSpawnedEntityType* Type = reinterpret_cast<FMassSpawnedEntityType*>(
				EntityTypes.GetRawPtr(NewIndex)))
			{
				Type->EntityConfig = Settings->DefaultRoadTrafficEntityConfig;
				Type->Proportion = 1.f;
			}
		}
		if (FIntProperty* CountProperty = FindFProperty<FIntProperty>(
			Spawner->GetClass(), TEXT("Count")))
		{
			CountProperty->SetPropertyValue_InContainer(Spawner, 0);
		}
		if (FBoolProperty* AutoSpawnProperty = FindFProperty<FBoolProperty>(
			Spawner->GetClass(), TEXT("bAutoSpawnOnBeginPlay")))
		{
			AutoSpawnProperty->SetPropertyValue_InContainer(Spawner, false);
		}
		Spawner->MarkPackageDirty();
	}

	if (TrafficControllers.Num() == 1)
	{
		if (ATerritoryRoadTrafficControls* TerritoryControls =
			Cast<ATerritoryRoadTrafficControls>(TrafficControllers[0]);
			TerritoryControls && CombinedRoadBounds.IsValid)
		{
			TerritoryControls->Modify();
			TerritoryControls->SetMissionTrafficWorldBounds(CombinedRoadBounds);
		}
		for (ATerritoryRoadGuide* Guide : RoadGuides)
		{
			Guide->Modify();
			Guide->NarrativeTrafficControls = TrafficControllers[0];
			Guide->MarkPackageDirty();
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning,
			TEXT("[TerritoryRoadSetup] Found %d QuestRoadControls actors. Narrative traffic linking requires exactly one shared world controller; road splines were still created."),
			TrafficControllers.Num());
	}

	World->MarkPackageDirty();
	UE_LOG(LogTemp, Display,
		TEXT("[TerritoryRoadSetup] Completed %d/%d Narrative vehicle roads in %s with %d shared traffic controller(s) and %d Mass traffic spawner(s). Save the level and build ZoneGraph."),
		Succeeded, Attempted, *World->GetName(), TrafficControllers.Num(),
		TrafficSpawners.Num());
}

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FTerritoryFrameworkEditorModule, TerritoryFrameworkEditor)
