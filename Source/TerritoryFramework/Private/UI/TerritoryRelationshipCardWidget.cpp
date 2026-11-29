// Copyright HOP TRENDY. All rights reserved.

#include "UI/TerritoryRelationshipCardWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/Texture2D.h"
#include "UI/TerritoryUITheme.h"
#include "UI/TerritoryInteractionAnimation.h"
#include "Widgets/NarrativeCommonButtonBase.h"

#define LOCTEXT_NAMESPACE "TerritoryRelationshipCard"

void UTerritoryRelationshipCardWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	// The card binds its own button here rather than in the graph: a designer duplicating the
	// widget then gets a working card without wiring anything.
	if (!SelectButton)
	{
		// Authored without a button: adopt the first common button in the tree so a card made
		// from an older template still responds.
		WidgetTree->ForEachWidget([this](UWidget* Widget)
		{
			if (!SelectButton)
			{
				if (UNarrativeCommonButtonBase* Candidate = Cast<UNarrativeCommonButtonBase>(Widget))
				{
					SelectButton = Candidate;
				}
			}
		});
	}

	if (SelectButton)
	{
		SelectButton->OnClicked().AddUObject(this, &UTerritoryRelationshipCardWidget::RequestRelationshipSelection);

		// Hover and press are the card's own states: binding them here means every card authored
		// from this class animates, without a graph an author could forget to wire.
		SelectButton->OnHovered().AddUObject(this, &UTerritoryRelationshipCardWidget::HandleSelectButtonHovered);
		SelectButton->OnUnhovered().AddUObject(this, &UTerritoryRelationshipCardWidget::HandleSelectButtonUnhovered);
		SelectButton->OnPressed().AddUObject(this, &UTerritoryRelationshipCardWidget::HandleSelectButtonPressed);
		SelectButton->OnReleased().AddUObject(this, &UTerritoryRelationshipCardWidget::HandleSelectButtonReleased);
	}

	RefreshCard();
	RefreshInteractionState();
}

void UTerritoryRelationshipCardWidget::NativeDestruct()
{
	if (SelectButton)
	{
		SelectButton->OnClicked().RemoveAll(this);
		SelectButton->OnHovered().RemoveAll(this);
		SelectButton->OnUnhovered().RemoveAll(this);
		SelectButton->OnPressed().RemoveAll(this);
		SelectButton->OnReleased().RemoveAll(this);
	}

	// A card that is going away must not paint a portrait for whoever holds the slot next.
	if (PortraitHandle.IsValid())
	{
		PortraitHandle->CancelHandle();
		PortraitHandle.Reset();
	}

	Super::NativeDestruct();
}

void UTerritoryRelationshipCardWidget::InitializeRelationshipCard(const FTerritoryRelationshipSubjectView& InView)
{
	View = InView;
	RefreshCard();
}

FLinearColor UTerritoryRelationshipCardWidget::GetBandColor(ETerritoryRelationshipBand Band)
{
	// The reference's own palette: an ally is green, a rival red, the unread grey. Keeping the
	// mapping in one place means the card and the detail panel cannot drift apart.
	switch (Band)
	{
	case ETerritoryRelationshipBand::Devoted:
		return FLinearColor(0.847f, 0.702f, 0.243f, 1.f); // bright gold
	case ETerritoryRelationshipBand::Trusted:
		return FLinearColor(0.541f, 0.729f, 0.510f, 1.f); // green
	case ETerritoryRelationshipBand::Friendly:
		return FLinearColor(0.325f, 0.686f, 0.404f, 1.f); // deeper green
	case ETerritoryRelationshipBand::Neutral:
		return FLinearColor(0.588f, 0.639f, 0.612f, 1.f); // grey
	case ETerritoryRelationshipBand::Suspicious:
		return FLinearColor(0.871f, 0.639f, 0.235f, 1.f); // amber
	case ETerritoryRelationshipBand::Hostile:
		return FLinearColor(0.784f, 0.290f, 0.259f, 1.f); // red
	case ETerritoryRelationshipBand::Nemesis:
		return FLinearColor(0.588f, 0.153f, 0.180f, 1.f); // deep red
	default:
		return FLinearColor(0.451f, 0.494f, 0.475f, 1.f); // unread: dimmer than neutral
	}
}

void UTerritoryRelationshipCardWidget::SetRelationshipCardSelected(bool bSelected)
{
	bIsSelectedCard = bSelected;
	RefreshCard();
	RefreshInteractionState();
}

void UTerritoryRelationshipCardWidget::SetCardInteractionState(ETerritoryInteractionState State)
{
	InteractionState = State;

	UWidgetAnimation* Animation = nullptr;
	switch (State)
	{
	case ETerritoryInteractionState::Hovered:
		Animation = HoverStateAnimation;
		break;
	case ETerritoryInteractionState::Active:
		Animation = ActiveStateAnimation;
		break;
	default:
		Animation = NormalStateAnimation;
		break;
	}

	PlayTerritoryInteractionAnimation(this, Animation);
}

void UTerritoryRelationshipCardWidget::HandleSelectButtonHovered()
{
	bIsHoveredCard = true;
	RefreshInteractionState();
}

void UTerritoryRelationshipCardWidget::HandleSelectButtonUnhovered()
{
	bIsHoveredCard = false;
	RefreshInteractionState();
}

void UTerritoryRelationshipCardWidget::HandleSelectButtonPressed()
{
	bIsPressedCard = true;
	RefreshInteractionState();
}

void UTerritoryRelationshipCardWidget::HandleSelectButtonReleased()
{
	bIsPressedCard = false;
	RefreshInteractionState();
}

void UTerritoryRelationshipCardWidget::RefreshInteractionState()
{
	// Press wins over hover, and a selected card stays Active after the pointer leaves: the page
	// is still showing this person, so the card must still read as the chosen one.
	const ETerritoryInteractionState Next = (bIsPressedCard || bIsSelectedCard)
		? ETerritoryInteractionState::Active
		: bIsHoveredCard ? ETerritoryInteractionState::Hovered : ETerritoryInteractionState::Normal;

	if (Next != InteractionState)
	{
		SetCardInteractionState(Next);
	}
}

void UTerritoryRelationshipCardWidget::RefreshCard()
{
	const FLinearColor BandColor = GetBandColor(View.Band);

	if (CardSurface)
	{
		// Selected is a frame, not a fill: the card keeps its band colour and the surface says
		// which one the detail panel is describing.
		CardSurface->SetBrushColor(bIsSelectedCard
			? FLinearColor(0.851f, 0.647f, 0.180f, 0.16f)
			: FLinearColor(0.043f, 0.047f, 0.055f, 0.94f));
	}

	if (NameText)
	{
		TerritoryUITheme::ApplyText(NameText, TerritoryTypography::CardTitle, FLinearColor(0.945f, 0.910f, 0.831f, 1.f),
			ETerritoryTextRole::Heading);
		NameText->SetText(View.SubjectName);
	}

	if (SubtitleText)
	{
		// The faction line is the card's second row when the registry names one; otherwise the
		// authored role, and nothing at all when neither exists.
		const FText Subtitle = !View.FactionName.IsEmpty() ? View.FactionName : View.RoleText;
		TerritoryUITheme::ApplyText(SubtitleText, TerritoryTypography::Metadata, FLinearColor(0.635f, 0.686f, 0.659f, 1.f));
		SubtitleText->SetText(Subtitle);
		SubtitleText->SetVisibility(Subtitle.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	}

	if (StatusText)
	{
		TerritoryUITheme::ApplyText(StatusText, TerritoryTypography::Metadata, BandColor, ETerritoryTextRole::Heading);
		StatusText->SetText(View.BandText);
	}

	if (StandingBar)
	{
		StandingBar->SetPercent(View.bStandingKnown ? View.StandingFraction : 0.f);
		StandingBar->SetFillColorAndOpacity(BandColor);
	}

	if (StandingValueText)
	{
		// A signed number, and the word "none" rather than a zero when no choice was recorded:
		// "+0" would read as a measured relationship.
		TerritoryUITheme::ApplyText(StandingValueText, TerritoryTypography::CardTitle, BandColor,
			ETerritoryTextRole::Heading);
		StandingValueText->SetText(View.bStandingKnown
			? FText::FromString(FString::Printf(TEXT("%+d"), View.Standing))
			: LOCTEXT("StandingUnrecorded", "none"));
	}

	ApplyPortrait();

	if (CardSurface)
	{
		// The tint is the band colour at a low strength, so a row of cards reads as a social map
		// at a glance while the surface stays dark enough for the text on it.
		const FLinearColor Surface(0.043f, 0.051f, 0.063f, 0.949f);
		CardSurface->SetBrushColor(FLinearColor(
			FMath::Lerp(Surface.R, BandColor.R, 0.12f),
			FMath::Lerp(Surface.G, BandColor.G, 0.12f),
			FMath::Lerp(Surface.B, BandColor.B, 0.12f),
			Surface.A));
	}
}

void UTerritoryRelationshipCardWidget::RequestRelationshipSelection()
{
	OnRelationshipSelected.Broadcast(View.SubjectId);
}

#undef LOCTEXT_NAMESPACE

void UTerritoryRelationshipCardWidget::NativeOnListItemObjectSet(UObject* ListItemObject)
{
	UTerritoryRelationshipCardObject* Item = Cast<UTerritoryRelationshipCardObject>(ListItemObject);
	if (!Item)
	{
		// An empty slot in a recycling list: show nothing rather than the previous person.
		View = FTerritoryRelationshipSubjectView();
		RefreshCard();
		return;
	}

	InitializeRelationshipCard(Item->GetRelationshipView());
}

void UTerritoryRelationshipCardWidget::ApplyPortrait()
{
	if (!PortraitImage)
	{
		return;
	}

	// Already resident, or nothing is authored for this person.
	UTexture2D* Texture = View.Portrait.IsNull() ? nullptr : View.Portrait.Get();
	if (Texture)
	{
		PortraitImage->SetBrushFromTexture(Texture, false);
		PortraitImage->SetBrushSize(FVector2D(96.f, 96.f));
		PortraitImage->SetVisibility(ESlateVisibility::HitTestInvisible);
		return;
	}

	// No authored face: hide the frame rather than draw an empty box that looks broken.
	PortraitImage->SetVisibility(ESlateVisibility::Collapsed);

	if (View.Portrait.IsNull())
	{
		return;
	}

	const FSoftObjectPath Path = View.Portrait.ToSoftObjectPath();
	if (RequestedPortraitPath == Path && PortraitHandle.IsValid())
	{
		// The same request is already on its way; asking twice would only queue the load twice.
		return;
	}

	RequestedPortraitPath = Path;

	TWeakObjectPtr<UTerritoryRelationshipCardWidget> WeakThis(this);
	PortraitHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
		FStreamableDelegate::CreateWeakLambda(this, [WeakThis, Path]()
		{
			UTerritoryRelationshipCardWidget* Card = WeakThis.Get();
			if (!Card || Card->RequestedPortraitPath != Path)
			{
				// The card was destroyed, or a recycling list already gave it to someone else.
				return;
			}

			Card->ApplyPortrait();
		}));
}

