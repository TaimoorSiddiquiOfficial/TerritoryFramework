#include "Core/TerritoryAchievementTags.h"

namespace TerritoryAchievementTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Achievement,
		"Territory.Achievement",
		"Root of the achievement family. One child tag per authored achievement definition.");

	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Category,
		"Territory.AchievementCategory",
		"Root of the achievement family tags used to group the Dossier achievements page.");
}
