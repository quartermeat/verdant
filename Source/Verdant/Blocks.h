#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Progress.h"
#include "Blocks.generated.h"

class APlanetWorld;

/**
 * Set, the Husk's reward: solids from a pack put down as blocks to stand on. They line up on one grid, stay where they are put, and are kept
 * between sessions. The mining tool takes them back. For now they only hold outside; a dungeon would have to be made for them.
 */
UCLASS()
class ABlocks : public AActor
{
    GENERATED_BODY()
public:
    ABlocks();
    /** Puts back the blocks of the last session. */
    void Restore(APlanetWorld* World);
    virtual void Tick(float DeltaSeconds) override;

    static constexpr float Side = 120, Cost = 20, Up = 40;
    static constexpr int32 Most = 600;

    /** One block where this person points: on the ground, against another block, or onward from the block they stand on. Returns why not, or nothing when it is set. */
    FString SetAt(const FVector& Eye, const FVector& Aim, const class ACharacter* Who, TMap<FString, float>& Pack);
    /** Sets one block with its middle in this grid cell, paid from the pack. Returns why not, or nothing. */
    FString SetIn(const FIntVector& Cell, TMap<FString, float>& Pack);
    /** The cells of steps, a wall, a bridge or a block that someone at Feet, facing Yaw and pointing at Spot, would want. */
    TArray<FIntVector> Plan(const FString& Shape, const FVector& Feet, const FVector& Spot, float Yaw) const;
    /** Where this person points: a surface within Far, or straight ahead on the ground. */
    FVector Pointed(const FVector& Eye, const FVector& Aim, float Far) const;

    /** Raises a block one tick, with everything stacked on it and everyone standing there. It hangs a while, then sinks. False when it can go no higher. */
    bool Lift(int32 Index, float DeltaSeconds);
    static constexpr float Highest = 720, RiseSpeed = 260, SinkSpeed = 90, HangSeconds = 6;
    /** The block this person stands on, or INDEX_NONE. */
    int32 Under(const class ACharacter* Who) const;
    int32 IndexOf(const FIntVector& Cell) const { return Placed.IndexOfByPredicate([&](const FPlaced& P) { return P.Block.Cell == Cell; }); }
    FIntVector CellAt(int32 Index) const { return Placed[Index].Block.Cell; }
    /** Where a block is now: its place on the grid, or above it while it is lifted. */
    FVector Where(int32 Index) const { return Middle(Placed[Index].Block.Cell) + FVector(0, 0, Placed[Index].Raised); }

    /** The nearest block on this line within Reach, or INDEX_NONE. */
    int32 Find(const FVector& Eye, const FVector& Aim, float Reach, float& Along) const;
    /** Takes up to Bite out of a block, which is gone once empty. */
    float Take(int32 Index, float Bite);
    float Left(int32 Index) const { return Placed.IsValidIndex(Index) ? Placed[Index].Left / Cost : 0; }
    int32 KindOf(int32 Index) const;
    bool Has(const FIntVector& Cell) const { return Placed.ContainsByPredicate([&](const FPlaced& P) { return P.Block.Cell == Cell; }); }
    /** Takes every block out of this dungeon, back into a pack. */
    void ClearIn(const class ADungeon& Room, TMap<FString, float>& Pack);
    /** Room-owned stones use the same collision, aim and lift as ordinary blocks. They cannot be mined or saved. */
    void Fixture(const FBlock& Block, float MaxRise, bool bCatch, float HalfWidth = Side / 2);
    int32 Num() const { return Placed.Num(); }
    static FVector Middle(const FIntVector& Cell) { return FVector(Cell.X * Side, Cell.Y * Side, Cell.Z * Up); }

private:
    struct FPlaced
    {
        FBlock Block;
        float Left = Cost, Raised = 0, Hangs = 0;
        float Limit = Highest, HalfWidth = Side / 2;
        bool bFixture = false, bCatch = false;
    };
    void Remove(int32 Index);
    void Move(int32 Index);
    void Show(const FBlock& Block);
    void Remember();
    /** The cell some dungeon means for a block at this spot. */
    bool Snap(const FVector& P, FIntVector& Cell) const;
    bool Taken(const FIntVector& Cell) const;
    FIntVector OnGround(float X, float Y) const;
    bool Trace(const FVector& From, const FVector& To, FHitResult& Hit) const;
    /** The solid there is most of, if it is enough for a block. */
    FString SolidIn(const TMap<FString, float>& Pack) const;

    TArray<FPlaced> Placed;
    UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> Shapes;
    UPROPERTY() TArray<TObjectPtr<class UBoxComponent>> Bodies;
    UPROPERTY() TMap<FString, TObjectPtr<class UStaticMesh>> Meshes;
    UPROPERTY() TObjectPtr<APlanetWorld> Planet;
};
