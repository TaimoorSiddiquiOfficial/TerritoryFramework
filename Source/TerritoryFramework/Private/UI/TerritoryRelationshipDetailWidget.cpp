// Copyright (c) Hop Trendy. All rights reserved.

#include "UI/TerritoryRelationshipDetailWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/Texture2D.h"
#include "UI/TerritoryRelationshipConsequenceRowWidget.h"
#include "UI/TerritoryRelationshipLibrary.h"
#include "UI/TerritoryRelationshipMemoryEntryWidget.h"
#include "UI/TerritoryInteractionAnimation.h"
#include "UI/TerritoryRelationshipMeterWidget.h"

#define LOCTEXT_NAMESPACE "TerritoryRelationshipDetail"

namespace
{
	const TCHAR* AxisLabels[] = { TEXT("Trust"), TEXT("Respect"), TEXT("Fear"), TEXT("Affinity") };

	FText AxisHintFor(const int32 AxisIndex)
	{
		switch (AxisIndex)
		{
		case 0: return LOCTEXT("DetailTrustHint", "Does this person trust your word?");
		case 1: return LOCTEXT("DetailRespectHint", "Does this person respect what you have done?");
		case 2: return LOCTEXT("DetailFearHint", "Does this person fear what you could do?");
		default: return LOCTEXT("DetailAffinityHint", "Does this person feel a pull toward you?");
		}
	}

	FText FormatCountedLine(const FTextFormat& Format, const int32 Count, const FText& Tail)
	{
		return FText::Format(Format, FText::AsNumber(Count), Tail);
	}
}

void UTerritoryRelationshipDetailWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// The Dossier builds this page and fills it in the same frame, so the first paint happens
	// once the bindings exist rather than from data set against a half-built tree.
	RefreshDetail();

	if (BackButton)
	{
		BackButton->OnClicked().AddUObject(this, &UTerritoryRelationshipDetailWidget::HandleBackClicked);
		BackButton->OnHovered().AddUObject(this, &UTerritoryRelationshipDetailWidget::HandleBackButtonHovered);
		BackButton->OnUnhovered().AddUObject(this, &UTerritoryRelationshipDetailWidget::HandleBackButtonUnhovered);
		BackButton->OnPressed().AddUObject(this, &UTerritoryRelationshipDetailWidget::HandleBackButtonPressed);
		BackButton->OnReleased().AddUObject(this, &UTerritoryRelationshipDetailWidget::HandleBackButtonReleased);
	}
}

void UTerritoryRelationshipDetailWidget::NativeDestruct()
{
	if (BackButton)
	{
		BackButton->OnClicked().RemoveAll(this);
		BackButton->OnHovered().RemoveAll(this);
		BackButton->OnUnhovered().RemoveAll(this);
		BackButton->OnPressed().RemoveAll(this);
		BackButton->OnReleased().RemoveAll(this);
	}

	Super::NativeDestruct();
}

void UTerritoryRelationshipDetailWidget::SetRelationshipDetail(
	const FTerritoryRelationshipSubjectView& InSubject,
	const TArray<FTerritoryRelationshipMemoryView>& InMemories,
	const TArray<FText>& InConsequences)
{
	Subject = InSubject;
	Memories = InMemories;
	Consequences = InConsequences;

	RefreshDetail();
}

void UTerritoryRelationshipDetailWidget::ShowRelationshipDetail()
{
	SetVisibility(ESlateVisibility::Visible);
	RefreshDetail();
}

void UTerritoryRelationshipDetailWidget::HideRelationshipDetail()
{
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTerritoryRelationshipDetailWidget::RequestBack()
{
	OnBackRequested.Broadcast();
}

void UTerritoryRelationshipDetailWidget::HandleBackClicked()
{
	OnBackRequested.Broadcast();
}

void UTerritoryRelationshipDetailWidget::SetDetailInteractionState(ETerritoryInteractionState State)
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

void UTerritoryRelationshipDetailWidget::HandleBackButtonHovered()
{
	bIsHoveredButton = true;
	RefreshInteractionState();
}

void UTerritoryRelationshipDetailWidget::HandleBackButtonUnhovered()
{
	bIsHoveredButton = false;
	RefreshInteractionState();
}

void UTerritoryRelationshipDetailWidget::HandleBackButtonPressed()
{
	bIsPressedButton = true;
	RefreshInteractionState();
}

void UTerritoryRelationshipDetailWidget::HandleBackButtonReleased()
{
	bIsPressedButton = false;
	RefreshInteractionState();
}

void UTerritoryRelationshipDetailWidget::RefreshInteractionState()
{
	const ETerritoryInteractionState Next = bIsPressedButton
		? ETerritoryInteractionState::Active
		: bIsHoveredButton ? ETerritoryInteractionState::Hovered : ETerritoryInteractionState::Normal;

	if (Next != InteractionState)
	{
		SetDetailInteractionState(Next);
	}
}

void UTerritoryRelationshipDetailWidget::RefreshDetail()
{
	if (NameText)
	{
		NameText->SetText(Subject.SubjectName.IsEmpty()
			? LOCTEXT("DetailSubjectFallback", "Unknown person")
			: Subject.SubjectName);
	}

	if (RoleText)
	{
		RoleText->SetText(Subject.RoleText);
		RoleText->SetVisibility(Subject.RoleText.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}

	if (StoryText)
	{
		FText StoryLine;
		if (Subject.FactCount > 0)
		{
			StoryLine = FText::Format(
				LOCTEXT("DetailStoryLine", "You have crossed paths {0} time(s)  |  last recorded {1}"),
				FText::AsNumber(Subject.FactCount),
				UTerritoryRelationshipLibrary::GetRelativeTimeText(this, Subject.LastFactGameTimeSeconds));
		}
		StoryText->SetText(StoryLine);
		StoryText->SetVisibility(StoryLine.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}

	if (Portrait)
	{
		UTexture2D* const PortraitTexture = Subject.Portrait.LoadSynchronous();
		if (PortraitTexture)
		{
			Portrait->SetBrushFromTexture(PortraitTexture, false);
			Portrait->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			Portrait->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	const bool bStandingKnown = Subject.bStandingKnown;
	const FLinearColor BandColor = UTerritoryRelationshipLibrary::GetBandColor(Subject.Band);

	if (StatusPill)
	{
		StatusPill->SetBrushColor(FLinearColor(BandColor.R, BandColor.G, BandColor.B, 0.16f));
	}

	if (StatusIcon)
	{
		const FName IconName = UTerritoryRelationshipLibrary::GetBandIconName(Subject.Band);
		if (const TSoftObjectPtr<UTexture2D> Icon = UTerritoryRelationshipLibrary::GetIconTexture(IconName); !Icon.IsNull())
		{
			StatusIcon->SetBrushFromTexture(Icon.LoadSynchronous(), false);
			StatusIcon->SetColorAndOpacity(FLinearColor(BandColor.R, BandColor.G, BandColor.B, 1.f));
			StatusIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		else
		{
			StatusIcon->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (StatusText)
	{
		StatusText->SetText(bStandingKnown
			? UTerritoryRelationshipLibrary::GetBandDisplayText(Subject.Band)
			: LOCTEXT("DetailStatusUnknown", "Not met"));
		StatusText->SetColorAndOpacity(FSlateColor(bStandingKnown ? BandColor : FLinearColor(0.62f, 0.66f, 0.63f, 1.f)));
	}

	if (StandingText)
	{
		const FText StandingLine = bStandingKnown
			? FText::Format(LOCTEXT("DetailStandingLine", "{0} standing from {1} remembered choice(s)"),
				FText::AsNumber(Subject.Standing), FText::AsNumber(Subject.StandingChangeCount))
			: LOCTEXT("DetailStandingUnknown", "No choice has moved this relationship yet");
		StandingText->SetText(StandingLine);
	}

	if (StandingBar)
	{
		const float Normalized = FMath::Clamp(static_cast<float>(Subject.Standing) / 100.f, 0.f, 1.f);
		StandingBar->SetPercent(bStandingKnown ? Normalized : 0.f);
		StandingBar->SetFillColorAndOpacity(bStandingKnown ? BandColor : FLinearColor(0.35f, 0.38f, 0.36f, 1.f));
	}

	if (DimensionsBox)
	{
		DimensionsBox->ClearChildren();

		TSubclassOf<UTerritoryRelationshipMeterWidget> MeterClass = RelationshipMeterWidgetClass;
		if (!MeterClass)
		{
			MeterClass = LoadClass<UTerritoryRelationshipMeterWidget>(
				nullptr, TEXT("/Game/TerritoryFramework/UI/WBP_RelationshipMeter.WBP_RelationshipMeter_C"));
		}

		for (int32 AxisIndex = 0; AxisIndex < 4; ++AxisIndex)
		{
			const int32 AxisValues[] = { Subject.Dimensions.Trust, Subject.Dimensions.Respect,
			Subject.Dimensions.Fear, Subject.Dimensions.Affinity };
		const int32 Value = AxisValues[AxisIndex];
			const FText Label = FText::FromString(FString(AxisLabels[AxisIndex]));
			const FText Hint = AxisHintFor(AxisIndex);
			const FName IconName = UTerritoryRelationshipLibrary::GetDimensionIconName(AxisIndex);

			if (MeterClass)
			{
				UTerritoryRelationshipMeterWidget* Meter = CreateWidget<UTerritoryRelationshipMeterWidget>(this, MeterClass);
				if (Meter)
				{
					Meter->InitializeRelationshipMeter(Label, Value, Subject.Dimensions.bRecorded, Hint, IconName);
					// A rail that spans the panel reads as a divider; the reference keeps each bar the
					// width of a number's worth of rail and leaves the rest of the row to the label.
					USizeBox* MeterFrame = NewObject<USizeBox>(this);
					MeterFrame->SetWidthOverride(320.f);
					MeterFrame->AddChild(Meter);
					if (UVerticalBoxSlot* MeterSlot = DimensionsBox->AddChildToVerticalBox(MeterFrame))
					{
						MeterSlot->SetPadding(FMargin(0.f, 1.f, 0.f, 1.f));
						MeterSlot->SetHorizontalAlignment(HAlign_Left);
					}
				}
			}
			else
			{
				UTextBlock* LabelText = NewObject<UTextBlock>(this);
				LabelText->SetText(FormatCountedLine(LOCTEXT("DetailAxisFallback", "{0}: {1}"),
					Value, FText::FromString(FString(AxisLabels[AxisIndex]))));
				DimensionsBox->AddChildToVerticalBox(LabelText);
			}
		}
	}

	const bool bHasFaction = Subject.FactionTag.IsValid() || !Subject.FactionName.IsEmpty();

	if (FactionCaptionText)
	{
		FactionCaptionText->SetVisibility(bHasFaction ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	if (FactionIcon)
	{
		if (bHasFaction)
		{
			if (const TSoftObjectPtr<UTexture2D> Icon = UTerritoryRelationshipLibrary::GetIconTexture(TEXT("users")); !Icon.IsNull())
			{
				FactionIcon->SetBrushFromTexture(Icon.LoadSynchronous(), false);
				FactionIcon->SetVisibility(ESlateVisibility::HitTestInvisible);
			}
		}
		else
		{
			FactionIcon->SetVisibility(ESlateVisibility::Collapsed);
		}
	}

	if (FactionText)
	{
		FText FactionLine;
		if (bHasFaction)
		{
			FactionLine = Subject.FactionName.IsEmpty()
				? UTerritoryRelationshipLibrary::GetTagDisplayText(Subject.FactionTag)
				: Subject.FactionName;

			if (Subject.bFactionReputationKnown)
			{
				FactionLine = FText::Format(LOCTEXT("DetailFactionWithReputation", "{0}  |  reputation {1}"),
					FactionLine, FText::AsNumber(Subject.FactionReputation));
			}
		}
		FactionText->SetText(FactionLine);
		FactionText->SetVisibility(FactionLine.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	}

	const bool bHasInteraction = Memories.Num() > 0;

	if (LastCaptionText)
	{
		LastCaptionText->SetVisibility(bHasInteraction ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	if (LastText)
	{
		LastText->SetText(bHasInteraction ? Memories[0].Headline : FText::GetEmpty());
		LastText->SetVisibility(bHasInteraction ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	if (LastTimeText)
	{
		LastTimeText->SetText(bHasInteraction ? Memories[0].RelativeTimeText : FText::GetEmpty());
		LastTimeText->SetVisibility(bHasInteraction ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	if (MemoriesHeaderText)
	{
		MemoriesHeaderText->SetText(FText::Format(
			LOCTEXT("DetailMemoriesHeader", "Memory  |  {0} fact(s) kept"), FText::AsNumber(Subject.FactCount)));
	}

	if (MemoriesBox)
	{
		MemoriesBox->ClearChildren();

		TSubclassOf<UTerritoryRelationshipMemoryEntryWidget> EntryClass = MemoryEntryWidgetClass;
		if (!EntryClass)
		{
			EntryClass = LoadClass<UTerritoryRelationshipMemoryEntryWidget>(
				nullptr, TEXT("/Game/TerritoryFramework/UI/WBP_RelationshipMemoryEntry.WBP_RelationshipMemoryEntry_C"));
		}

		if (EntryClass)
		{
			for (int32 MemoryIndex = 0; MemoryIndex < Memories.Num(); ++MemoryIndex)
			{
				UTerritoryRelationshipMemoryEntryWidget* Entry = CreateWidget<UTerritoryRelationshipMemoryEntryWidget>(this, EntryClass);
				if (!Entry)
				{
					continue;
				}

				Entry->InitializeMemoryEntry(
					Memories[MemoryIndex].Headline,
					Memories[MemoryIndex].RelativeTimeText,
					MemoryIndex == 0,
					MemoryIndex == Memories.Num() - 1);

				if (UVerticalBoxSlot* EntrySlot = MemoriesBox->AddChildToVerticalBox(Entry))
				{
					EntrySlot->SetPadding(FMargin(0.f, 2.f, 0.f, 2.f));
				}
			}
		}
	}

	if (MemoriesEmptyText)
	{
		MemoriesEmptyText->SetVisibility(Memories.Num() == 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	if (BackButton)
	{
		// The label lives here, not in the asset: the Dossier's other buttons are set the same
		// way, so a shell edit cannot leave a placeholder on screen.
		BackButton->SetButtonText(LOCTEXT("DetailBackButton", "Back to the directory"));
		// A full-width bar reads as the page's primary action; this is navigation, so it sits at
		// the bottom left at its natural size.
		if (UVerticalBoxSlot* BackSlot = Cast<UVerticalBoxSlot>(BackButton->Slot))
		{
			BackSlot->SetHorizontalAlignment(HAlign_Left);
			BackSlot->SetVerticalAlignment(VAlign_Center);
			BackSlot->SetPadding(FMargin(0.f, 14.f, 0.f, 4.f));
		}
	}

	if (ConsequencesHeaderText)
	{
		ConsequencesHeaderText->SetText(LOCTEXT("DetailConsequencesHeader", "Consequences"));
	}

	if (ConsequencesBox)
	{
		ConsequencesBox->ClearChildren();

		TSubclassOf<UTerritoryRelationshipConsequenceRowWidget> RowClass = ConsequenceRowWidgetClass;
		if (!RowClass)
		{
			RowClass = LoadClass<UTerritoryRelationshipConsequenceRowWidget>(
				nullptr, TEXT("/Game/TerritoryFramework/UI/WBP_RelationshipConsequenceRow.WBP_RelationshipConsequenceRow_C"));
		}

		if (RowClass)
		{
			for (const FText& Line : Consequences)
			{
				UTerritoryRelationshipConsequenceRowWidget* Row = CreateWidget<UTerritoryRelationshipConsequenceRowWidget>(this, RowClass);
				if (!Row)
				{
					continue;
				}

				Row->InitializeConsequenceRow(Line, true);
				if (UVerticalBoxSlot* RowSlot = ConsequencesBox->AddChildToVerticalBox(Row))
				{
					RowSlot->SetPadding(FMargin(0.f, 1.f, 0.f, 1.f));
				}
			}
		}
	}

	if (ConsequencesEmptyText)
	{
		ConsequencesEmptyText->SetVisibility(Consequences.Num() == 0 ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}

	SetVisibility(Subject.SubjectId.IsValid() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

#undef LOCTEXT_NAMESPACE
