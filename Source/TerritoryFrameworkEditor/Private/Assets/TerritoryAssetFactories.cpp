#include "Assets/TerritoryAssetFactories.h"

#include "AI/TerritoryDiplomacyDialogue.h"
#include "Cinematics/TerritoryCinematicLightRig.h"
#include "Cinematics/TerritoryDialogueShotPackSpec.h"
#include "Tales/TerritoryReplyTimeoutProfile.h"
#include "AssetToolsModule.h"
#include "Combat/TerritoryCounterAttackProfile.h"
#include "Combat/TerritoryFloorCombatPolicy.h"
#include "Combat/TerritoryAssaultCharacter.h"
#include "Core/TerritoryDefinition.h"
#include "Core/TerritoryCollectibleDefinition.h"
#include "Core/TerritoryAchievementDefinition.h"
#include "Core/TerritorySubjectDefinition.h"
#include "UI/TerritoryRelationshipConsequenceSet.h"
#include "Core/TerritoryFloorVolume.h"
#include "Core/TerritoryDisguiseProfile.h"
#include "Core/TerritoryGuardCharacter.h"
#include "Core/TerritoryGuardPerceptionProfile.h"
#include "Core/TerritoryNoiseProfile.h"
#include "Core/TerritoryGuardPostDefinition.h"
#include "Core/TerritoryGuardSpawnPoint.h"
#include "Core/TerritoryHierarchy.h"
#include "Core/TerritoryStealthProfile.h"
#include "Core/TerritoryUpgradeDefinition.h"
#include "Core/TerritoryWorldState.h"
#include "Engine/Blueprint.h"
#include "Engine/DataAsset.h"
#include "Economy/TerritoryProductionProfile.h"
#include "IAssetTools.h"
#include "Interaction/TerritoryCapturePoint.h"
#include "Interaction/TerritoryDistrictManagementPoint.h"
#include "Interaction/TerritoryStoryOwnerSpawner.h"
#include "Navigation/TerritoryRoadGuide.h"
#include "Tales/TerritoryQuestCascadeRecipe.h"
#include "Tales/TerritorySituationCondition.h"
#include "Tales/TerritoryDialogueRecipe.h"
#include "Social/TerritoryConversationProfile.h"
#include "Social/TerritoryConversationMeetingPoint.h"

#define LOCTEXT_NAMESPACE "TerritoryAssetFactories"

UTerritoryAssetFactoryBase::UTerritoryAssetFactoryBase()
{
	bCreateNew = true;
	bEditAfterNew = true;
}

void UTerritoryAssetFactoryBase::InitializeFor(UClass* AssetClass)
{
	SupportedClass = AssetClass;
}

UObject* UTerritoryAssetFactoryBase::FactoryCreateNew(
	UClass* Class,
	UObject* InParent,
	FName Name,
	EObjectFlags Flags,
	UObject* Context,
	FFeedbackContext* Warn)
{
	UClass* ClassToCreate = SupportedClass;
	if (!ClassToCreate || Class != ClassToCreate || !ClassToCreate->IsChildOf<UDataAsset>()
		|| ClassToCreate->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
	{
		return nullptr;
	}

	return NewObject<UObject>(
		InParent,
		ClassToCreate,
		Name,
		Flags | RF_Transactional);
}

UTerritoryPlaceDefinitionFactory::UTerritoryPlaceDefinitionFactory()
{
	InitializeFor(UTerritoryPlaceDefinition::StaticClass());
}

UTerritoryCinematicLightRigProfileFactory::UTerritoryCinematicLightRigProfileFactory()
{
	InitializeFor(UTerritoryCinematicLightRigProfile::StaticClass());
}

UTerritoryDistrictDefinitionFactory::UTerritoryDistrictDefinitionFactory()
{
	InitializeFor(UTerritoryDistrictDefinition::StaticClass());
}

UTerritoryCityDefinitionFactory::UTerritoryCityDefinitionFactory()
{
	InitializeFor(UTerritoryCityDefinition::StaticClass());
}

UTerritoryCounterAttackProfileFactory::UTerritoryCounterAttackProfileFactory()
{
	InitializeFor(UTerritoryCounterAttackProfile::StaticClass());
}

UTerritoryGuardPostDefinitionFactory::UTerritoryGuardPostDefinitionFactory()
{
	InitializeFor(UTerritoryGuardPostDefinition::StaticClass());
}

UTerritoryFloorCombatPolicyFactory::UTerritoryFloorCombatPolicyFactory()
{
	InitializeFor(UTerritoryFloorCombatPolicy::StaticClass());
}

UTerritoryProductionProfileFactory::UTerritoryProductionProfileFactory()
{
	InitializeFor(UTerritoryProductionProfile::StaticClass());
}

UTerritoryStealthProfileFactory::UTerritoryStealthProfileFactory()
{
	InitializeFor(UTerritoryStealthProfile::StaticClass());
}

UTerritoryGuardPerceptionProfileFactory::UTerritoryGuardPerceptionProfileFactory()
{
	InitializeFor(UTerritoryGuardPerceptionProfile::StaticClass());
}

UTerritoryNoiseProfileFactory::UTerritoryNoiseProfileFactory()
{
	InitializeFor(UTerritoryNoiseProfile::StaticClass());
}

UTerritoryDisguiseProfileFactory::UTerritoryDisguiseProfileFactory()
{
	InitializeFor(UTerritoryDisguiseProfile::StaticClass());
}

UTerritoryDiplomacyDialogueProfileFactory::UTerritoryDiplomacyDialogueProfileFactory()
{
	InitializeFor(UTerritoryDiplomacyDialogueProfile::StaticClass());
}

UTerritoryUpgradeDefinitionFactory::UTerritoryUpgradeDefinitionFactory()
{
	InitializeFor(UTerritoryUpgradeDefinition::StaticClass());
}

UTerritoryUpgradeBalanceProfileFactory::UTerritoryUpgradeBalanceProfileFactory()
{
	InitializeFor(UTerritoryUpgradeBalanceProfile::StaticClass());
}

UTerritoryCollectibleDefinitionFactory::UTerritoryCollectibleDefinitionFactory()
{
	InitializeFor(UTerritoryCollectibleDefinition::StaticClass());
}

UTerritoryCollectibleSetFactory::UTerritoryCollectibleSetFactory()
{
	InitializeFor(UTerritoryCollectibleSet::StaticClass());
}

UTerritoryAchievementDefinitionFactory::UTerritoryAchievementDefinitionFactory()
{
	InitializeFor(UTerritoryAchievementDefinition::StaticClass());
}

UTerritoryAchievementSetFactory::UTerritoryAchievementSetFactory()
{
	InitializeFor(UTerritoryAchievementSet::StaticClass());
}

UTerritorySubjectDefinitionFactory::UTerritorySubjectDefinitionFactory()
{
	InitializeFor(UTerritorySubjectDefinition::StaticClass());
}

UTerritorySubjectRegistryFactory::UTerritorySubjectRegistryFactory()
{
	InitializeFor(UTerritorySubjectRegistry::StaticClass());
}

UTerritoryRelationshipConsequenceSetFactory::UTerritoryRelationshipConsequenceSetFactory()
{
	InitializeFor(UTerritoryRelationshipConsequenceSet::StaticClass());
}

UTerritoryQuestCascadeRecipeFactory::UTerritoryQuestCascadeRecipeFactory()
{
	InitializeFor(UTerritoryQuestCascadeRecipe::StaticClass());
}

UTerritorySituationProfileFactory::UTerritorySituationProfileFactory()
{
	InitializeFor(UTerritorySituationProfile::StaticClass());
}

UTerritoryDialogueRecipeFactory::UTerritoryDialogueRecipeFactory()
{
	InitializeFor(UTerritoryDialogueRecipe::StaticClass());
}

UTerritoryConversationProfileFactory::UTerritoryConversationProfileFactory()
{
	InitializeFor(UTerritoryConversationProfile::StaticClass());
}

UTerritoryDialogueShotPackSpecFactory::UTerritoryDialogueShotPackSpecFactory()
{
	InitializeFor(UTerritoryDialogueShotPackSpec::StaticClass());
}

UTerritoryReplyTimeoutProfileFactory::UTerritoryReplyTimeoutProfileFactory()
{
	InitializeFor(UTerritoryReplyTimeoutProfile::StaticClass());
}

FString UTerritoryQuestCascadeRecipeFactory::GetDefaultNewAssetName() const
{
	return TEXT("DA_QC_NewMission");
}

UTerritoryBlueprintFactoryBase::UTerritoryBlueprintFactoryBase()
{
	bCreateNew = true;
	bEditAfterNew = true;
	bSkipClassPicker = true;
	SupportedClass = UBlueprint::StaticClass();
}

void UTerritoryBlueprintFactoryBase::InitializeBlueprintFor(
	UClass* InParentClass,
	FText InDisplayName,
	FText InToolTip,
	FText InSubMenu)
{
	ParentClass = InParentClass;
	FactoryDisplayName = MoveTemp(InDisplayName);
	FactoryToolTip = MoveTemp(InToolTip);
	FactorySubMenus.Reset();
	FactorySubMenus.Add(MoveTemp(InSubMenu));
}

FText UTerritoryBlueprintFactoryBase::GetDisplayName() const
{
	return FactoryDisplayName;
}

uint32 UTerritoryBlueprintFactoryBase::GetMenuCategories() const
{
	IAssetTools& AssetTools =
		FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	return AssetTools.FindAdvancedAssetCategory(FName(TEXT("TerritoryFramework")));
}

const TArray<FText>& UTerritoryBlueprintFactoryBase::GetMenuCategorySubMenus() const
{
	return FactorySubMenus;
}

FText UTerritoryBlueprintFactoryBase::GetToolTip() const
{
	return FactoryToolTip;
}

UTerritoryPlaceActorBlueprintFactory::UTerritoryPlaceActorBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryProperty::StaticClass(),
		LOCTEXT("TerritoryPlaceActorBlueprint", "Territory Place Actor Blueprint"),
		LOCTEXT("TerritoryPlaceActorBlueprintTip",
			"Creates the level actor for one Place. Assign a Territory Place Definition; do not duplicate settings on the actor."),
		LOCTEXT("TerritoryWorldActorSubMenu", "World Actors"));
}

UTerritoryDistrictActorBlueprintFactory::UTerritoryDistrictActorBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryDistrict::StaticClass(),
		LOCTEXT("TerritoryDistrictActorBlueprint", "Territory District Actor Blueprint"),
		LOCTEXT("TerritoryDistrictActorBlueprintTip",
			"Creates the level actor for a District whose control is calculated from its Places."),
		LOCTEXT("TerritoryWorldActorSubMenu", "World Actors"));
}

UTerritoryCityActorBlueprintFactory::UTerritoryCityActorBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryCity::StaticClass(),
		LOCTEXT("TerritoryCityActorBlueprint", "Territory City Actor Blueprint"),
		LOCTEXT("TerritoryCityActorBlueprintTip",
			"Creates the level actor for a City whose control is calculated from its Districts."),
		LOCTEXT("TerritoryWorldActorSubMenu", "World Actors"));
}

UTerritoryWorldStateBlueprintFactory::UTerritoryWorldStateBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryWorldState::StaticClass(),
		LOCTEXT("TerritoryWorldStateBlueprint", "Territory World State Blueprint"),
		LOCTEXT("TerritoryWorldStateBlueprintTip",
			"Creates the single replicated Narrative-save-compatible World State actor for economy, diplomacy, production, capture summaries, and World Partition continuity. Place exactly one in the persistent level."),
		LOCTEXT("TerritoryWorldActorSubMenu", "World Actors"));
}

UTerritoryCapturePointBlueprintFactory::UTerritoryCapturePointBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryCapturePoint::StaticClass(),
		LOCTEXT("TerritoryCapturePointBlueprint", "Territory Capture Point Blueprint"),
		LOCTEXT("TerritoryCapturePointBlueprintTip",
			"Creates the optional physical capture-zone actor used by multiplayer or hold-the-zone capture."),
		LOCTEXT("TerritoryInteractionActorSubMenu", "Interaction & Navigation Actors"));
}

UTerritoryGuardSpawnPointBlueprintFactory::UTerritoryGuardSpawnPointBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryGuardSpawnPoint::StaticClass(),
		LOCTEXT("TerritoryGuardSpawnPointBlueprint", "Territory Guard Spawn Point Blueprint"),
		LOCTEXT("TerritoryGuardSpawnPointBlueprintTip",
			"Creates a definition-bound spawn and patrol slot for defenders or counterattack staging."),
		LOCTEXT("TerritoryCombatActorSubMenu", "Guard & Combat Actors"));
}

UTerritoryFloorVolumeBlueprintFactory::UTerritoryFloorVolumeBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryFloorVolume::StaticClass(),
		LOCTEXT("TerritoryFloorVolumeBlueprint", "Territory Floor Volume Blueprint"),
		LOCTEXT("TerritoryFloorVolumeBlueprintTip",
			"Creates floor geometry. Place the box inside a Place and use Detect & Sync Floors to bind it and assign contained posts. Quotas and events stay in the Place Definition."),
		LOCTEXT("TerritoryWorldActorSubMenu", "World Actors"));
}

UTerritoryConversationMeetingPointBlueprintFactory::UTerritoryConversationMeetingPointBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryConversationMeetingPoint::StaticClass(),
		LOCTEXT("TerritoryConversationMeetingPointBlueprint", "Territory Conversation Meeting Point Blueprint"),
		LOCTEXT("TerritoryConversationMeetingPointBlueprintTip",
			"Creates a Place-bound two-guard meeting point. Assign a Conversation Profile and explicitly supply the listening player's Tales component when starting the meeting."),
		LOCTEXT("TerritoryInteractionActorSubMenu", "Interaction & Navigation Actors"));
}

UTerritoryStoryOwnerSpawnerBlueprintFactory::UTerritoryStoryOwnerSpawnerBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryStoryOwnerSpawner::StaticClass(),
		LOCTEXT("TerritoryStoryOwnerSpawnerBlueprint", "Territory Story Owner Spawner Blueprint"),
		LOCTEXT("TerritoryStoryOwnerSpawnerBlueprintTip",
			"Creates the Narrative NPC spawner used for dialogue-based Place handover after defenders are defeated."),
		LOCTEXT("TerritoryInteractionActorSubMenu", "Interaction & Navigation Actors"));
}

UTerritoryDistrictManagementPointBlueprintFactory::UTerritoryDistrictManagementPointBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryDistrictManagementPoint::StaticClass(),
		LOCTEXT("TerritoryDistrictManagementPointBlueprint", "Territory Management Point Blueprint"),
		LOCTEXT("TerritoryDistrictManagementPointBlueprintTip",
			"Creates an in-world POI where the owning faction can open district commands and upgrades."),
		LOCTEXT("TerritoryInteractionActorSubMenu", "Interaction & Navigation Actors"));
}

UTerritoryRoadGuideBlueprintFactory::UTerritoryRoadGuideBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryRoadGuide::StaticClass(),
		LOCTEXT("TerritoryRoadGuideBlueprint", "Territory Road Guide Blueprint"),
		LOCTEXT("TerritoryRoadGuideBlueprintTip",
			"Creates a spline route for vehicle reinforcement, counterattack, traffic, and chase missions."),
		LOCTEXT("TerritoryInteractionActorSubMenu", "Interaction & Navigation Actors"));
}

UTerritoryGuardCharacterBlueprintFactory::UTerritoryGuardCharacterBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryGuardCharacter::StaticClass(),
		LOCTEXT("TerritoryGuardCharacterBlueprint", "Territory Guard Character Blueprint"),
		LOCTEXT("TerritoryGuardCharacterBlueprintTip",
			"Creates a Narrative NPC defender that patrols, respects diplomacy, and protects assigned Territory."),
		LOCTEXT("TerritoryCombatActorSubMenu", "Guard & Combat Actors"));
}

UTerritoryAssaultCharacterBlueprintFactory::UTerritoryAssaultCharacterBlueprintFactory()
{
	InitializeBlueprintFor(
		ATerritoryAssaultCharacter::StaticClass(),
		LOCTEXT("TerritoryAssaultCharacterBlueprint", "Territory Assault Character Blueprint"),
		LOCTEXT("TerritoryAssaultCharacterBlueprintTip",
			"Creates a Narrative NPC attacker that can travel, fight defenders, pursue targets, and take over a Place."),
		LOCTEXT("TerritoryCombatActorSubMenu", "Guard & Combat Actors"));
}

#undef LOCTEXT_NAMESPACE
