// Copyright (c) Hop Trendy. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/WidgetAnimation.h"
#include "Blueprint/UserWidget.h"

/**
 * Show one authored interaction state on a widget.
 *
 * Every interactive widget owns its sequences (Normal, Hover, Active) and this only switches
 * between them. The running sequence is stopped first, so a fast hover in and out cannot leave
 * two half-played states fighting over the same render transform, and a widget authored without
 * the sequence keeps what it was drawing instead of going blank.
 */
inline void PlayTerritoryInteractionAnimation(UUserWidget* Widget, UWidgetAnimation* Animation)
{
	if (!Widget || !Animation)
	{
		return;
	}

	Widget->StopAllAnimations();
	Widget->PlayAnimation(Animation, 0.f, 1, EUMGSequencePlayMode::Forward, 1.f, false);
}
