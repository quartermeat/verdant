#pragma once
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "Progress.h"
#include "PlanetWorld.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;

struct FResourceKind
{
    FString Name, State;
    FLinearColor Color;
    float Amount = 0;
};

struct FDeposit
{
    int32 Kind = 0, Instance = 0;
    FTransform Place;
    float Left = 0, Full = 1;
    double RegrowAt = 0;
    /** Dungeon targets carry their own name, and can be sealed. */
    FString Label;
    bool bLocked = false;
    /** A basin takes liquid instead of giving it; Left is how full it is. */
    bool bBasin = false, bLeaks = false;
    /** Up on a pillar, so it can only be poured into from above. */
    bool bHigh = false;
    /** The only liquid a basin takes, or empty for any. */
    FString Wants;
    /** How much faster than usual this can be mined. A gushing spring has no end, so Carl stops at a packful. */
    float Flow = 1;
};

/** What the mining tool is pointed at. Deposit is INDEX_NONE for open lake water, which never runs out. */
struct FMineTarget
{
    int32 Kind = INDEX_NONE, Deposit = INDEX_NONE;
    /** Set when it is a block someone put down. */
    int32 Block = INDEX_NONE;
    FVector Point = FVector::ZeroVector;
    bool IsValid() const { return Kind != INDEX_NONE; }
};

/** Builds the whole world from World/planet.json and rebuilds changed sections whenever that file is saved. */
UCLASS()
class APlanetWorld : public AActor
{
    GENERATED_BODY()
public:
    APlanetWorld();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void EnsureBuilt();
    float HeightAt(float X, float Y) const;

    FMineTarget FindTarget(const FVector& Eye, const FVector& Aim) const;
    /** Takes up to one tick's worth from the target and returns the amount taken. */
    float Mine(const FMineTarget& Target, float DeltaSeconds);
    /** Share of the target left, from 0 to 1. */
    float Remaining(const FMineTarget& Target) const;
    const TArray<FDeposit>& AllDeposits() const { return Deposits; }
    /** The first deposits belong to the dungeons, which fill, empty and move them themselves: the Warden's, the Cistern's gate and room, then the Garden's gate, four roots, heart and two springs, then the Sluice's gate, inlet, spring and seam, then the Windward's gate, three bowls, spring, seam and vent. */
    static constexpr int32 WardenDeposits = 8, GateBasin = 8, Spring = 9, Bowl = 10, GardenBasin = 11, GardenRoots = 12, SluiceBasin = 19, SluiceIn = 20, WindBasin = 23, WindBowls = 24, DungeonDeposits = 30;
    /** Moves up to one tick's worth of liquid from a pack into a basin. Returns the liquid's kind, or INDEX_NONE if none moved. */
    int32 Pour(TMap<FString, float>& Pack, int32 Basin, float DeltaSeconds);
    /** The liquid a pack would pour: water first, then whatever there is most of. */
    int32 LiquidIn(const TMap<FString, float>& Pack) const;
    /** The liquid this pack would pour into that basin, or INDEX_NONE. */
    int32 LiquidFor(const TMap<FString, float>& Pack, const FDeposit& Basin) const;
    bool CanLift() const { return Progress.Skills.Contains(TEXT("lift")); }
    /** Spends gas to lift with, from whichever there is most of. Returns its kind, or INDEX_NONE without any. */
    int32 SpendGas(TMap<FString, float>& Pack, float DeltaSeconds) const;
    bool CanSet() const { return Progress.Skills.Contains(TEXT("set")); }
    class ABlocks* GetBlocks() const { return Blocks; }
    bool CanPour() const { return Progress.Skills.Contains(TEXT("pour")); }
    /** What is kept between sessions. */
    FProgress Progress;
    TArray<FDeposit>& DepositsForDungeon() { return Deposits; }
    int32 KindNamed(const FString& Name) const { return FMath::Max(0, Kinds.IndexOfByPredicate([&](const FResourceKind& K) { return K.Name == Name; })); }
    FString NameOf(const FDeposit& D) const { return D.Label.IsEmpty() ? Kinds[D.Kind].Name : D.Label; }
    /** Puts out the sun and sky while the player is inside a closed room. */
    void SetIndoors(bool bIndoors);
    float ToolReach() const { return Reach; }
    float PourSpeed() const { return 30; }
    float WaterHeight() const { return WaterLevel; }
    const FResourceKind& Kind(int32 Index) const { return Kinds[Index]; }

private:
    void Remember(float DeltaSeconds);
    void Refresh();
    bool SectionChanged(const TCHAR* Name);
    void ApplyPlayer();
    void ApplySky();
    void BuildGround();
    void BuildWater();
    void BuildPlants();
    void BuildDeposits();
    void Regrow();
    void TakeTour(float DeltaSeconds);
    void ShowDeposit(const FDeposit& D);
    void StreamGrass();
    FVector NormalAt(float X, float Y) const;
    UHierarchicalInstancedStaticMeshComponent* Scatter(UStaticMesh* Mesh, UMaterialInterface* Material, float CullMetres, bool bShadow, bool bSolid);

    UPROPERTY() TObjectPtr<class UDirectionalLightComponent> Sun;
    UPROPERTY() TObjectPtr<class USkyAtmosphereComponent> Atmosphere;
    UPROPERTY() TObjectPtr<class USkyLightComponent> SkyLight;
    UPROPERTY() TObjectPtr<class UExponentialHeightFogComponent> Fog;
    UPROPERTY() TObjectPtr<class UVolumetricCloudComponent> Clouds;
    UPROPERTY() TObjectPtr<class UPostProcessComponent> Post;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Giant;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Rings;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Water;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> Ground;
    UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> Plants;
    UPROPERTY() TMap<FIntPoint, TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> GrassCells;
    UPROPERTY() TObjectPtr<UStaticMesh> GrassMesh;

    UPROPERTY() TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> DepositMeshes;
    TArray<FResourceKind> Kinds;
    TArray<FDeposit> Deposits;
    UPROPERTY() TObjectPtr<ABlocks> Blocks;
    float Reach = 1100, Rate = 18, RegrowSeconds = 180;

    TSharedPtr<FJsonObject> Root;
    TMap<FString, FString> Applied;
    FDateTime Stamp;
    float UntilPoll = 0;
    FString TourFolder;
    float TourClock = 0;
    int32 TourStop = -1;
    bool bBuilt = false;
    float UntilSave = 0;
    TWeakObjectPtr<class AWanderer> Player;
    TWeakObjectPtr<class ACompanion> Buddy;
    FVector GiantOffset = FVector::ZeroVector;

    // Terrain shape, read from the "ground" section.
    FVector2D Offset = FVector2D::ZeroVector;
    float Hills = 2600, Mountains = 24000, WaterLevel = -350;
};
