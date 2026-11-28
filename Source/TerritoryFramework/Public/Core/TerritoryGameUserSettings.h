// Copyright HOP TRENDY. All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UnrealFramework/NarrativeGameUserSettings.h"
#include "TerritoryGameUserSettings.generated.h"

/**
 * The project's game user settings.
 *
 * Narrative Pro's settings own audio, video, gameplay difficulty, subtitles and
 * the online name, but they carry no language: nothing in the vendor plugin (or
 * in this project before now) ever asked the engine to change culture, so a
 * translated build would have shipped Portuguese resources that no player could
 * reach.
 *
 * This subclass adds exactly that one setting and nothing else. It stays a
 * `UGameUserSettings` subclass, so every existing cast to
 * `UNarrativeGameUserSettings` (Territory's own combat director and counter
 * attack subsystem included) keeps working, and Narrative Pro is not modified.
 *
 * `Config/DefaultEngine.ini` points `GameUserSettingsClassName` at this class.
 */
UCLASS(config = GameUserSettings, configdonotcheckdefaults, BlueprintType)
class TERRITORYFRAMEWORK_API UTerritoryGameUserSettings : public UNarrativeGameUserSettings
{
	GENERATED_BODY()

public:
	UTerritoryGameUserSettings();

	/**
	 * Cultures this build actually ships, read from the compiled localization
	 * metadata rather than a hardcoded list: a culture only appears once its
	 * resources exist. Returns the native culture alone when nothing is
	 * compiled, so a caller can never offer a language the game cannot show.
	 */
	UFUNCTION(BlueprintPure, Category = "Territory|Language")
	TArray<FString> GetAvailableLanguages() const;

	/** The culture the player picked, as a BCP-47 name such as `pt-PT`. */
	UFUNCTION(BlueprintPure, Category = "Territory|Language")
	FString GetLanguage() const { return Language; }

	/**
	 * Stores the requested culture and puts it into effect.
	 *
	 * Refuses an unknown or unshipped culture without touching the current one,
	 * so a stale config value cannot leave the game in a language it has no
	 * resources for. Culture changes only take effect where the resources are
	 * loadable: a packaged build reads them directly, and in the editor the
	 * localization preview is switched on so the game text is what a designer
	 * sees. Saving is left to the caller so a settings screen can apply a
	 * selection and only persist it when the player confirms.
	 */
	UFUNCTION(BlueprintCallable, Category = "Territory|Language")
	bool SetLanguage(const FString& CultureName);

	/** True when `CultureName` is one of GetAvailableLanguages(). */
	UFUNCTION(BlueprintPure, Category = "Territory|Language")
	bool IsLanguageAvailable(const FString& CultureName) const;

	/** Puts the stored language into effect. Returns false when it is not shipped. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Language")
	bool ApplyLanguage();

	//~ Begin UGameUserSettings interface
	virtual void ApplySettings(bool bCheckForCommandLineOverrides) override;
	virtual void SetToDefaults() override;
	//~ End UGameUserSettings interface

protected:
	/**
	 * The player's language choice. Stored next to the rest of the settings in
	 * `GameUserSettings.ini`; the native culture is the default so a fresh
	 * install behaves exactly as it did before this setting existed.
	 */
	UPROPERTY(config, BlueprintReadOnly, Category = "Territory|Language")
	FString Language;
};
