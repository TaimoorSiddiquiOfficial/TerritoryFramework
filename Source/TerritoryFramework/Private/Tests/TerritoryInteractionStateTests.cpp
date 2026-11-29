// Copyright (c) Hop Trendy. All rights reserved.

#include "Animation/WidgetAnimation.h"
#include "Misc/AutomationTest.h"
#include "UI/TerritoryInteractionState.h"
#include "UI/TerritoryRelationshipCardWidget.h"
#include "UI/TerritoryRelationshipDetailWidget.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	/** The two widgets that own button states, and the setter each one exposes. */
	struct FInteractionStateContract
	{
		UClass* Class = nullptr;
		const TCHAR* SetterName = TEXT("");
	};

	void TestStateSetter(FAutomationTestBase& Test, const FInteractionStateContract& Contract)
	{
		const FString Label(Contract.Class ? Contract.Class->GetName() : TEXT("null class"));

		const UFunction* Setter = Contract.Class ? Contract.Class->FindFunctionByName(Contract.SetterName) : nullptr;
		Test.TestNotNull(*FString::Printf(TEXT("%s exposes %s so a page or a test can drive the state"), *Label, Contract.SetterName), Setter);

		if (Setter)
		{
			// One parameter, the state enum: a setter that also asked for the widget's internals
			// would not be callable from a probe.
			Test.TestEqual(*FString::Printf(TEXT("%s takes exactly one parameter"), *Label), Setter->NumParms, 1);
		}

		// BindWidgetAnimOptional needs a real UWidgetAnimation property on the class; without one
		// the authored sequence never reaches the widget and the state changes nothing on screen.
		for (const TCHAR* AnimationProperty : { TEXT("NormalStateAnimation"), TEXT("HoverStateAnimation"), TEXT("ActiveStateAnimation") })
		{
			const FProperty* Property = Contract.Class ? Contract.Class->FindPropertyByName(AnimationProperty) : nullptr;
			const FObjectPropertyBase* ObjectProperty = CastField<FObjectPropertyBase>(Property);
			Test.TestNotNull(*FString::Printf(TEXT("%s declares %s"), *Label, AnimationProperty), ObjectProperty);

			if (ObjectProperty)
			{
				Test.TestTrue(*FString::Printf(TEXT("%s binds %s to a widget animation"), *Label, AnimationProperty),
					ObjectProperty->PropertyClass && ObjectProperty->PropertyClass->IsChildOf(UWidgetAnimation::StaticClass()));
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTerritoryInteractionStateContract,
	"TerritoryFramework.Relationships.Behavior.ButtonStatesExposeThreeAuthoredSequences",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTerritoryInteractionStateContract::RunTest(const FString& Parameters)
{
	// Three states with three distinct values: a widget binds one sequence per state, so a
	// duplicate value would silently collapse two of them into one look.
	TestTrue(TEXT("Normal, Hover and Active are distinct"),
		ETerritoryInteractionState::Normal != ETerritoryInteractionState::Hovered
		&& ETerritoryInteractionState::Hovered != ETerritoryInteractionState::Active
		&& ETerritoryInteractionState::Normal != ETerritoryInteractionState::Active);

	TestStateSetter(*this, { UTerritoryRelationshipCardWidget::StaticClass(), TEXT("SetCardInteractionState") });
	TestStateSetter(*this, { UTerritoryRelationshipDetailWidget::StaticClass(), TEXT("SetDetailInteractionState") });

	// The state is the widget's own memory: a widget authored without any sequence still has to
	// remember which state it was asked for, otherwise the next refresh would reset it to Normal.
	UTerritoryRelationshipCardWidget* Card = NewObject<UTerritoryRelationshipCardWidget>();
	TestNotNull(TEXT("a card can be created to hold a state"), Card);

	if (Card)
	{
		TestEqual(TEXT("a fresh card starts Normal"), Card->GetCardInteractionState(), ETerritoryInteractionState::Normal);

		Card->SetCardInteractionState(ETerritoryInteractionState::Hovered);
		TestEqual(TEXT("hover is remembered"), Card->GetCardInteractionState(), ETerritoryInteractionState::Hovered);

		Card->SetCardInteractionState(ETerritoryInteractionState::Active);
		TestEqual(TEXT("active is remembered"), Card->GetCardInteractionState(), ETerritoryInteractionState::Active);

		Card->SetRelationshipCardSelected(true);
		TestEqual(TEXT("a chosen card reads as Active"), Card->GetCardInteractionState(), ETerritoryInteractionState::Active);

		Card->SetRelationshipCardSelected(false);
		TestEqual(TEXT("dropping the choice returns it to Normal"), Card->GetCardInteractionState(), ETerritoryInteractionState::Normal);
	}

	UTerritoryRelationshipDetailWidget* Page = NewObject<UTerritoryRelationshipDetailWidget>();
	TestNotNull(TEXT("a detail page can be created to hold a state"), Page);

	if (Page)
	{
		TestEqual(TEXT("a fresh page starts Normal"), Page->GetDetailInteractionState(), ETerritoryInteractionState::Normal);

		Page->SetDetailInteractionState(ETerritoryInteractionState::Active);
		TestEqual(TEXT("the page remembers Active"), Page->GetDetailInteractionState(), ETerritoryInteractionState::Active);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
