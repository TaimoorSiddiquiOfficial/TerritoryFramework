// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "NativeGameplayTags.h"

/**
 * Native roots for the achievement family.
 *
 * One child tag per authored achievement gives the campaign a stable identity even
 * when an asset is renamed, and keeps achievement tags out of the evidence family -
 * a fact and the milestone it proves are different things.
 */
namespace TerritoryAchievementTags
{
	/** Root of the achievement family: `Territory.Achievement.<Group>.<Name>`. */
	TERRITORYFRAMEWORK_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Achievement);

	/** Root of the tags used to group achievements on the Dossier page. */
	TERRITORYFRAMEWORK_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Category);
}
