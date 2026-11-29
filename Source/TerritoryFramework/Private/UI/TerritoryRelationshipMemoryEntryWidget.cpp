// Copyright HOP TRENDY. All Rights Reserved.

#include "UI/TerritoryRelationshipMemoryEntryWidget.h"

#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"

#define LOCTEXT_NAMESPACE "TerritoryRelationshipMemoryEntry"

void UTerritoryRelationshipMemoryEntryWidget::InitializeMemoryEntry(const FText& Headline, const FText& Meta,
	bool bIsLatest, bool bIsLast)
{
	MemoryHeadline = Headline;
	MemoryMeta = Meta;
	bMemoryIsLatest = bIsLatest;
	bMemoryIsLast = bIsLast;

	RefreshMemoryEntry();
}

void UTerritoryRelationshipMemoryEntryWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// The Dossier hands the entry its text while the row is still being built, before these
	// bindings resolve, so the stored entry is drawn again once the widgets exist.
	RefreshMemoryEntry();
}

void UTerritoryRelationshipMemoryEntryWidget::RefreshMemoryEntry()
{
	if (EntryHeadlineText)
	{
		EntryHeadlineText->SetText(MemoryHeadline);
	}

	if (EntryMetaText)
	{
		EntryMetaText->SetText(MemoryMeta);
		EntryMetaText->SetVisibility(MemoryMeta.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}

	if (EntryDot)
	{
		// The newest moment is the one the page is about, so it alone is filled; older memories
		// stay hollow and the rail reads as history rather than as a list of equals.
		EntryDot->SetColorAndOpacity(bMemoryIsLatest
			? FLinearColor(0.898f, 0.769f, 0.427f, 1.f)
			: FLinearColor(0.898f, 0.769f, 0.427f, 0.35f));
		EntryDot->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	}

	if (EntryConnector)
	{
		// The rail ends at the final row instead of running past the last dot into empty space.
		EntryConnector->SetVisibility(bMemoryIsLast ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	}
}

#undef LOCTEXT_NAMESPACE
