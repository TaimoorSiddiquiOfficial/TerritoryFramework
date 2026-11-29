// Copyright HOP TRENDY. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "UObject/Object.h"

#include "TerritorySubjectDefinition.generated.h"

class UTexture2D;

/**
 * One person the campaign can remember: the authored half of a relationship.
 *
 * The standing itself belongs to UTerritoryRelationshipSubsystem and this asset never
 * stores a number. What it stores is what a player should read — the name, an optional
 * portrait and the faction the person belongs to — so the Dossier can show
 * "Captain Riaz · standing 25" instead of a GUID fragment, and so a designer has one
 * place to keep that identity.
 *
 * The SubjectId is the same value the evidence ledger and the relationship authority
 * key their rows by, which is why it is authored here rather than generated: a save
 * written before this asset existed keeps working, because the id does not move.
 */
UCLASS(BlueprintType, Const, meta = (DisplayName = "Territory Subject"))
class TERRITORYFRAMEWORK_API UTerritorySubjectDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/**
	 * Stable identity shared with the evidence ledger and the relationship authority.
	 * Change it only with a migration, because saved facts and standing rows key on it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Subject")
	FGuid SubjectId;

	/** Player-facing name. This is what the Dossier shows for the subject. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Subject")
	FText DisplayName;

	/** Optional one-line role or title, shown under the name when a page has room. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Subject")
	FText RoleText;

	/** Optional portrait or icon. Soft so a registry never pulls every portrait into memory. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Subject")
	TSoftObjectPtr<UTexture2D> Portrait;

	/**
	 * Faction this person belongs to, when the story gives them one. The Dossier uses it
	 * to report a treaty state for the row; the authority for that state stays
	 * UTerritoryDiplomacySubsystem.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Subject",
		meta = (Categories = "Narrative.Factions"))
	FGameplayTag FactionTag;

	/**
	 * The Narrative Pro character this subject stands for, when the person exists in the
	 * story as an NPC. The profile owns the in-game identity - NPCName, NPCID, the dialogue
	 * it starts and its tagged dialogue set - so a subject that points at one does not have
	 * to repeat any of it. This is a read-only bridge: the profile stays the authority for
	 * the character, and TerritoryFramework still owns only the standing that is remembered.
	 *
	 * Narrative Pro 2.5 does not reference quests from UNPCDefinition; quests arrive through
	 * dialogue and quest assets, so this bridge deliberately does not claim to list them.
	 */
	/**
	 * Keep this person out of the Dossier directory while still letting their facts count.
	 *
	 * A walk-on character the story never wants listed (a shopkeeper the player meets once) can be
	 * authored as a subject for its id and hidden from the page in the same asset.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Subject",
		meta = (DisplayName = "Hidden From The Dossier"))
	bool bHideFromDirectory = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Subject",
		meta = (DisplayName = "Narrative NPC Profile", AllowAbstract = "false"))
	TSoftObjectPtr<class UNPCDefinition> NPCProfile;

	/**
	 * The character this subject bridges to, loaded on demand. Null when the subject names
	 * nobody in the story, which is a valid authoring choice.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Subject")
	class UNPCDefinition* GetNPCProfile() const;

	/** True when this asset can be used to name a subject in the UI. */
	UFUNCTION(BlueprintPure, Category = "Territory|Subject")
	bool IsUsable() const { return SubjectId.IsValid() && !DisplayName.IsEmpty(); }

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

/**
 * The campaign's list of known people.
 *
 * A registry is authored data, not an authority: it answers "what is this subject
 * called" and nothing else. The relationship authority keeps owning standing, so a
 * subject with no registry entry still works — it simply falls back to its id, which
 * is what the Dossier did before this asset existed.
 */
UCLASS(BlueprintType, Const, meta = (DisplayName = "Territory Subject Registry"))
class TERRITORYFRAMEWORK_API UTerritorySubjectRegistry : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	/** Human name for the registry itself, for logs and menus. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Subject")
	FText RegistryDisplayName;

	/** Every person the campaign knows, in the order pages should offer them. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Territory|Subject",
		meta = (TitleProperty = "DisplayName"))
	TArray<TSoftObjectPtr<UTerritorySubjectDefinition>> Subjects;

	/**
	 * Load every authored subject. Entries that fail to load are skipped rather than
	 * reported as missing people, and duplicates are dropped keeping the first, because
	 * a duplicate id can only mean one of the two assets is wrong.
	 */
	int32 LoadSubjects(TArray<UTerritorySubjectDefinition*>& OutSubjects) const;

	/** Find one subject by its stable id. Returns null when no authored subject matches. */
	UFUNCTION(BlueprintPure, Category = "Territory|Subject")
	UTerritorySubjectDefinition* FindSubject(const FGuid& SubjectId) const;

	/** How many authored subjects count toward the list a page can show. */
	UFUNCTION(BlueprintPure, Category = "Territory|Subject")
	int32 GetKnownSubjectCount() const;

	/**
	 * The authored subject that claims this NPC definition, or null.
	 *
	 * This is the reverse of a subject's NPC profile, and it is what turns an NPC actor into a
	 * stable subject id: every spawn of the same definition resolves to the same authored person.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Subject")
	UTerritorySubjectDefinition* FindSubjectByProfile(const class UNPCDefinition* Profile) const;

	/** The stable id a producer should stamp for this NPC definition, or an invalid id. */
	UFUNCTION(BlueprintPure, Category = "Territory|Subject")
	FGuid ResolveSubjectIdForProfile(const class UNPCDefinition* Profile) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};
