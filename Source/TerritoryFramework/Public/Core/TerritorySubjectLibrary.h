// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "TerritorySubjectLibrary.generated.h"

class AActor;
class UNPCDefinition;
class UObject;
class UTerritorySubjectDefinition;
class UTerritorySubjectRegistry;

/**
 * Identity resolution for the people a campaign remembers.
 *
 * Two questions are answered in exactly one place so every producer and every page agrees on them:
 * "who is this NPC as a subject id?" and "is this subject id a person the campaign authored?".
 *
 * A producer that records a fact about an NPC should stamp the id this library returns rather than
 * the actor's entity GUID. A generic guard has no authored subject, so its entity GUID stays the
 * subject and the fact rolls up with its colleagues; a named character (an authored subject whose
 * NPC profile is that NPC's definition) becomes one person no matter how many times they respawn.
 */
UCLASS()
class TERRITORYFRAMEWORK_API UTerritorySubjectLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** The registry the project authored, or null when nobody authored one. */
	UFUNCTION(BlueprintPure, Category = "Territory|Subject", meta = (WorldContext = "WorldContextObject"))
	static UTerritorySubjectRegistry* GetSubjectRegistry(const UObject* WorldContextObject);

	/**
	 * The authored subject id for this actor, or an invalid id when nobody authored them.
	 *
	 * The lookup runs through the actor's Narrative NPC definition, so an authored subject claims
	 * every spawn of that NPC: the story's Hashir is one person, not one row per placed actor.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Subject", meta = (WorldContext = "WorldContextObject"))
	static FGuid ResolveAuthoredSubjectId(const UObject* WorldContextObject, const AActor* Actor);

	/** The authored subject definition for this NPC definition, or null. */
	UFUNCTION(BlueprintPure, Category = "Territory|Subject", meta = (WorldContext = "WorldContextObject"))
	static UTerritorySubjectDefinition* FindAuthoredSubjectForProfile(
		const UObject* WorldContextObject, const UNPCDefinition* Profile);

	/** True when the registry authored this id, which is what makes a directory row a named person. */
	UFUNCTION(BlueprintPure, Category = "Territory|Subject", meta = (WorldContext = "WorldContextObject"))
	static bool IsAuthoredSubject(const UObject* WorldContextObject, const FGuid& SubjectId);

	/** Every id the registry authored, for a caller that has to classify a whole list at once. */
	static void CollectAuthoredSubjectIds(const UObject* WorldContextObject, TSet<FGuid>& OutSubjectIds);

	/**
	 * Hand the library a registry directly, or null to fall back to the project's developer settings.
	 *
	 * This is a fixture seam: the naming policy is worth testing without an authored asset on disk,
	 * and a tool that previews an unsaved registry needs the same door. The settings stay
	 * authoritative whenever no override is set.
	 */
	static void SetSubjectRegistryOverride(UTerritorySubjectRegistry* Registry);
};
