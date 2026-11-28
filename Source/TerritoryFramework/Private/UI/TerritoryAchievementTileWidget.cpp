// Copyright HOP TRENDY. All rights reserved.

#include "UI/TerritoryAchievementTileWidget.h"

#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Engine/Texture2D.h"
#include "UI/TerritoryAchievementTileObject.h"

#define LOCTEXT_NAMESPACE "TerritoryAchievementTile"

void UTerritoryAchievementTileWidget::InitializeAchievementView(const FTerritoryAchievementView& InView)
{
	View = InView;
	RefreshView();
}

FText UTerritoryAchievementTileWidget::GetAchievementNameText(const FTerritoryAchievementView& InView)
{
	if (!InView.bHasDefinition)
	{
		// A renamed or removed achievement still has to be readable: show the leaf of the
		// tag the campaign actually recorded rather than an empty tile.
		return FText::FromString(InView.AchievementTag.IsValid()
			? InView.AchievementTag.ToString().RightChop(InView.AchievementTag.ToString().Find(TEXT("."), ESearchCase::CaseSensitive, ESearchDir::FromEnd) + 1)
			: TEXT("Unknown milestone"));
	}

	if (InView.bHidden && !InView.bUnlocked)
	{
		return LOCTEXT("AchievementHiddenName", "Secret milestone");
	}

	return InView.DisplayName;
}

FText UTerritoryAchievementTileWidget::GetAchievementStatusText(const FTerritoryAchievementView& InView)
{
	if (InView.bUnlocked)
	{
		// The campaign clock, not wall time, so a save reload keeps the same ordering.
		return FText::Format(LOCTEXT("AchievementUnlockedAtFmt", "Earned at T+{0} s"),
			FText::AsNumber(FMath::RoundToInt(InView.UnlockedGameTimeSeconds)));
	}

	if (InView.bHidden)
	{
		return LOCTEXT("AchievementHiddenStatus", "Not earned yet");
	}

	if (InView.ProgressTarget > 1)
	{
		return FText::Format(LOCTEXT("AchievementProgressFmt", "In progress: {0} / {1}"),
			FText::AsNumber(FMath::Min(InView.ProgressCurrent, InView.ProgressTarget)),
			FText::AsNumber(InView.ProgressTarget));
	}

	return LOCTEXT("AchievementLockedStatus", "Not earned yet");
}

FText UTerritoryAchievementTileWidget::GetAchievementDescriptionText(const FTerritoryAchievementView& InView)
{
	if (InView.bHidden && !InView.bUnlocked)
	{
		// Deliberately empty: the authority does not hand out a secret's description.
		return FText::GetEmpty();
	}

	return InView.Description;
}

FLinearColor UTerritoryAchievementTileWidget::GetAchievementTileColor(const FTerritoryAchievementView& InView)
{
	// Locked tiles recede so the earned ones read as a collection at a glance.
	return InView.bUnlocked
		? FLinearColor(0.30f, 0.34f, 0.28f, 1.0f)
		: FLinearColor(0.16f, 0.17f, 0.19f, 1.0f);
}

void UTerritoryAchievementTileWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	RefreshView();
}

void UTerritoryAchievementTileWidget::NativeConstruct()
{
	Super::NativeConstruct();
	RefreshView();
}

void UTerritoryAchievementTileWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
	// The interface's own hook, not a Super call: UUserWidget has no such member, and this
	// path is what forwards the event to Blueprint.
	IUserObjectListEntry::NativeOnListItemObjectSet(ListItemObject);

	if (const UTerritoryAchievementTileObject* Entry = Cast<UTerritoryAchievementTileObject>(ListItemObject))
	{
		InitializeAchievementView(Entry->GetAchievementView());
		return;
	}

	// A recycled tile that was handed nothing must not keep showing the previous row.
	InitializeAchievementView(FTerritoryAchievementView());
}

void UTerritoryAchievementTileWidget::RefreshView()
{
	const bool bHasView = View.AchievementTag.IsValid();

	if (NameText)
	{
		NameText->SetText(bHasView ? GetAchievementNameText(View) : FText::GetEmpty());
	}

	if (StatusText)
	{
		StatusText->SetText(bHasView ? GetAchievementStatusText(View) : FText::GetEmpty());
		StatusText->SetVisibility(bHasView ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (DescriptionText)
	{
		const FText Description = bHasView ? GetAchievementDescriptionText(View) : FText::GetEmpty();
		DescriptionText->SetText(Description);
		DescriptionText->SetVisibility(Description.IsEmpty()
			? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (TileSurface)
	{
		TileSurface->SetBrushColor(bHasView ? GetAchievementTileColor(View) : FLinearColor(0.12f, 0.13f, 0.14f, 1.0f));
	}

	if (LockedOverlay)
	{
		// Only a real, unearned milestone gets the veil; an empty recycled tile must not
		// claim "locked" for an achievement that does not exist.
		LockedOverlay->SetVisibility(bHasView && !View.bUnlocked
			? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}

	if (IconImage)
	{
		// Authored icons are soft references: the grid must not pull every icon into memory
		// to draw the first page.
		UTexture2D* IconTexture = (bHasView && !View.Icon.IsNull()) ? View.Icon.LoadSynchronous() : nullptr;
		if (IconTexture)
		{
			IconImage->SetBrushFromTexture(IconTexture, true);
			IconImage->SetColorAndOpacity(View.bUnlocked
				? FLinearColor::White
				: FLinearColor(0.35f, 0.35f, 0.38f, 1.0f));
		}

		// An Image with an empty brush paints solid white; hide it instead so a milestone
		// without artwork shows the tile surface rather than a white rectangle.
		IconImage->SetVisibility(IconTexture ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}

#undef LOCTEXT_NAMESPACE
