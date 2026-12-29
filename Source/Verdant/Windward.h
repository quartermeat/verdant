#pragma once
#include "Dungeon.h"
#include "Windward.generated.h"

class UBoxComponent;

/**
 * The third dungeon's Windbreak, gate, planning ledge, boss and way out (docs/DUNGEON-3.md), on an island in the open sky.
 * The Drift has forgotten how to land. Three blocks mend a broken tower and it comes down to try it; Mercuria in the bowl below then holds one of
 * its three tethers. Its gusts throw whoever stands in the open; a block between stops them. With all three held it lands, and gives Lift.
 */
UCLASS()
class AWindward : public ADungeon
{
    GENERATED_BODY()
public:
    AWindward();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    static FVector2D GatePlace() { return FVector2D(-1900, 700); }
    virtual bool Holds(const FVector& P) const override;
    virtual FVector Clamp(const FVector& P) const override { return Reachable(P); }
    virtual FVector Reachable(const FVector& P) const override;
    virtual FVector Around(const FVector& From, const FVector& To) const override;
    virtual int32 SpringFor(int32 Basin) const override;
    virtual int32 NextPour(int32 Current) const override;
    virtual FString WaitToPour() const override;
    virtual bool SnapBlock(const FVector& P, FIntVector& Cell) const override;
    virtual bool AllowsBlock(const FIntVector& Cell) const override;
    virtual TArray<FIntVector> PlanBlocks(const FString& Shape, const FVector& Spot) const override;
    virtual bool WantsDecoy() const override { return bAwake && !bLanded; }
    virtual FVector DecoySpot() const override;
    virtual TSharedRef<FJsonObject> Describe() const override;
    virtual int32 Tune() const override { return bApproach || bLanded ? 0 : 4; }
    virtual float Tension() const override { return !bAwake || bLanded ? 0 : 0.7f + 0.1f * Held(); }

private:
    void Reset();
    void Enter();
    void Leave();
    void TickFlight(float DeltaSeconds);
    void TickWind(float DeltaSeconds);
    void Pose(float DeltaSeconds);
    void Test(float DeltaSeconds);
    void TickApproach(float DeltaSeconds);
    void TestApproach(float DeltaSeconds);
    /** Blocks of a tower's three that stand. */
    int32 Mended(int32 Tower) const;
    int32 Held() const;
    bool InArena(const ACharacter* Who) const;
    /** What stands between this person and the Drift: a block's index, -2 for the island's own stone, or INDEX_NONE. */
    int32 Shelter(const ACharacter* Who) const;
    /** A block's cell beside this person, toward the Drift. */
    FIntVector ShelterCell(const ACharacter* Who) const;

    UPROPERTY() TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Wings;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Tethers;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Streaks;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> BowlSilver;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TowerMarks;
    UPROPERTY() TObjectPtr<UPointLightComponent> Breath;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Door;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Vent;
    UPROPERTY() TObjectPtr<ACharacter> Prey;
    UPROPERTY() TObjectPtr<UBoxComponent> ApproachGate;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ApproachVeil;
    UPROPERTY() TObjectPtr<UPointLightComponent> ApproachLamp;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> ApproachStreaks;

    bool bHeld[3] = {};
    FVector At = FVector::ZeroVector;
    float Yaw = 0, Angle = 0, Sits = 0, Tired = 0, UntilGust = 0, Blowing = 0, Fold = 0;
    int32 Perch = INDEX_NONE, Gusts = 0, Throws = 0;
    bool bAwake = false, bLanded = false, bArrived = false, bThrough = false;
    bool bApproach = false, bShelteredGust = false;
    float ApproachGust = 0, ApproachWarning = 0;
    float ApproachTestClock = -1;
    FVector GustFrom = FVector::ZeroVector, GustTo = FVector::ZeroVector;
    float TestClock = -1;
};
