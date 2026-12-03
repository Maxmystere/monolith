#pragma once

#include "CoreMinimal.h"
#include "MonolithToolRegistry.h"

class FProjectFindReferencesAction
{
public:
	static FMonolithActionResult Execute(const TSharedPtr<FJsonObject>& Params);
	static FString GetName() { return TEXT("find_references"); }
	static FString GetDescription() { return TEXT("Find the packages an asset depends on and the ones that reference it (hard and soft package references), read from the live Asset Registry, so new and re-saved assets are current. depends_on includes /Script modules and engine content (class is empty for a package without an asset). Only on-disk state is known: an edited but unsaved asset is not reported."); }
	static TSharedPtr<FJsonObject> GetSchema();
};
