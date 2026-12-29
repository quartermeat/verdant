#pragma once
#include "Dungeon.h"
#include "Garden.generated.h"
class UBoxComponent;

/**
 * The second dungeon's Scales approach, boss chamber and sealed gate (docs/DUNGEON-2.md).
 * The Husk is a giant dying plant. Mercuria poured on its four roots pins them; while all are pinned its bud opens, and Nectar fills its heart.
 * It is won by giving: once full, it blooms and the garden comes back to life.
 */
UCLASS()
class AGarden : public ADungeon
{
    GENERATED_BODY()
public:
    AGarden();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    static FVector2D GatePlace() { return FVector2D(700, 1950); }
    virtual bool Holds(const FVector& P) const override;
    virtual FVector Clamp(const FVector& P) const override;
    virtual FVector Around(const FVector& From, const FVector& To) const override;
    virtual int32 SpringFor(int32 Basin) const override;
    virtual int32 NextPour(int32 Current) const override;
    virtual TSharedRef<FJsonObject> Describe() const override;
    virtual int32 Tune() const override { return bApproach || State == EMood::Bloomed ? 0 : 3; }
    virtual float Tension() const override { return State == EMood::Open ? 1 : State == EMood::Awake ? 0.75f : 0; }

private:
    enum class EMood : uint8 { Asleep, Awake, Open, Bloomed };
    void Reset();
    void Enter();
    void Leave();
    void TickRoots(float DeltaSeconds);
    void TickArm(float DeltaSeconds);
    void Pose(float DeltaSeconds);
    void Test(float DeltaSeconds);
    void TickApproach(float DeltaSeconds);
    void TestApproach(float DeltaSeconds);
    bool OnFloor(const FVector& P) const;
    int32 Pinned() const;

    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> RootWater;
    UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> RootLamps;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Petals;
    UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> SkyLamps;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Flowers;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> DeadTrees;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LiveTrees;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Heart;
    UPROPERTY() TObjectPtr<UPointLightComponent> HeartLamp;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Arm;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Spray;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Exit;
    UPROPERTY() TObjectPtr<UPointLightComponent> ExitLamp;
    UPROPERTY() TObjectPtr<UBoxComponent> ApproachGate;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ApproachVeil;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ApproachSilver;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ApproachBeam;

    EMood State = EMood::Asleep;
    bool bApproach = false, bApproachPassed = false;
    float ApproachOpen = 0;
    float ApproachTestClock = -1;
    bool bPinned[4] = {}, bWarned = false;
    double PouredAt[4] = {};
    float Before[4] = {};
    /** Seconds in the present mood, until the next sweep and until the next spray. */
    float Clock = 0, UntilSweep = 0, UntilSpray = 0;
    /** The sweeping arm: seconds of warning left, then its angle and how far it has still to turn. */
    float Warning = 0, ArmAngle = 0, ArmLeft = 0, ArmWay = 1, ArmLift = 0;
    int32 SprayRoot = INDEX_NONE;
    float SprayLeft = 0, Gape = 0, Bloom = 0;

    float TestClock = -1;
    bool bTestSolo = false, bTestBloom = false;
    int32 TestHits = 0;
};
