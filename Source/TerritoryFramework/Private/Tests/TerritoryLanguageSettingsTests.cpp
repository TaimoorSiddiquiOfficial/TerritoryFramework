// Copyright HOP TRENDY. All rights reserved.

#include "Core/TerritoryGameUserSettings.h"

#include "Async/Async.h"
#include "HAL/Event.h"
#include "HAL/PlatformProcess.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace TerritoryLanguageSettingsTests
{
	/** The culture the editor was started in, so a test can put it back. */
	FString GetActiveCultureName()
	{
		const FCulturePtr Culture = FInternationalization::Get().GetCurrentCulture();
		return Culture.IsValid() ? Culture->GetName() : FString();
	}

	/**
	 * Picking a language changes the localization manager's tables, and that map is not
	 * thread safe: an automation test runs on a worker thread, so switching the culture
	 * from there races the game thread and the MTA access detector reports a handled
	 * ensure, which the automation framework then counts as a test failure. The switch
	 * therefore happens on the game thread, exactly as it does when a player applies
	 * settings.
	 */
	bool ApplyLanguageOnGameThread(UTerritoryGameUserSettings* Settings, const FString& CultureName)
	{
		if (IsInGameThread())
		{
			return Settings->SetLanguage(CultureName);
		}

		bool bApplied = false;
		FEvent* Done = FPlatformProcess::GetSynchEventFromPool();
		AsyncTask(ENamedThreads::GameThread, [Settings, &CultureName, &bApplied, Done]()
		{
			bApplied = Settings->SetLanguage(CultureName);
			Done->Trigger();
		});
		Done->Wait();
		FPlatformProcess::ReturnSynchEventToPool(Done);
		return bApplied;
	}
}

/**
 * The languages a build offers come from the compiled localisation metadata, not
 * from a hardcoded list: the project ships `pt-PT` and `pt-BR` next to the native
 * `en`, and the settings must show exactly those.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryShippedLanguagesTest,
	"TerritoryFramework.Language.Settings.ShippedCulturesComeFromTheCompiledMetadata",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryShippedLanguagesTest::RunTest(const FString& Parameters)
{
	const UTerritoryGameUserSettings* Settings = GetDefault<UTerritoryGameUserSettings>();
	if (!TestNotNull(TEXT("The project's game user settings exist"), Settings))
	{
		return false;
	}

	const TArray<FString> Languages = Settings->GetAvailableLanguages();
	TestTrue(TEXT("The native culture is offered first"), Languages.Num() > 0 && Languages[0] == TEXT("en"));
	TestTrue(TEXT("European Portuguese is offered"), Languages.Contains(TEXT("pt-PT")));
	TestTrue(TEXT("Brazilian Portuguese is offered"), Languages.Contains(TEXT("pt-BR")));

	TestTrue(TEXT("An offered culture is reported as available"), Settings->IsLanguageAvailable(TEXT("pt-PT")));
	TestTrue(TEXT("Availability ignores case"), Settings->IsLanguageAvailable(TEXT("PT-pt")));
	TestFalse(TEXT("A culture the build does not ship is refused"), Settings->IsLanguageAvailable(TEXT("xx-XX")));
	TestFalse(TEXT("An empty culture is never available"), Settings->IsLanguageAvailable(FString()));

	return true;
}

/** A stale or hand-edited config value must not move the game into a language it cannot show. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryUnknownLanguageTest,
	"TerritoryFramework.Language.Settings.UnknownCultureIsRefusedWithoutChangingTheActiveCulture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryUnknownLanguageTest::RunTest(const FString& Parameters)
{
	UTerritoryGameUserSettings* Settings = NewObject<UTerritoryGameUserSettings>();
	if (!TestNotNull(TEXT("A settings instance can be created"), Settings))
	{
		return false;
	}

	const FString CultureBefore = TerritoryLanguageSettingsTests::GetActiveCultureName();
	const FString LanguageBefore = Settings->GetLanguage();

	TestFalse(TEXT("An unshipped culture is refused"), Settings->SetLanguage(TEXT("xx-XX")));
	TestEqual(TEXT("The stored language is untouched"), Settings->GetLanguage(), LanguageBefore);
	TestEqual(TEXT("The active culture is untouched"),
		TerritoryLanguageSettingsTests::GetActiveCultureName(), CultureBefore);

	return true;
}

/** Picking a shipped language changes the culture, and restoring it comes back. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTerritoryApplyLanguageTest,
	"TerritoryFramework.Language.Settings.KnownCultureAppliesAndIsRestored",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FTerritoryApplyLanguageTest::RunTest(const FString& Parameters)
{
	UTerritoryGameUserSettings* Settings = NewObject<UTerritoryGameUserSettings>();
	if (!TestNotNull(TEXT("A settings instance can be created"), Settings))
	{
		return false;
	}

	const FString CultureBefore = TerritoryLanguageSettingsTests::GetActiveCultureName();
	ON_SCOPE_EXIT
	{
		// Never leave the editor in another culture because a test ran.
		if (!CultureBefore.IsEmpty())
		{
			TerritoryLanguageSettingsTests::ApplyLanguageOnGameThread(Settings, CultureBefore);
		}
	};

	TestTrue(TEXT("European Portuguese applies"),
		TerritoryLanguageSettingsTests::ApplyLanguageOnGameThread(Settings, TEXT("pt-PT")));
	TestEqual(TEXT("The culture is the one that was picked"), Settings->GetLanguage(), FString(TEXT("pt-PT")));
	TestEqual(TEXT("The engine culture follows the setting"),
		TerritoryLanguageSettingsTests::GetActiveCultureName(), FString(TEXT("pt-PT")));

	TestTrue(TEXT("Brazilian Portuguese applies too"),
		TerritoryLanguageSettingsTests::ApplyLanguageOnGameThread(Settings, TEXT("pt-BR")));
	TestEqual(TEXT("The engine culture follows the second selection"),
		TerritoryLanguageSettingsTests::GetActiveCultureName(), FString(TEXT("pt-BR")));

	TestTrue(TEXT("The native culture can be restored"),
		TerritoryLanguageSettingsTests::ApplyLanguageOnGameThread(Settings, TEXT("en")));
	TestEqual(TEXT("The engine is back on the native culture"),
		TerritoryLanguageSettingsTests::GetActiveCultureName(), FString(TEXT("en")));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
