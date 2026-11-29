// Copyright HOP TRENDY. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TerritoryRelationshipMemoryEntryWidget.generated.h"

class UBorder;
class UImage;
class UTextBlock;

/**
 * One remembered moment on the NPC memory timeline.
 *
 * The row is a small, reusable piece on purpose: the Dossier draws up to eight of them and the
 * same widget can later serve a case file or a faction briefing. It owns only presentation -
 * the memory text itself comes from the relationship library, so no page invents a memory.
 */
UCLASS(BlueprintType, Blueprintable)
class TERRITORYFRAMEWORK_API UTerritoryRelationshipMemoryEntryWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/**
	 * Fills one timeline entry.
	 *
	 * @param Headline    What happened, in the player's words.
	 * @param Meta        When it happened (and its weight, when the row came from a world fact).
	 * @param bIsLatest   True for the newest memory: the newest dot is filled, older ones are hollow.
	 * @param bIsLast     True for the final row, whose connector line is hidden so the rail ends.
	 */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void InitializeMemoryEntry(const FText& Headline, const FText& Meta, bool bIsLatest, bool bIsLast);

	/** The headline the entry is drawing, so a test can read back what it was handed. */
	UFUNCTION(BlueprintPure, Category = "Territory|Relationships")
	const FText& GetMemoryHeadline() const { return MemoryHeadline; }

protected:
	virtual void NativeConstruct() override;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UImage> EntryDot;

	/** The vertical rail that joins this entry to the next one. */
	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UBorder> EntryConnector;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EntryHeadlineText;

	UPROPERTY(meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> EntryMetaText;

	/** Writes the stored entry onto the bound widgets. Safe to call on its own. */
	UFUNCTION(BlueprintCallable, Category = "Territory|Relationships")
	void RefreshMemoryEntry();

private:
	FText MemoryHeadline;
	FText MemoryMeta;
	bool bMemoryIsLatest = false;
	bool bMemoryIsLast = false;
};
