// Copyright HOP TRENDY. All rights reserved.

#include "Core/TerritorySubjectLibrary.h"

#include "UnrealFramework/NarrativeNPCCharacter.h"
#include "AI/NPCDefinition.h"
#include "Core/TerritoryDeveloperSettings.h"
#include "Core/TerritorySubjectDefinition.h"

namespace TerritorySubjectLibraryPrivate
{
	/** A fixture's registry. Null means the project's developer settings decide. */
	TWeakObjectPtr<UTerritorySubjectRegistry> RegistryOverride;
}

void UTerritorySubjectLibrary::SetSubjectRegistryOverride(UTerritorySubjectRegistry* Registry)
{
	TerritorySubjectLibraryPrivate::RegistryOverride = Registry;
}

UTerritorySubjectRegistry* UTerritorySubjectLibrary::GetSubjectRegistry(const UObject* WorldContextObject)
{
	if (UTerritorySubjectRegistry* Override = TerritorySubjectLibraryPrivate::RegistryOverride.Get())
	{
		return Override;
	}

	const UTerritoryDeveloperSettings* Settings = GetDefault<UTerritoryDeveloperSettings>();
	if (!Settings)
	{
		return nullptr;
	}

	// The registry is a soft reference on purpose: a project that never authors one must not pay
	// for loading it, and every caller here already treats a null registry as "no names authored".
	return Settings->SubjectRegistry.IsNull() ? nullptr : Settings->SubjectRegistry.LoadSynchronous();
}

FGuid UTerritorySubjectLibrary::ResolveAuthoredSubjectId(const UObject* WorldContextObject, const AActor* Actor)
{
	if (!Actor)
	{
		return FGuid();
	}

	// Narrative owns the NPC identity; this library only asks whether the campaign authored a
	// subject that claims it. A non-NPC actor (a placed guard post, a vehicle) has no profile and
	// therefore no authored subject, which is the honest answer rather than a guessed id.
	const ANarrativeNPCCharacter* NPC = Cast<ANarrativeNPCCharacter>(Actor);
	if (!NPC)
	{
		return FGuid();
	}

	const UTerritorySubjectDefinition* Subject =
		FindAuthoredSubjectForProfile(WorldContextObject, NPC->GetNPCDefinition());
	return Subject ? Subject->SubjectId : FGuid();
}

UTerritorySubjectDefinition* UTerritorySubjectLibrary::FindAuthoredSubjectForProfile(
	const UObject* WorldContextObject, const UNPCDefinition* Profile)
{
	UTerritorySubjectRegistry* Registry = GetSubjectRegistry(WorldContextObject);
	if (!Registry || !Profile)
	{
		return nullptr;
	}

	return Registry->FindSubjectByProfile(Profile);
}

bool UTerritorySubjectLibrary::IsAuthoredSubject(const UObject* WorldContextObject, const FGuid& SubjectId)
{
	if (!SubjectId.IsValid())
	{
		return false;
	}

	UTerritorySubjectRegistry* Registry = GetSubjectRegistry(WorldContextObject);
	return Registry ? Registry->FindSubject(SubjectId) != nullptr : false;
}

void UTerritorySubjectLibrary::CollectAuthoredSubjectIds(
	const UObject* WorldContextObject, TSet<FGuid>& OutSubjectIds)
{
	OutSubjectIds.Reset();

	UTerritorySubjectRegistry* Registry = GetSubjectRegistry(WorldContextObject);
	if (!Registry)
	{
		return;
	}

	// LoadSubjects already drops entries with no usable id and keeps the first of a duplicate pair,
	// so the set matches exactly what FindSubject would answer for the same asset.
	TArray<UTerritorySubjectDefinition*> Subjects;
	Registry->LoadSubjects(Subjects);
	for (const UTerritorySubjectDefinition* Subject : Subjects)
	{
		if (Subject)
		{
			OutSubjectIds.Add(Subject->SubjectId);
		}
	}
}
