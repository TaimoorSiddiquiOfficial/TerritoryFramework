// Copyright (c) TerritoryFramework. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "UObject/Object.h"

#include "TerritoryRelationshipProbeObject.generated.h"

/**
 * Test-only listener for the relationship card's dynamic selection delegate.
 *
 * A dynamic multicast delegate cannot take a lambda, so a behavioural test needs a UObject with a
 * matching UFUNCTION to bind. This probe counts the announcements it receives and keeps the last
 * subject, which is all the card-click regression needs to observe.
 */
UCLASS()
class UTerritoryRelationshipProbeObject : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION()
	void HandleRelationshipSelected(FGuid SubjectId)
	{
		LastSubject = SubjectId;
		++SelectionCount;
	}

	UPROPERTY()
	FGuid LastSubject;

	UPROPERTY()
	int32 SelectionCount = 0;
};
