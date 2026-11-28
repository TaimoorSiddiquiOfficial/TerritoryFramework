// Copyright HOP TRENDY. All rights reserved.

#include "Core/TerritoryGameUserSettings.h"

#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationResource.h"
#include "Misc/Paths.h"
#include "TerritoryFramework.h"

#if WITH_EDITOR
#include "Internationalization/TextLocalizationManager.h"
#endif

namespace TerritoryGameUserSettingsPrivate
{
	/** The localisation target this project compiles its game text into. */
	const TCHAR* GetLocalizationTargetName()
	{
		return TEXT("TerritoryFramework");
	}

	FString GetMetaDataPath()
	{
		const FString TargetName = GetLocalizationTargetName();
		return FPaths::ProjectContentDir() / TEXT("Localization") / TargetName / FString::Printf(TEXT("%s.locmeta"), *TargetName);
	}

	/**
	 * Reads the compiled metadata that the localisation pipeline writes.
	 *
	 * A culture is only listed once its resources were actually compiled, so the
	 * settings can never offer a language the build cannot show. The reader is
	 * the engine's own, not a hand-rolled parser of the file we generate.
	 */
	bool ReadCompiledCultures(FString& OutNativeCulture, TArray<FString>& OutCompiledCultures)
	{
		FTextLocalizationMetaDataResource MetaData;
		if (!MetaData.LoadFromFile(GetMetaDataPath()))
		{
			return false;
		}

		OutNativeCulture = MetaData.NativeCulture;
		OutCompiledCultures = MetaData.CompiledCultures;
		return true;
	}

	/** The native culture, or `en` when nothing was compiled yet. */
	FString GetNativeCulture()
	{
		FString NativeCulture;
		TArray<FString> CompiledCultures;
		if (ReadCompiledCultures(NativeCulture, CompiledCultures) && !NativeCulture.IsEmpty())
		{
			return NativeCulture;
		}

		// Nothing compiled: fall back to the culture the engine started in, then
		// to `en` as the last resort. A settings screen must always have a value.
		const FCulturePtr EngineCulture = FInternationalization::Get().GetCurrentCulture();
		const FString EngineCultureName = EngineCulture.IsValid() ? EngineCulture->GetName() : FString();
		return EngineCultureName.IsEmpty() ? FString(TEXT("en")) : EngineCultureName;
	}
}

UTerritoryGameUserSettings::UTerritoryGameUserSettings()
{
	// Leaving the config value empty means "whatever the build was made in", so a
	// fresh install behaves exactly as it did before this setting existed.
	Language.Reset();
}

TArray<FString> UTerritoryGameUserSettings::GetAvailableLanguages() const
{
	using namespace TerritoryGameUserSettingsPrivate;

	TArray<FString> Languages;

	FString NativeCulture;
	TArray<FString> CompiledCultures;
	const bool bHasMetaData = ReadCompiledCultures(NativeCulture, CompiledCultures);

	if (bHasMetaData && !NativeCulture.IsEmpty())
	{
		Languages.Add(NativeCulture);
	}

	for (const FString& Culture : CompiledCultures)
	{
		if (!Culture.IsEmpty() && !Languages.Contains(Culture))
		{
			Languages.Add(Culture);
		}
	}

	if (Languages.Num() == 0)
	{
		Languages.Add(GetNativeCulture());
	}

	return Languages;
}

bool UTerritoryGameUserSettings::IsLanguageAvailable(const FString& CultureName) const
{
	if (CultureName.IsEmpty())
	{
		return false;
	}

	for (const FString& OfferedLanguage : GetAvailableLanguages())
	{
		if (OfferedLanguage.Equals(CultureName, ESearchCase::IgnoreCase))
		{
			return true;
		}
	}

	return false;
}

bool UTerritoryGameUserSettings::SetLanguage(const FString& CultureName)
{
	if (!IsLanguageAvailable(CultureName))
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[Language] '%s' is not one of the compiled cultures (%s); the current language is left untouched."),
			*CultureName, *FString::Join(GetAvailableLanguages(), TEXT(", ")));
		return false;
	}

	Language = CultureName;
	return ApplyLanguage();
}

bool UTerritoryGameUserSettings::ApplyLanguage()
{
	using namespace TerritoryGameUserSettingsPrivate;

	const FString Requested = Language.IsEmpty() ? GetNativeCulture() : Language;
	if (!IsLanguageAvailable(Requested))
	{
		UE_LOG(LogTerritory, Warning,
			TEXT("[Language] the stored language '%s' has no compiled resources; keeping the current culture."),
			*Requested);
		return false;
	}

	FInternationalization& Internationalization = FInternationalization::Get();
	const bool bApplied = Internationalization.SetCurrentCulture(Requested);
	if (!bApplied)
	{
		UE_LOG(LogTerritory, Warning, TEXT("[Language] the engine does not know the culture '%s'."), *Requested);
		return false;
	}

#if WITH_EDITOR
	// Packaged builds load the compiled resources directly. Inside the editor the
	// game text only reaches widgets through the localisation preview, so switch
	// it on here - otherwise a designer would see English while the setting says
	// Portuguese, which is exactly the confusion this setting exists to remove.
	if (GIsEditor)
	{
		FTextLocalizationManager& TextLocalizationManager = FTextLocalizationManager::Get();
		const FString NativeCulture = GetNativeCulture();
		if (Requested.Equals(NativeCulture, ESearchCase::IgnoreCase))
		{
			TextLocalizationManager.DisableGameLocalizationPreview();
		}
		else
		{
			TextLocalizationManager.EnableGameLocalizationPreview(Requested);
		}
	}
#endif

	UE_LOG(LogTerritory, Display, TEXT("[Language] '%s' is now in effect (culture '%s')."),
		*Requested, *Internationalization.GetCurrentCulture()->GetName());
	return true;
}

void UTerritoryGameUserSettings::ApplySettings(bool bCheckForCommandLineOverrides)
{
	Super::ApplySettings(bCheckForCommandLineOverrides);

	// The settings screen applies every category at once; the language belongs to
	// that same gesture, so a player never has to apply it twice.
	ApplyLanguage();
}

void UTerritoryGameUserSettings::SetToDefaults()
{
	Super::SetToDefaults();

	Language.Reset();
}
