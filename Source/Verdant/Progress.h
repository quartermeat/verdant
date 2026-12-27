#pragma once
#include "CoreMinimal.h"

/** What the game remembers between sessions, in Saved/progress.json. Players never see it listed: they ask Carl, or just use what they have. */
struct FProgress
{
    TSet<FString> Skills;
    /** Bosses won over, by name. */
    TSet<FString> Beaten;
    /** Gates that stay open, by dungeon name. */
    TSet<FString> Gates;
    TMap<FString, float> Pack, CarlPack;
    /** No save was found, so the player may need the first hints. */
    bool bNew = true;

    void Load();
    /** Writes the file if anything changed since the last time. */
    void Save();

private:
    FString Path, Written;
};
