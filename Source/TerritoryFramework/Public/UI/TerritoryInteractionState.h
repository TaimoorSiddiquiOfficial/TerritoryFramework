// Copyright (c) Hop Trendy. All rights reserved.

#pragma once

#include "CoreMinimal.h"

#include "TerritoryInteractionState.generated.h"

/**
 * How a clickable card or button currently looks to the player.
 *
 * The three names match the three sequences every interactive widget binds (Normal, Hover,
 * Active), so a designer can retime a state without touching code and a widget that authored
 * only two of them still works.
 */
UENUM(BlueprintType)
enum class ETerritoryInteractionState : uint8
{
	/** Nothing is pointing at the widget and it is not the chosen one. */
	Normal UMETA(DisplayName = "Normal"),

	/** The pointer is over the widget. */
	Hovered UMETA(DisplayName = "Hover"),

	/** The widget is being pressed, or it is the one the page is showing. */
	Active UMETA(DisplayName = "Active")
};
