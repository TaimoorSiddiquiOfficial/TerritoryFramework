#pragma once

#include "CoreMinimal.h"

#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "UI/TerritoryRelationshipTypes.h"
#include "TerritoryDeveloperSettings.generated.h"

class UNarrativeCommonButtonBase;
class UCommonButtonStyle;
class UCommonTextStyle;
class UFont;
class UTexture2D;
class ATerritoryRoadGuide;
class ATerritoryRoadTrafficControls;
class AMassVehicleSpawner;
class UMassEntityConfigAsset;
class UTerritoryCollectibleSet;
class UTerritoryAchievementSet;
class UTerritorySubjectRegistry;

/**
 * Player-facing Territory notification policy.
 *
 * The Command Center log and the short Narrative HUD toast are separate choices:
 * a studio can keep a complete audit trail without interrupting the player every
 * production cycle. Currency and item storage remain owned by Narrative Pro.
 */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryNotificationSettings
{
	GENERATED_BODY()

	/** Keep successful and failed money transactions in Command Center intelligence. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Money",
		meta=(DisplayName="Record Money Transactions In Command Center"))
	bool bRecordMoneyTransactions = true;

	/** Show a short Narrative HUD toast after money was actually credited. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Money",
		meta=(DisplayName="Show Money Earnings On HUD"))
	bool bShowMoneyEarningsOnHUD = true;

	/** Expenses stay in the log by default without repeatedly interrupting play. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Money",
		meta=(DisplayName="Show Money Expenses On HUD"))
	bool bShowMoneyExpensesOnHUD = false;

	/** Smaller transactions are still authoritative, but do not create a HUD toast. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Money",
		meta=(ClampMin="1", DisplayName="Minimum Money For HUD Notification"))
	int32 MinimumMoneyForHUDNotification = 1;

	/** Keep each settled production result in Command Center intelligence. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Resources",
		meta=(DisplayName="Record Resource Production In Command Center"))
	bool bRecordResourceProduction = true;

	/** Show the exact Narrative item names and quantities after a successful cycle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Resources",
		meta=(DisplayName="Show Resource Earnings On HUD"))
	bool bShowResourceEarningsOnHUD = true;

	/** A blocked cycle is important by default because it needs player action. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Resources",
		meta=(DisplayName="Show Blocked Production On HUD"))
	bool bShowBlockedProductionOnHUD = true;

	/** Smaller successful item batches remain in the log but do not create a HUD toast. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Resources",
		meta=(ClampMin="1", DisplayName="Minimum Resource Units For HUD Notification"))
	int32 MinimumResourceUnitsForHUDNotification = 1;

	/** Duration requested from Narrative Pro for money and resource toasts. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation",
		meta=(ClampMin="1.0", ClampMax="15.0", Units="s"))
	float EconomyHUDNotificationDuration = 5.f;
};

UCLASS(BlueprintType, config = Engine, defaultconfig, meta = (DisplayName = "Territory Framework"))
class TERRITORYFRAMEWORK_API UTerritoryDeveloperSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTerritoryDeveloperSettings();

	/** Global defaults for Territory intelligence and Narrative HUD economy toasts. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|Notifications",
		meta=(ShowOnlyInnerProperties))
	FTerritoryNotificationSettings Notifications;

	// ═══════════════════════════════════════════════════════════════════════════
	// Narrative cinematic presentation
	// ═══════════════════════════════════════════════════════════════════════════

	/** Keep Territory's passive capture card out of Narrative dialogue shots. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly,
		Category="Territory|Presentation|Narrative Cinematics",
		meta=(DisplayName="Hide Territory HUD During Narrative Dialogue"))
	bool bHideTerritoryHUDDuringNarrativeDialogue = true;

	/**
	 * Temporarily requests LOD 0 for Narrative dialogue participants, including
	 * MetaHuman LODSync and Groom components. Exact pre-dialogue values are restored.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly,
		Category="Territory|Presentation|Narrative Cinematics",
		meta=(DisplayName="Use Cinematic Participant LOD During Dialogue"))
	bool bUseCinematicParticipantLODDuringDialogue = true;

	/** Include attached visual actors when applying temporary dialogue LOD quality. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly,
		Category="Territory|Presentation|Narrative Cinematics")
	bool bIncludeAttachedActorsInCinematicLOD = true;

	// ═══════════════════════════════════════════════════════════════════════════
	// Economy
	// ═══════════════════════════════════════════════════════════════════════════

	/** Real seconds between currency income and guard cost updates. For example, 300 runs one update every five minutes. Resource production has its own check interval. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Economy",
		meta = (ClampMin = "10.0", UIMin = "10.0", UIMax = "3600.0"))
	float EconomyTickIntervalSeconds = 300.f;

	/**
	 * How often the server checks Narrative Pro's campaign clock for a new
	 * production cycle. This does not change the production cycle length.
	 * Easy example: when sleeping advances the story by one day, a value of 1
	 * delivers Farm or Blacksmith items within about one real second instead of
	 * waiting for the five-minute currency/upkeep tick.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Economy|Resources",
		meta = (ClampMin = "0.1", UIMin = "0.1", UIMax = "10.0",
			DisplayName = "Campaign Production Check Interval (Seconds)"))
	float ProductionCycleObservationIntervalSeconds = 1.f;

	/** Legacy config value; never read by gameplay. Set PeriodicIncome on the Territory Definition. */
	UPROPERTY(config, meta = (DeprecatedProperty, DeprecationMessage = "Use Territory Definition: Periodic Income. This old setting has no effect."))
	int32 DefaultTerritoryIncome = 100;

	/** Legacy config value; never read by gameplay. Set GuardUpkeepPerCycle on the Territory Definition. */
	UPROPERTY(config, meta = (DeprecatedProperty, DeprecationMessage = "Use Territory Definition: Guard Upkeep Per Cycle. This old setting has no effect."))
	int32 DefaultGuardCost = 50;

	// ═══════════════════════════════════════════════════════════════════════════
	// Capture
	// ═══════════════════════════════════════════════════════════════════════════

	/** Default capture progress gained each second, from 0 to 1. For example, 0.1 adds 10% per second before capture modifiers. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Capture",
		meta = (ClampMin = "0.01", UIMin = "0.01", UIMax = "1.0"))
	float CaptureProgressPerSecond = 0.1f;

	/** Capture progress removed per second when the existing capture rules require decay. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Capture",
		meta = (ClampMin = "0.01", UIMin = "0.01", UIMax = "0.5"))
	float CaptureProgressDecayPerSecond = 0.05f;

	/** Legacy config value; never read by gameplay. Each Territory Definition owns its strategic attack slots. */
	UPROPERTY(config, meta = (DeprecatedProperty, DeprecationMessage = "Use Territory Definition: Max Concurrent Attackers. This old setting has no effect."))
	int32 DefaultMaxConcurrentAttackers = 3;

	/** Capture tick interval in seconds. Controls how often capture progression is evaluated. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Capture",
		meta = (ClampMin = "0.05", UIMin = "0.05", UIMax = "1.0"))
	float CaptureTickInterval = 0.1f;

	/** Treaty expiration check interval in seconds. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Capture",
		meta = (ClampMin = "1.0", UIMin = "1.0", UIMax = "60.0"))
	float TreatyExpirationCheckInterval = 10.f;

	// ═══════════════════════════════════════════════════════════════════════════
	// Counterattacks
	// ═══════════════════════════════════════════════════════════════════════════

	/** Seed used for repeatable counterattack planning. The same seed and campaign inputs produce the same decision. Loading a saved decision does not roll again. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|Counter Attack")
	int32 CounterAttackCampaignSeed = 1337;

	/** Real-time seconds between server updates of the strategic assault scheduler. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|Counter Attack",
		meta=(ClampMin="0.25", ClampMax="60.0"))
	float CounterAttackUpdateInterval = 2.f;

	/** World-wide limit on simultaneous scheduled or active assaults. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|Counter Attack",
		meta=(ClampMin="1"))
	int32 MaxConcurrentScheduledAssaults = 8;

	/** Maximum simultaneous assaults charged to one attacking Narrative faction. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|Counter Attack",
		meta=(ClampMin="1"))
	int32 MaxConcurrentAssaultsPerFaction = 2;

	/** Global budget for living physical counterattack NPCs; reserve troops do not bypass this limit. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|Counter Attack",
		meta=(ClampMin="1"))
	int32 MaxLiveCounterAttackNPCs = 24;

	/** Maximum completed assault records retained for history and snapshots. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|Counter Attack",
		meta=(ClampMin="1"))
	int32 MaxRetainedAssaultRecords = 100;

	/**
	 * Blueprint class placed by the straight-road editor helper. Keep project-specific
	 * visuals and defaults in this Blueprint instead of placing the native C++ class.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly,
		Category="Territory|Counter Attack|Road Missions",
		meta=(DisplayName="Road Guide Blueprint Class"))
	TSoftClassPtr<ATerritoryRoadGuide> RoadGuideBlueprintClass;

	/** Blueprint placed once per traffic-enabled world; it owns the shared road bounds. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly,
		Category="Territory|Counter Attack|Road Missions")
	TSoftClassPtr<ATerritoryRoadTrafficControls> RoadTrafficControlsBlueprintClass;

	/** Blueprint placed once per traffic-enabled world; it owns Narrative Mass traffic entities. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly,
		Category="Territory|Counter Attack|Road Missions")
	TSoftClassPtr<AMassVehicleSpawner> RoadTrafficSpawnerBlueprintClass;

	/** Narrative Mass Entity Config used for ordinary mission traffic. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly,
		Category="Territory|Counter Attack|Road Missions")
	TSoftObjectPtr<UMassEntityConfigAsset> DefaultRoadTrafficEntityConfig;

	// ═══════════════════════════════════════════════════════════════════════════
	// Diplomacy — reputation as an attitude input
	// ═══════════════════════════════════════════════════════════════════════════

	/**
	 * Let shared campaign reputation declare War or Alliance for an explicit subject.
	 * Select the subject faction on the server before using this optional policy.
	 * Detection, guard engagement and purchase access still follow their own rules.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|Diplomacy",
		meta=(DisplayName="Reputation Declares Diplomacy",
			ToolTip="Choose a campaign faction with Set Reputation Subject Faction on the server, then enable this to let reputation declare War or Alliance. Without an explicit subject, scores change but treaties do not. Off means quests decide how reputation affects the story."))
	bool bReputationDrivesDiplomacy = false;

	/**
	 * Reputation at or below this value declares War. Only read when reputation drives diplomacy.
	 * Easy example: -50 means \"they will attack you on sight in their own territory\".
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|Diplomacy",
		meta=(DisplayName="Hostile Reputation Threshold", EditCondition="bReputationDrivesDiplomacy",
			ToolTip="Easy example: set -50 so robbing a faction three times turns it hostile."))
	int32 HostileReputationThreshold = -50;

	/**
	 * Reputation at or above this value declares an Alliance. Only read when reputation drives diplomacy.
	 * Easy example: 50 means \"you have done enough for them that they fight beside you\".
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|Diplomacy",
		meta=(DisplayName="Allied Reputation Threshold", EditCondition="bReputationDrivesDiplomacy",
			ToolTip="Easy example: set 50 so a long chain of helpful quests earns an alliance without a scripted treaty."))
	int32 AlliedReputationThreshold = 50;

	// ═══════════════════════════════════════════════════════════════════════════
	// Spatial Index
	// ═══════════════════════════════════════════════════════════════════════════

	/** Grid cell size (in Unreal units) for the spatial index. Smaller = more precise but more cells. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Spatial",
		meta = (ClampMin = "500.0", UIMin = "500.0", UIMax = "10000.0"))
	float SpatialCellSize = 2000.f;

	// ═══════════════════════════════════════════════════════════════════════════
	// Guard / Patrol
	// ═══════════════════════════════════════════════════════════════════════════

	/** Legacy config value; Narrative's patrol activity owns movement and arrival. */
	UPROPERTY(config, meta = (DeprecatedProperty, DeprecationMessage = "Set arrival rules in the Narrative patrol activity. This old setting has no effect."))
	float DefaultPatrolArrivalThreshold = 100.f;

	/** Legacy config value; Narrative's patrol activity owns movement acceptance. */
	UPROPERTY(config, meta = (DeprecatedProperty, DeprecationMessage = "Set the move acceptance radius in the Narrative patrol activity. This old setting has no effect."))
	float DefaultPatrolAcceptanceRadius = 50.f;

	/** Legacy config value; each authored patrol node owns its wait time. */
	UPROPERTY(config, meta = (DeprecatedProperty, DeprecationMessage = "Set Wait Time on each patrol node. This old setting has no effect."))
	float DefaultPatrolWaitTime = 2.f;

	/** Legacy config value; it never limited authored patrol arrays. */
	UPROPERTY(config, meta = (DeprecatedProperty, DeprecationMessage = "Edit the guard post's patrol node array. This old setting has never limited its size."))
	int32 MaxPatrolRouteNodes = 32;

	/** Legacy value. Narrative inventory configuration owns starting currency. */
	UPROPERTY(meta = (DeprecatedProperty, DeprecationMessage = "Set starting currency in Narrative inventory configuration."))
	int32 EconomyStartingGold = 0;

	/** Legacy value. TerritoryPlayerManagementComponent::MaxLiveEventHistory bounds current live event history. */
	UPROPERTY(meta = (DeprecatedProperty, DeprecationMessage = "Use Max Live Event History on the Territory Player Management component."))
	int32 MaxCaptureHistory = 50;

	// ═══════════════════════════════════════════════════════════════════════════
	// Tags
	// ═══════════════════════════════════════════════════════════════════════════

	/**
	 * Optional fallback used only when a player pawn/controller has no Narrative
	 * team interface. An empty Native membership stays empty. Leave this empty when the game assigns the
	 * player's faction through Narrative. A real Narrative faction always wins, so
	 * a betrayal or allegiance choice can change the player without this setting
	 * forcing them back to an old test faction.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Tags",
		meta = (Categories = "Narrative.Factions",
			DisplayName = "Player Faction Fallback (Optional)",
			ToolTip = "Optional fallback for a player with no Narrative faction. Easy example: choose your project's Player faction while prototyping, then leave this empty once Narrative assigns factions. This is never used for NPCs and never overrides a player's live Narrative faction."))
	FGameplayTag DefaultPlayerFaction;

	/** Configurable Narrative CommonUI button used by native fallback Territory rows. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI")
	TSoftClassPtr<UNarrativeCommonButtonBase> DefaultNarrativeButtonClass;

	/** Territory-owned visual style applied to Narrative buttons created by native fallback layouts. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI")
	TSoftClassPtr<UCommonButtonStyle> DefaultTerritoryButtonStyle;

	/**
	 * Compact selector style for Territory navigation tabs.
	 * Easy example: Overview, Places, Garrison, Economy, and Diplomacy use this
	 * style so the selected page is easy to see without looking like a command.
	 * When empty, Default Territory Button Style is used.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(DisplayName="Territory Tab Button Style"))
	TSoftClassPtr<UCommonButtonStyle> TerritoryTabButtonStyle;

	/**
	 * Strong action style for buttons that perform a Territory command.
	 * Easy example: Set Waypoint, Espionage, Add Guard, Reinforce, and Close use
	 * this style. When empty, Default Territory Button Style is used.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(DisplayName="Territory Action Button Style"))
	TSoftClassPtr<UCommonButtonStyle> TerritoryActionButtonStyle;

	/** Body style for runtime-created Narrative CommonText rows. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme")
	TSoftClassPtr<UCommonTextStyle> DefaultTerritoryTextStyle;

	/** Large title style used by City/District command headings. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme")
	TSoftClassPtr<UCommonTextStyle> TerritoryTitleTextStyle;

	/** Section/header style used for City grouping and selected-control tabs. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme")
	TSoftClassPtr<UCommonTextStyle> TerritoryHeadingTextStyle;

	/** Quiet explanatory/empty-state style. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme")
	TSoftClassPtr<UCommonTextStyle> TerritoryMutedTextStyle;

	/**
	 * Readable interface font used for headings, body copy, metadata, and generated
	 * Territory rows. Display titles may still use the configured Narrative title
	 * style, but paragraphs should not inherit a large decorative font.
	 * Easy example: keep Narrative's Roboto Condensed font here so a Benefits
	 * description remains easy to scan while the District title keeps its theme.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(DisplayName="Territory Interface Font"))
	TSoftObjectPtr<UFont> TerritoryInterfaceFont;

	/**
	 * The authored collectibles this campaign counts, used by the Dossier's
	 * Collectibles drawer for its "found x of y" total.
	 * Easy example: one set per campaign, listing every landmark photo, document, and
	 * artefact. Leave it empty while content is still being authored and the Dossier
	 * lists findings without claiming a total, instead of reporting a smaller total
	 * that depends on which districts the player has streamed in.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Collectibles",
		meta=(DisplayName="Collectible Set"))
	TSoftObjectPtr<UTerritoryCollectibleSet> CollectibleSet;

	/**
	 * The authored achievement list the Dossier reports progress against.
	 *
	 * Easy example: point this at one set asset that holds every milestone, so the
	 * page can honestly say "12 of 30" instead of counting whatever happens to be
	 * unlocked. Leave it empty and the page says progress is unknown.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Achievements",
		meta=(DisplayName="Achievement Set"))
	TSoftObjectPtr<UTerritoryAchievementSet> AchievementSet;

	/**
	 * The campaign's authored people. Easy example: list "Captain Riaz" with the id the
	 * dialogue choices already write, and the Dossier's relationships page shows that
	 * name instead of an id. Leave it empty and ids are shown, which is honest but
	 * harder to read.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|UI|Relationships",
		meta = (DisplayName = "Subject Registry"))
	TSoftObjectPtr<UTerritorySubjectRegistry> SubjectRegistry;

	/**
	 * How the Dossier lists people nobody authored as a Territory Subject.
	 *
	 * The default hides them: a skirmish with a faction's guards should not turn the relationship
	 * page into a roster of anonymous spawns, and anyone the story wants shown is an authored
	 * subject. RollUp keeps the numbers in one row per kind of fact; ShowAll is for debugging.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|UI|Relationships",
		meta = (DisplayName = "Unnamed People In The Directory"))
	ETerritoryUnnamedSubjectPolicy RelationshipUnnamedPolicy = ETerritoryUnnamedSubjectPolicy::Hide;

	/**
	 * Optional: what each relationship band means for the player, in the project's own words.
	 *
	 * The Dossier's relationships page prints these lines under a character's band. They describe
	 * gameplay that other systems own; the set never grants anything. Without one the page says
	 * that no consequences are authored instead of inventing them.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|UI|Relationships",
		meta = (DisplayName = "Relationship Consequence Set"))
	TSoftObjectPtr<class UTerritoryRelationshipConsequenceSet> RelationshipConsequences;

	/**
	 * Multiplies Territory text sizes after the Narrative CommonUI style is applied.
	 * Easy example: keep 1.0 for the compact Command Center, or use 1.25 when the
	 * game is played from a television and the same text needs to be easier to read.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(ClampMin="0.75", ClampMax="2.0", UIMin="0.75", UIMax="2.0",
			DisplayName="Territory Text Scale"))
	float TerritoryTextScale = 1.f;

	/**
	 * Optional nine-slice texture for Command Center, District, and intelligence panels.
	 * Easy example: import a dark 128 x 128 nine-slice and the large panels use it.
	 * The compact gameplay capture card does not use this texture unless
	 * "HUD Capture Card Uses Panel Texture" is turned on.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(DisplayName="Territory Panel Texture"))
	TSoftObjectPtr<UTexture2D> TerritoryPanelTexture;

	/**
	 * Surface colour of the compact gameplay capture card.
	 * Easy example: keep the default translucent dark teal so the world stays
	 * visible behind the card, or raise the alpha toward 1.0 when the card must
	 * stay readable over a very bright, busy level.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(DisplayName="HUD Capture Card Colour"))
	FLinearColor TerritoryHUDCardFillColor = FLinearColor(0.04f, 0.07f, 0.09f, 0.62f);

	/**
	 * Draw the large panel texture behind the compact capture card.
	 * Off by default, because that texture is authored for big panels and makes the
	 * small card dark and heavy.
	 * Easy example: leave this off for a light gameplay card. Only turn it on if you
	 * also assign a texture authored for a small card.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(DisplayName="HUD Capture Card Uses Panel Texture"))
	bool bTerritoryHUDCardUsePanelTexture = false;

	/**
	 * Size of the compact gameplay capture card, in Slate units.
	 * Easy example: 328 x 108 is the shipped compact card. Increase the height if
	 * your capture card shows an extra line of text.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(DisplayName="HUD Capture Card Size"))
	FVector2D TerritoryHUDCardSize = FVector2D(328.f, 108.f);

	/**
	 * Extra height added to the capture card while a counter-attack alert is shown.
	 * Easy example: the alert adds one line of warning text, so the card grows by 38
	 * units until the alert expires.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(ClampMin="0.0", UIMin="0.0", DisplayName="HUD Capture Card Alert Extra Height"))
	float TerritoryHUDCardAlertExtraHeight = 38.f;

	/**
	 * Optional full-screen image behind the Command Center content.
	 * Easy example: import a 1920 x 1080 dark menu background. Leave this empty to
	 * keep the owning Narrative Pro menu background fully visible.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(DisplayName="Command Center Background Texture"))
	TSoftObjectPtr<UTexture2D> TerritoryScreenBackgroundTexture;

	/**
	 * Draw the Command Center background texture behind the whole Command Center.
	 * Off by default, because that texture is authored as a full menu backdrop and
	 * double-paints over the background the owning Narrative Pro menu already draws.
	 * Easy example: leave this off and the Command Center sits on your existing menu
	 * background, with only the panels and cards drawn by Territory. Turn it on only if
	 * Territory is hosted somewhere that draws no background of its own.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(DisplayName="Command Center Uses Background Texture"))
	bool bTerritoryCommandScreenUseBackgroundTexture = false;

	/**
	 * Flat colour behind the whole Command Center, used when no background texture is drawn.
	 * Transparent by default: the Command Center is a screen inside your menu, so painting
	 * it opaque hides the world and your menu art for no reason.
	 * Easy example: keep the default to let the menu background show. Set a dark colour with
	 * alpha 0.65 when the Command Center must be readable over a very busy bright level.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(DisplayName="Command Center Screen Colour"))
	FLinearColor TerritoryCommandScreenFillColor = FLinearColor(0.f, 0.f, 0.f, 0.f);

	/**
	 * Surface colour of the Command Center's large panels (intelligence, district rail,
	 * selected Place details).
	 * Easy example: the default translucent dark teal keeps panel text readable while the
	 * menu background stays faintly visible through it. Raise the alpha toward 1.0 for a
	 * solid panel over a bright background.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(DisplayName="Command Center Panel Colour"))
	FLinearColor TerritoryCommandPanelFillColor = FLinearColor(0.04f, 0.06f, 0.08f, 0.92f);

	/**
	 * Accent colour of the Command Center's large panels.
	 * Easy example: this is the teal edge that identifies a Territory panel.
	 * Only its alpha survives when a panel texture is drawn, so a themed project usually
	 * changes the texture, not this colour.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme",
		meta=(DisplayName="Command Center Panel Accent Colour"))
	FLinearColor TerritoryCommandPanelOutlineColor = FLinearColor(0.18f, 0.52f, 0.48f, 0.42f);

	/** Optional frame texture applied behind capture and garrison progress bars. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme")
	TSoftObjectPtr<UTexture2D> TerritoryProgressFrameTexture;

	/** Optional positive fill texture used by the garrison staffing planner. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category="Territory|UI|Theme")
	TSoftObjectPtr<UTexture2D> TerritoryProgressFillTexture;

	// ═══════════════════════════════════════════════════════════════════════════
	// Narrative combat — automatic healing item
	// ═══════════════════════════════════════════════════════════════════════════

	/**
	 * Allow Territory characters (guards, counterattack participants and the player pawn) to
	 * consume a Narrative healing item automatically when they take damage.
	 * The item owns the heal through its SetByCaller gameplay effect; Territory never writes
	 * health. Consume is server-authoritative and rate limited by the cooldown below.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Combat|Auto Heal",
		meta = (DisplayName = "Enable Auto Consume Healing Item"))
	bool bEnableAutoConsumeHealItem = true;

	/**
	 * Narrative item consumed automatically, for example BPNI_HealthPotion. It must carry a
	 * SetByCaller heal effect (SetByCaller.Heal) so the heal comes from Narrative, not Territory.
	 */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Combat|Auto Heal",
		meta = (DisplayName = "Auto Consume Healing Item Class"))
	TSubclassOf<class UNarrativeItem> AutoConsumeHealItemClass;

	/** Consume only when the character's Narrative health fraction is at or below this value. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Combat|Auto Heal",
		meta = (ClampMin = "0.05", ClampMax = "1.0", UIMin = "0.05", UIMax = "1.0",
			DisplayName = "Auto Consume Health Fraction"))
	float AutoConsumeHealthFraction = 0.35f;

	/** Minimum real seconds between two automatic consumes for the same character. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Combat|Auto Heal",
		meta = (ClampMin = "0.0", UIMax = "60.0", DisplayName = "Auto Consume Cooldown Seconds"))
	float AutoConsumeCooldownSeconds = 10.f;

	// ═══════════════════════════════════════════════════════════════════════════
	// Debug — Toggle individual debug categories
	// ═══════════════════════════════════════════════════════════════════════════

	/** Master gate for the debug system. Enable the individual categories you need below. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug",
		meta = (DisplayName = "Enable Debug System (Master Gate)"))
	bool bEnableDebug = false;

	/** Log Definition seed versus saved/runtime availability and hierarchy lock decisions. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Availability",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugAvailabilityHierarchy = false;

	/** Log strategic scheduling, physical activation, waves, withdrawal, and resolution. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Counter Attacks",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugCounterAttacks = false;

	/** Log production rule selection, inventory inputs, outputs, and block reasons. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Production",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugProduction = false;

	/** Log Territory UI binding, read-model refreshes, visibility, and displayed status. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|UI",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugUI = false;

	/** Log stealth exposure, suspicion, detection, shots, and distraction decisions. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Stealth",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugStealth = false;

	/** Log the Territory tagged-dialogue chain: row resolution, gating and the Tales playback call. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Dialogue",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugDialogue = false;

	/** Log replicated WorldState/directory publication and runtime actor hydration. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|World State",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugWorldState = false;

	/** Log capture-point, story-owner, management-point, and player interaction decisions. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Interaction",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugInteraction = false;

	/** Log territory registration/unregistration events */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Registry",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugRegistry = false;

	/** Log capture progression (tick-by-tick progress, faction changes) */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Capture",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugCapture = false;

	/** Log capture attempts with full details (attacker, defender, result) */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Capture",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugCaptureAttempts = false;

	/** Log ownership changes with before/after state */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Ownership",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugOwnershipChanges = false;

	/** Log state transitions (Unclaimed→Claimed→Contested→etc) */
	/** Log Territory state transitions for diagnosis; does not enable additional gameplay transitions. */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Ownership",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugStateTransitions = false;

	/** Log economy ticks with full treasury snapshots */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Economy",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugEconomyTicks = false;

	/** Log every transaction (credit/debit) with reason and balance */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Economy",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugTransactions = false;

	/** Log guard spawning/despawning events */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Guards",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugGuardSpawning = false;

	/** Log guard death events and reserve usage */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Guards",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugGuardDeaths = false;

	/** Log diplomacy changes (treaties, wars, peace) */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Diplomacy",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugDiplomacy = false;

	/** Log faction attitude checks and their results */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Diplomacy",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugFactionAttitudes = false;

	/** Log save/load events for territory data */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|SaveLoad",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugSaveLoad = false;

	/** Log spatial index queries */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Spatial",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugSpatialIndex = false;

	/** Log map marker refresh events */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Markers",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugMapMarkers = false;

	/** Log Tales integration (capture tasks, events, conditions) */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Tales",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugTales = false;

	/** Log behavior tree patrol AI (move tasks, route advancement) */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|AI",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugBT = false;

	/** Log combat director events (attack permissions, budget) */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Combat",
		meta = (EditCondition = "bEnableDebug"))
	bool bDebugCombat = false;

	// ═══════════════════════════════════════════════════════════════════════════
	// Debug — Visual
	// ═══════════════════════════════════════════════════════════════════════════

	/** Draw territory bounds in PIE */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Visual",
		meta = (EditCondition = "bEnableDebug"))
	bool bDrawTerritoryBounds = false;

	/** Draw territory ownership color overlay in PIE */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Visual",
		meta = (EditCondition = "bEnableDebug"))
	bool bDrawOwnershipOverlay = false;

	/** Draw capture progress bars above contested territories */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Visual",
		meta = (EditCondition = "bEnableDebug"))
	bool bDrawCaptureProgress = false;

	/** Draw guard spawn points and patrol routes in PIE */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Visual",
		meta = (EditCondition = "bEnableDebug"))
	bool bDrawGuardSpawnPoints = false;

	/** Draw spatial index grid cells */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Visual",
		meta = (EditCondition = "bEnableDebug"))
	bool bDrawSpatialGrid = false;

	// ═══════════════════════════════════════════════════════════════════════════
	// Debug — Verbosity
	// ═══════════════════════════════════════════════════════════════════════════

	/** Debug log verbosity: 0=NoLogging, 1=Fatal, 2=Error, 3=Warning, 4=Display, 5=Log, 6=Verbose */
	UPROPERTY(EditAnywhere, config, BlueprintReadOnly, Category = "Territory|Debug|Verbosity",
		meta = (EditCondition = "bEnableDebug", ClampMin = "0", ClampMax = "6", UIMin = "0", UIMax = "6"))
	int32 DebugVerbosityLevel = 5;

	/** Helper: master gate plus the configured log threshold. */
	bool IsDebugLevelEnabled(int32 RequiredLevel = 5) const
	{
		return bEnableDebug && DebugVerbosityLevel >= RequiredLevel;
	}

	/** Helpers: a category checkbox never bypasses the master gate or verbosity. */
	bool IsDebugEnabled() const { return bEnableDebug; }
	bool ShouldDebugAvailability() const { return IsDebugLevelEnabled() && bDebugAvailabilityHierarchy; }
	bool ShouldDebugCounterAttacks() const { return IsDebugLevelEnabled() && bDebugCounterAttacks; }
	bool ShouldDebugProduction() const { return IsDebugLevelEnabled() && bDebugProduction; }
	bool ShouldDebugUI() const { return IsDebugLevelEnabled() && bDebugUI; }
	bool ShouldDebugStealth() const { return IsDebugLevelEnabled() && bDebugStealth; }
	bool ShouldDebugDialogue() const { return IsDebugLevelEnabled() && bDebugDialogue; }
	bool ShouldDebugWorldState() const { return IsDebugLevelEnabled() && bDebugWorldState; }
	bool ShouldDebugInteraction() const { return IsDebugLevelEnabled() && bDebugInteraction; }
	bool ShouldDebugRegistry() const { return IsDebugLevelEnabled() && bDebugRegistry; }
	bool ShouldDebugCapture() const { return IsDebugLevelEnabled() && bDebugCapture; }
	bool ShouldDebugCaptureAttempts() const { return IsDebugLevelEnabled() && bDebugCaptureAttempts; }
	bool ShouldDebugOwnership() const { return IsDebugLevelEnabled() && bDebugOwnershipChanges; }
	bool ShouldDebugStateTransitions() const { return IsDebugLevelEnabled() && bDebugStateTransitions; }
	bool ShouldDebugEconomy() const { return IsDebugLevelEnabled() && bDebugEconomyTicks; }
	bool ShouldDebugTransactions() const { return IsDebugLevelEnabled() && bDebugTransactions; }
	bool ShouldDebugGuards() const { return IsDebugLevelEnabled() && bDebugGuardSpawning; }
	bool ShouldDebugGuardDeaths() const { return IsDebugLevelEnabled() && bDebugGuardDeaths; }
	bool ShouldDebugDiplomacy() const { return IsDebugLevelEnabled() && bDebugDiplomacy; }
	bool ShouldDebugAttitudes() const { return IsDebugLevelEnabled() && bDebugFactionAttitudes; }
	bool ShouldDebugSaveLoad() const { return IsDebugLevelEnabled() && bDebugSaveLoad; }
	bool ShouldDebugSpatial() const { return IsDebugLevelEnabled() && bDebugSpatialIndex; }
	bool ShouldDebugMarkers() const { return IsDebugLevelEnabled() && bDebugMapMarkers; }
	bool ShouldDebugTales() const { return IsDebugLevelEnabled() && bDebugTales; }
	/** Check whether Territory behaviour-tree debug output is enabled. */
	UFUNCTION(BlueprintPure, Category = "Territory|Debug")
	bool ShouldDebugBT() const { return IsDebugLevelEnabled() && bDebugBT; }
	/** Check whether Territory combat debug output is enabled. */
	UFUNCTION(BlueprintPure, Category = "Territory|Debug")
	bool ShouldDebugCombat() const { return IsDebugLevelEnabled() && bDebugCombat; }
};
