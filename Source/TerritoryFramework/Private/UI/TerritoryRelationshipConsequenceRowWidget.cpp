// Copyright HOP TRENDY. All Rights Reserved.

#include "UI/TerritoryRelationshipConsequenceRowWidget.h"

#include "Components/Image.h"
#include "Components/TextBlock.h"

#define LOCTEXT_NAMESPACE "TerritoryRelationshipConsequenceRow"

void UTerritoryRelationshipConsequenceRowWidget::InitializeConsequenceRow(const FText& Line, bool bConfigured)
{
	ConsequenceLine = Line;
	bConsequenceConfigured = bConfigured;

	RefreshConsequenceRow();
}

void UTerritoryRelationshipConsequenceRowWidget::NativeConstruct()
{
	Super::NativeConstruct();

	RefreshConsequenceRow();
}

void UTerritoryRelationshipConsequenceRowWidget::RefreshConsequenceRow()
{
	if (RowText)
	{
		RowText->SetText(ConsequenceLine);
		// A configured effect is something the player can count on; the explaining line is a
		// caveat and must not read with the same weight.
		RowText->SetColorAndOpacity(bConsequenceConfigured
			? FLinearColor(0.898f, 0.878f, 0.827f, 1.f)
			: FLinearColor(0.541f, 0.565f, 0.549f, 1.f));
	}

	if (RowCheckIcon)
	{
		RowCheckIcon->SetVisibility(bConsequenceConfigured
			? ESlateVisibility::SelfHitTestInvisible
			: ESlateVisibility::Collapsed);
	}

	SetRenderOpacity(bConsequenceConfigured ? 1.f : 0.75f);
}

#undef LOCTEXT_NAMESPACE
