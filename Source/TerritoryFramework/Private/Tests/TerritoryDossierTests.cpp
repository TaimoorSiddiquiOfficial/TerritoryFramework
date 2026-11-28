#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "GameplayTagContainer.h"
#include "UI/TerritoryDossierEntryObject.h"
#include "UI/TerritoryDossierTypes.h"
#include "UI/TerritoryDossierWidget.h"

namespace
{
	/** Tag from the running tag registry; an unregistered tag stays invalid instead of crashing. */
	FGameplayTag DossierTag(const TCHAR* TagName)
	{
		return FGameplayTag::RequestGameplayTag(FName(TagName), /*ErrorIfNotFound=*/false);
	}

	FTerritoryDossierRecordView MakeDossierView(
		const FGameplayTag EvidenceTag,
		const FGuid SubjectId,
		const FGameplayTag Faction,
		const FGameplayTag Territory,
		const int32 Weight,
		const double GameTimeSeconds)
	{
		FTerritoryDossierRecordView View;
		View.EvidenceTag = EvidenceTag;
		View.Category = UTerritoryDossierWidget::ResolveDossierCategory(EvidenceTag);
		View.SubjectId = SubjectId;
		View.InstigatorFaction = Faction;
		View.SourceTerritory = Territory;
		View.Weight = Weight;
		View.GameTimeSeconds = GameTimeSeconds;
		return View;
	}
}

/**
 * The Dossier is Abstract, so its instance surface cannot be constructed in a unit world here.
 * These tests pin the two halves that decide what a player reads: which drawer a fact lands in,
 * and the text a row shows. The ledger projection itself is covered by the evidence ledger tests.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTFDossierCategoryMapping,
	"TerritoryFramework.Dossier.Behavior.CategoriesFollowTheEvidenceTagFamily",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTFDossierCategoryMapping::RunTest(const FString& Parameters)
{
	const FGameplayTag CaptureCommitted = DossierTag(TEXT("Territory.Evidence.Capture.Committed"));
	const FGameplayTag GuardKilled = DossierTag(TEXT("Territory.Evidence.Combat.GuardKilled"));
	const FGameplayTag StealthExposed = DossierTag(TEXT("Territory.Evidence.Stealth.Exposed"));
	const FGameplayTag TreatySigned = DossierTag(TEXT("Territory.Evidence.Treaty.Signed"));
	const FGameplayTag QuestCompleted = DossierTag(TEXT("Territory.Evidence.Tales.QuestCompleted"));

	if (!CaptureCommitted.IsValid() || !GuardKilled.IsValid() || !StealthExposed.IsValid()
		|| !TreatySigned.IsValid() || !QuestCompleted.IsValid())
	{
		AddError(TEXT("The Territory.Evidence.* tags are not registered in this run, so the drawer mapping cannot be verified"));
		return false;
	}

	TestEqual(TEXT("Capture facts land in the Control drawer"),
		UTerritoryDossierWidget::ResolveDossierCategory(CaptureCommitted), ETerritoryDossierCategory::Control);
	TestEqual(TEXT("Combat facts land in the Conflict drawer"),
		UTerritoryDossierWidget::ResolveDossierCategory(GuardKilled), ETerritoryDossierCategory::Conflict);
	TestEqual(TEXT("Stealth facts land in the Stealth drawer"),
		UTerritoryDossierWidget::ResolveDossierCategory(StealthExposed), ETerritoryDossierCategory::Stealth);
	TestEqual(TEXT("Treaty facts land in the Diplomacy drawer"),
		UTerritoryDossierWidget::ResolveDossierCategory(TreatySigned), ETerritoryDossierCategory::Diplomacy);
	TestEqual(TEXT("Tales facts land in the Tales drawer"),
		UTerritoryDossierWidget::ResolveDossierCategory(QuestCompleted), ETerritoryDossierCategory::Tales);

	const FGameplayTag UnknownFamily = DossierTag(TEXT("Territory.Evidence"));
	TestEqual(TEXT("A fact outside every known family is not invented into one"),
		UTerritoryDossierWidget::ResolveDossierCategory(UnknownFamily), ETerritoryDossierCategory::All);
	TestEqual(TEXT("An invalid tag is not invented into a drawer either"),
		UTerritoryDossierWidget::ResolveDossierCategory(FGameplayTag()), ETerritoryDossierCategory::All);

	TestTrue(TEXT("The All filter admits every drawer"),
		UTerritoryDossierWidget::MatchesDossierFilter(ETerritoryDossierCategory::All, ETerritoryDossierCategory::Conflict));
	TestTrue(TEXT("A specific filter admits its own drawer"),
		UTerritoryDossierWidget::MatchesDossierFilter(ETerritoryDossierCategory::Conflict, ETerritoryDossierCategory::Conflict));
	TestFalse(TEXT("A specific filter rejects another drawer"),
		UTerritoryDossierWidget::MatchesDossierFilter(ETerritoryDossierCategory::Conflict, ETerritoryDossierCategory::Diplomacy));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTFDossierRecordText,
	"TerritoryFramework.Dossier.Behavior.RecordTextStaysTraceable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTFDossierRecordText::RunTest(const FString& Parameters)
{
	const FGameplayTag GuardKilled = DossierTag(TEXT("Territory.Evidence.Combat.GuardKilled"));
	const FGameplayTag AttackerKilled = DossierTag(TEXT("Territory.Evidence.Combat.AttackerKilled"));
	const FGameplayTag Faction = DossierTag(TEXT("Narrative.Factions.Bandits"));
	const FGameplayTag Territory = DossierTag(TEXT("Territory.HavenReach.MarketSquare.Blacksmith"));

	if (!GuardKilled.IsValid() || !AttackerKilled.IsValid() || !Faction.IsValid() || !Territory.IsValid())
	{
		AddError(TEXT("Tags needed to format a Dossier row are missing from the registry in this run"));
		return false;
	}

	const FGuid SubjectId = FGuid::NewGuid();
	const FTerritoryDossierRecordView View = MakeDossierView(
		GuardKilled, SubjectId, Faction, Territory, /*Weight=*/ 7, /*GameTimeSeconds=*/ 1234.5);

	const FText Headline = UTerritoryDossierWidget::GetEvidenceHeadlineText(View);
	const FText OtherHeadline = UTerritoryDossierWidget::GetEvidenceHeadlineText(
		MakeDossierView(AttackerKilled, SubjectId, Faction, Territory, 7, 1234.5));

	TestFalse(TEXT("A known fact gets a headline"), Headline.IsEmpty());
	TestFalse(TEXT("Two different facts do not share a headline"), Headline.EqualTo(OtherHeadline));

	const FString Meta = UTerritoryDossierWidget::GetEvidenceMetaText(View).ToString();
	TestTrue(TEXT("The row names the faction the fact is attributed to"), Meta.Contains(TEXT("Bandits")));
	TestTrue(TEXT("The row names the Territory the fact happened in"), Meta.Contains(TEXT("Blacksmith")));
	TestTrue(TEXT("The row carries the subject identity"), Meta.Contains(SubjectId.ToString(EGuidFormats::Short)));
	TestTrue(TEXT("The row carries the campaign time"), Meta.Contains(TEXT("1234.5")));

	// A fact without a Territory or a subject still renders; it must not print empty separators as
	// if data were missing in a way the player cannot act on.
	const FTerritoryDossierRecordView Bare = MakeDossierView(GuardKilled, FGuid(), FGameplayTag(), FGameplayTag(), 1, 10.0);
	const FString BareMeta = UTerritoryDossierWidget::GetEvidenceMetaText(Bare).ToString();
	TestFalse(TEXT("A bare fact still shows its campaign time"), BareMeta.IsEmpty());
	TestFalse(TEXT("A bare fact does not print an empty faction slot"), BareMeta.Contains(TEXT("  |  |  ")));

	// An unfamiliar producer must stay visible instead of being flattened into a generic label.
	const FGameplayTag CustomFact = FGameplayTag::RequestGameplayTag(FName(TEXT("Territory.Evidence.Custom.Unmapped")), false);
	if (CustomFact.IsValid())
	{
		const FText CustomHeadline = UTerritoryDossierWidget::GetEvidenceHeadlineText(
			MakeDossierView(CustomFact, SubjectId, Faction, Territory, 1, 10.0));
		TestEqual(TEXT("An unmapped fact shows its own leaf name"),
			CustomHeadline.ToString(), FString(TEXT("Unmapped")));
	}

	return true;
}

/**
 * The drawer set is the screen's navigation contract: the switcher pages, the tab buttons and the
 * empty-state copy all key off ETerritoryDossierDrawer, so a drawer without its own name or its own
 * honest explanation would ship a page a player cannot read or cannot trust.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTFDossierDrawerContract,
	"TerritoryFramework.Dossier.Behavior.EveryDrawerHasItsOwnNameAndHonestEmptyState",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTFDossierDrawerContract::RunTest(const FString& Parameters)
{
	const ETerritoryDossierDrawer Drawers[] = {
		ETerritoryDossierDrawer::History,
		ETerritoryDossierDrawer::Collectibles,
		ETerritoryDossierDrawer::Relationships,
		ETerritoryDossierDrawer::Logs,
		ETerritoryDossierDrawer::Statistics,
		ETerritoryDossierDrawer::Achievements,
		ETerritoryDossierDrawer::Lore
	};

	TSet<FString> Names;
	TSet<FString> Placeholders;
	int32 ExpectedIndex = 0;

	for (const ETerritoryDossierDrawer Drawer : Drawers)
	{
		// The switcher index is the raw enum value, so the enum order IS the page order.
		TestEqual(TEXT("The drawer maps onto its own switcher page"),
			UTerritoryDossierWidget::GetSwitcherIndexForDrawer(Drawer), ExpectedIndex);
		++ExpectedIndex;

		const FString Name = UTerritoryDossierWidget::GetDossierDrawerText(Drawer).ToString();
		TestFalse(TEXT("Every drawer has a tab name"), Name.IsEmpty());
		TestFalse(TEXT("No two drawers share a tab name"), Names.Contains(Name));
		Names.Add(Name);

		const FString Placeholder = UTerritoryDossierWidget::GetDossierPlaceholderText(Drawer).ToString();
		TestFalse(TEXT("Every drawer explains its own empty state"), Placeholder.IsEmpty());
		// Sharing copy would let one page quietly claim another page's data exists.
		TestFalse(TEXT("No two drawers share empty-state copy"), Placeholders.Contains(Placeholder));
		Placeholders.Add(Placeholder);
	}

	TestEqual(TEXT("The drawer enum carries exactly the authored pages"),
		static_cast<int32>(ETerritoryDossierDrawer::Lore), 6);

	return true;
}

/**
 * The reference dashboard filters the timeline with a chip row, so every category needs its own
 * chip label, its own derived family and a subject/time readout a card can print as its own column.
 * A missing or shared label would make two filters indistinguishable to the player.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FTFDossierCategoryContractTest,
	"TerritoryFramework.Dossier.Contract.EveryCategoryHasItsOwnChipAndCardText",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTFDossierCategoryContractTest::RunTest(const FString& Parameters)
{
	const ETerritoryDossierCategory Categories[] = {
		ETerritoryDossierCategory::All,
		ETerritoryDossierCategory::Control,
		ETerritoryDossierCategory::Conflict,
		ETerritoryDossierCategory::Stealth,
		ETerritoryDossierCategory::Diplomacy,
		ETerritoryDossierCategory::Tales
	};

	TSet<FString> Labels;
	for (const ETerritoryDossierCategory Category : Categories)
	{
		const FString Label = UTerritoryDossierWidget::GetDossierCategoryText(Category).ToString();
		TestFalse(TEXT("Every category has a chip label"), Label.IsEmpty());
		TestFalse(TEXT("No two categories share a chip label"), Labels.Contains(Label));
		Labels.Add(Label);
	}

	TestEqual(TEXT("The chip row carries one chip per category"),
		Labels.Num(), static_cast<int32>(UE_ARRAY_COUNT(Categories)));

	// The filter must keep every category visible under All and separate under a specific chip.
	for (const ETerritoryDossierCategory Category : Categories)
	{
		TestTrue(TEXT("All Evidence keeps every category"),
			UTerritoryDossierWidget::MatchesDossierFilter(ETerritoryDossierCategory::All, Category));
	}
	TestFalse(TEXT("A specific chip hides the other families"),
		UTerritoryDossierWidget::MatchesDossierFilter(ETerritoryDossierCategory::Control, ETerritoryDossierCategory::Conflict));

	// The category is derived from the evidence tag, never stored, so the tag family IS the filter.
	const FGameplayTag CaptureTag = DossierTag(TEXT("Territory.Evidence.Capture.Committed"));
	const FGameplayTag GuardKilledTag = DossierTag(TEXT("Territory.Evidence.Combat.GuardKilled"));
	const FGameplayTag ExposedTag = DossierTag(TEXT("Territory.Evidence.Stealth.Exposed"));
	const FGameplayTag TreatyTag = DossierTag(TEXT("Territory.Evidence.Treaty.Signed"));
	const FGameplayTag QuestTag = DossierTag(TEXT("Territory.Evidence.Tales.QuestCompleted"));

	TestEqual(TEXT("Capture facts read as control"),
		UTerritoryDossierWidget::ResolveDossierCategory(CaptureTag), ETerritoryDossierCategory::Control);
	TestEqual(TEXT("Guard deaths read as conflict"),
		UTerritoryDossierWidget::ResolveDossierCategory(GuardKilledTag), ETerritoryDossierCategory::Conflict);
	TestEqual(TEXT("Exposures read as stealth"),
		UTerritoryDossierWidget::ResolveDossierCategory(ExposedTag), ETerritoryDossierCategory::Stealth);
	TestEqual(TEXT("Treaties read as diplomacy"),
		UTerritoryDossierWidget::ResolveDossierCategory(TreatyTag), ETerritoryDossierCategory::Diplomacy);
	TestEqual(TEXT("Quest completions read as tales"),
		UTerritoryDossierWidget::ResolveDossierCategory(QuestTag), ETerritoryDossierCategory::Tales);

	const FGuid Subject = FGuid::NewGuid();
	const FTerritoryDossierRecordView WithSubject = MakeDossierView(
		CaptureTag, Subject, DossierTag(TEXT("Narrative.Factions.Heroes")),
		DossierTag(TEXT("Territory.HavenReach.MarketSquare.Blacksmith")), 50, 1794.8);
	const FTerritoryDossierRecordView WithoutSubject = MakeDossierView(
		TreatyTag, FGuid(), FGameplayTag(), FGameplayTag(), 20, 12.0);

	// The entity column names the place and the subject: a raw short GUID told a player
	// nothing, and the leaf of the subject's own territory tag is already meaningful.
	const FString EntityText = UTerritoryDossierWidget::GetEvidenceEntityText(WithSubject).ToString();
	TestTrue(TEXT("The entity column names the territory"),
		EntityText.Contains(TEXT("Blacksmith")));
	TestTrue(TEXT("The entity column prints the subject id"),
		EntityText.Contains(Subject.ToString(EGuidFormats::Digits).Left(8).ToUpper()));
	TestFalse(TEXT("A fact about no subject says so instead of printing an empty id"),
		UTerritoryDossierWidget::GetEvidenceEntityText(WithoutSubject).ToString().IsEmpty());
	TestNotEqual(TEXT("An empty subject is not printed as a blank id"),
		UTerritoryDossierWidget::GetEvidenceEntityText(WithoutSubject).ToString(),
		FGuid().ToString(EGuidFormats::Short));

	// Campaign time, not wall clock: the same save must read the same way after a reload.
	TestTrue(TEXT("The time column carries the campaign moment"),
		UTerritoryDossierWidget::GetEvidenceTimeText(WithSubject).ToString().Contains(TEXT("1795")));

	// The ListView hand-off: the shell builds entries, the row reads them back.
	UTerritoryDossierEntryObject* Entry = NewObject<UTerritoryDossierEntryObject>(GetTransientPackage());
	TestNotNull(TEXT("An entry can be created for the list"), Entry);
	TestFalse(TEXT("A fresh entry carries no fact"), Entry->HasDossierRecord());

	Entry->SetDossierRecord(WithSubject);
	TestTrue(TEXT("An entry with an evidence tag carries a fact"), Entry->HasDossierRecord());
	TestEqual(TEXT("The entry round-trips the weight"), Entry->GetDossierRecord().Weight, 50);
	TestTrue(TEXT("The entry round-trips the subject"), Entry->GetDossierRecord().SubjectId == Subject);
	TestEqual(TEXT("The entry round-trips the derived category"),
		Entry->GetDossierRecord().Category, ETerritoryDossierCategory::Control);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
