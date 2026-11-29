// Copyright HOP TRENDY. All Rights Reserved.

#include "UI/TerritoryRelationshipMeterWidget.h"

#include "Core/TerritoryTypes.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"

#define LOCTEXT_NAMESPACE "TerritoryRelationshipMeter"

void UTerritoryRelationshipMeterWidget::InitializeRelationshipMeter(const FText& Label, int32 Value, bool bKnown,
	const FText& AxisHint)
{
	MeterLabel = Label;
	MeterValue = FMath::Clamp(Value, MeterMinimum, MeterMaximum);
	bMeterKnown = bKnown;
	MeterHint = AxisHint;

	RefreshMeter();
}

float UTerritoryRelationshipMeterWidget::GetMeterFraction() const
{
	if (!bMeterKnown)
	{
		return 0.f;
	}

	// The rail is bipolar, so the fill shows how far the axis has travelled from zero rather than
	// where it sits between the two ends: a bar that is half full means "moderately", and the
	// colour says which direction the feeling went.
	return FMath::Clamp(static_cast<float>(FMath::Abs(MeterValue)) / static_cast<float>(MeterMaximum), 0.f, 1.f);
}

FLinearColor UTerritoryRelationshipMeterWidget::GetMeterFillColor() const
{
	if (!bMeterKnown)
	{
		// An unrecorded axis is a rail that has not been walked, not a neutral feeling.
		return FLinearColor(0.35f, 0.36f, 0.34f, 1.f);
	}

	if (MeterValue > 0)
	{
		return FLinearColor(0.84f, 0.70f, 0.36f, 1.f);
	}

	if (MeterValue < 0)
	{
		return FLinearColor(0.72f, 0.28f, 0.26f, 1.f);
	}

	return FLinearColor(0.55f, 0.55f, 0.52f, 1.f);
}

void UTerritoryRelationshipMeterWidget::NativeConstruct()
{
	Super::NativeConstruct();

	// The values were stored before the bindings existed: draw them now.
	RefreshMeter();
}

void UTerritoryRelationshipMeterWidget::RefreshMeter()
{
	if (MeterLabelText)
	{
		MeterLabelText->SetText(MeterLabel);
	}

	if (MeterBar)
	{
		MeterBar->SetPercent(GetMeterFraction());
		MeterBar->SetFillColorAndOpacity(GetMeterFillColor());
	}

	FText ValueText;
	if (!bMeterKnown)
	{
		// A dash, not a zero: the campaign has not recorded this axis yet.
		ValueText = NSLOCTEXT("TerritoryRelationshipMeter", "MeterUnknown", "--");
	}
	else if (MeterValue > 0)
	{
		ValueText = FText::FromString(FString::Printf(TEXT("+%d"), MeterValue));
	}
	else
	{
		ValueText = FText::AsNumber(MeterValue);
	}

	if (MeterLabelText)
	{
		// The reading lives on the label row: a bar on its own tells a reader nothing precise, and a
		// separate value block can end up outside a narrow column.
		const FTextFormat LabelWithValue = LOCTEXT("MeterLabelWithValue", "{0}  {1}");
		MeterLabelText->SetText(FText::Format(LabelWithValue, MeterLabel, ValueText));
	}
	else if (MeterValueText)
	{
		// A skin without a label row still gets the number.
		MeterValueText->SetText(ValueText);
	}

	// An axis with nothing recorded is dimmed as well as empty: a full-width light rail would
	// otherwise read as a filled meter, which is the opposite of "unknown".
	SetRenderOpacity(bMeterKnown ? 1.f : 0.55f);

	if (!MeterHint.IsEmpty())
	{
		SetToolTipText(MeterHint);
	}
}

#undef LOCTEXT_NAMESPACE
