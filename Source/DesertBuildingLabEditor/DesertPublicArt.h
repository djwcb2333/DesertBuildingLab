#pragma once

#include "CoreMinimal.h"

// Public sample packages are authored under a stable /Game root. Never relocate
// their raw files. Install there first, then use AssetTools for a project-local move.
namespace DesertPublicArt
{
    FString CanonicalRoot();
    FString ManagedRoot();
    FString StylePath();
    bool EnsureInstalled(FString& Message);
    bool Relocate(const FString& NewRoot, FString& Message);
}
