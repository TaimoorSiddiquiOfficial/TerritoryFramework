// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/Object.h"

#include "TerritoryAchievementTypes.generated.h"

class UTexture2D;
class UTerritoryAchievementDefinition;

/** One unlock the campaign recorded. Unlocks are campaign-wide and never per-player. */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryAchievementUnlock
{
	GENERATED_BODY()

	/** Identity of the achievement: the tag authored on its definition. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Achievements", meta = (Categories = "Territory.Achievement"))
	FGameplayTag AchievementTag;

	/**
	 * Deterministic id of the event that unlocked it.
	 *
	 * Kept so a reload can tell "the same milestone" from "a second, later one", and
	 * so a save can be diffed against the evidence that produced it.
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Achievements")
	FGuid ContextId;

	/** Campaign seconds when the unlock happened (0 when the clock was unknown). */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Achievements")
	double UnlockedGameTimeSeconds = 0.0;

	/** How much evidence the campaign had when it unlocked (usually the target). */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Territory|Achievements")
	int32 ProgressAtUnlock = 1;
};

/**
 * What a widget may draw for one achievement.
 *
 * `bHidden` achievements deliberately carry no name, description or icon until they
 * are unlocked: a secret that the Dossier spells out is not a secret.
 */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryAchievementView
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements", meta = (Categories = "Territory.Achievement"))
	FGameplayTag AchievementTag;

	/** Authored name, or the tag's leaf while the achievement is still hidden. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	FText DisplayName;

	/** Authored description, empty while the achievement is still hidden. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	FText Description;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	TSoftObjectPtr<UTexture2D> Icon;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	bool bUnlocked = false;

	/** True when the achievement is deliberately secret and not yet unlocked. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	bool bHidden = false;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	double UnlockedGameTimeSeconds = 0.0;

	/** Evidence counted so far, and the target the definition asks for. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	int32 ProgressCurrent = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	int32 ProgressTarget = 1;

	/** False when the campaign has no definition for this unlock (renamed or removed tag). */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	bool bHasDefinition = false;

	/** False when the definition is authored to stay out of the completion count. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	bool bCountsTowardCompletion = true;
};

/** Outcome of a mutation, with the state that changed. */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryAchievementMutationResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	bool bSuccess = false;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	FTerritoryAchievementUnlock Unlock;

	/** Why the mutation was refused, or what stopped it from unlocking something. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	FText FailureReason;

	/** True when the campaign had already unlocked this achievement. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	bool bAlreadyUnlocked = false;
};

/** How far the campaign is through the authored set. */
USTRUCT(BlueprintType)
struct TERRITORYFRAMEWORK_API FTerritoryAchievementSummary
{
	GENERATED_BODY()

	/** False on a client that has not received the read model, or with no authored set. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	bool bProgressKnown = false;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	int32 TotalCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	int32 UnlockedCount = 0;

	/** Unlocks whose tag is no longer authored anywhere. */
	UPROPERTY(BlueprintReadOnly, Category = "Territory|Achievements")
	int32 UnknownTagCount = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTerritoryAchievementUnlocked, const FTerritoryAchievementUnlock&, Unlock);
