// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"

#include "TerritoryAchievementDefinition.generated.h"

class UTexture2D;

/**
 * One milestone the campaign can unlock.
 *
 * The definition never unlocks anything by itself: it states the evidence a
 * campaign must already have recorded, and `UTerritoryAchievementSubsystem`
 * counts the ledger. That keeps the achievement page a read model of what really
 * happened instead of a second, competing story authority.
 */
UCLASS(BlueprintType, Const, meta = (DisplayName = "Territory Achievement"))
class TERRITORYFRAMEWORK_API UTerritoryAchievementDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Stable identity of this achievement. Unlocks are keyed by this tag. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement", meta = (Categories = "Territory.Achievement"))
	FGameplayTag AchievementTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement")
	FText DisplayName;

	/** Shown once unlocked; deliberately empty for a secret achievement. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement", meta = (MultiLine = true))
	FText Description;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement")
	TSoftObjectPtr<UTexture2D> Icon;

	/**
	 * Evidence that counts toward this achievement.
	 *
	 * Every recorded fact whose tag matches this container adds one step. An empty
	 * container means "not tied to evidence", and the achievement then needs an
	 * explicit server call to unlock.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement", meta = (Categories = "Territory.Evidence"))
	FGameplayTagContainer RequiredEvidenceTags;

	/** How many matching facts are needed. Ignored when no evidence tags are set. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement", meta = (ClampMin = "1"))
	int32 RequiredEvidenceCount = 1;

	/** A secret: the Dossier hides its name, description and icon until it unlocks. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement")
	bool bHidden = false;

	/** False for meta progress (debug, developer milestones) that must not inflate "12 / 30". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement")
	bool bCountsTowardCompletion = true;

	/**
	 * Id used when delivering the unlock to Steam.
	 *
	 * Empty means "use the achievement tag", which is how the Steamworks partner
	 * site is normally set up. Only read when the Steam integration plugin is
	 * actually present in the build.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievement|Steam")
	FString SteamAchievementId;

	/** The id to deliver to Steam: the authored one, or the tag name. */
	UFUNCTION(BlueprintPure, Category = "Achievement|Steam")
	FString GetSteamAchievementId() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

/**
 * The campaign's achievement list.
 *
 * The set is what turns "9 unlocked" into a real fraction: without an authored
 * set the Dossier reports that progress is unknown rather than guessing a total
 * from whatever happens to be unlocked.
 */
UCLASS(BlueprintType, Const, meta = (DisplayName = "Territory Achievement Set"))
class TERRITORYFRAMEWORK_API UTerritoryAchievementSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievements")
	FText SetDisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Achievements", meta = (TitleProperty = "AchievementTag"))
	TArray<TSoftObjectPtr<UTerritoryAchievementDefinition>> Achievements;

	/** Loads every authored definition, skipping null and broken entries. Returns how many loaded. */
	int32 LoadDefinitions(TArray<UTerritoryAchievementDefinition*>& OutDefinitions) const;

	/** How many authored achievements count toward completion. */
	UFUNCTION(BlueprintPure, Category = "Achievements")
	int32 GetCompletionCount() const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
