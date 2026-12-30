#pragma once
#include "CoreMinimal.h"

/** A solid put down as a block, in cells of the block grid. */
struct FBlock
{
    FString Kind;
    FIntVector Cell = FIntVector::ZeroValue;
};

/** What the game remembers between sessions, in Saved/progress.json. Players never see it listed: they ask Carl, or just use what they have. */
struct FProgress
{
    TSet<FString> Skills;
    /** Bosses won over, by name. */
    TSet<FString> Beaten;
    /** Gates that stay open, by dungeon name. */
    TSet<FString> Gates;
    /** The one pack that the player and Carl share. */
    TMap<FString, float> Pack;
    /** Skills used at least once, which need no more hints. */
    TSet<FString> Learned;
    TArray<FBlock> Blocks;
    /** How loud the music plays: 0 off, 1 quiet, 2 normal, 3 loud. */
    int32 Music = 2;
    /** The same, for Carl speaking aloud. */
    int32 Voice = 2;
    /** What the player told Dr. Vale about Carl, one question and answer each. It shapes how he speaks. */
    TArray<FString> Described;
    /** No save was found, so the player may need the first hints. */
    bool bNew = true;

    void Load();
    /** Writes the file if anything changed since the last time. */
    void Save();

private:
    FString Path, Written;
};
