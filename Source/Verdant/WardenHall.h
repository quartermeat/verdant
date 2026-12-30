#pragma once
#include "Dungeon.h"
#include "WardenHall.generated.h"
class UBoxComponent;

/**
 * The first dungeon's Two Stones approach, boss chamber and gate by the landing site (docs/DUNGEON-1.md).
 * Three pools feed the Warden. It kneels only while all three are dry; then its armour, and after that its heart, can be mined.
 * The chamber is a closed room high above the planet. The gate and the door on the ledge lead in and out.
 */
UCLASS()
class AWardenHall : public ADungeon
{
    GENERATED_BODY()
public:
    AWardenHall();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    static bool Contains(const FVector& P);
    /** True on the hall floor, where the Warden's wave can reach. */
    static bool InArena(const FVector& P);
    /** Keeps a walking goal inside the walls. */
    static FVector ClampInside(const FVector& P);
    static FVector2D GatePlace() { return FVector2D(1650, 770); }

    virtual bool Holds(const FVector& P) const override { return Contains(P); }
    virtual FVector Clamp(const FVector& P) const override;
    virtual TSharedRef<FJsonObject> Describe() const override;
    virtual int32 Tune() const override { return bApproach || IsBeaten() ? 0 : 1; }
    virtual float Tension() const override;

    /** For the HUD. */
    FString Mood() const;
    bool IsBeaten() const { return State == EMood::Fallen; }
    bool IsApproach() const { return bApproach; }
    FVector ApproachStone(bool bNorth) const;

private:
    enum class EMood : uint8 { Walking, Winding, Slamming, Kneeling, Fallen };
    void SetMood(EMood Next);
    void Reset();
    void Enter();
    void Leave();
    void TickPools(float DeltaSeconds);
    void TickWarden(float DeltaSeconds);
    void TickWave(float DeltaSeconds);
    void Pose(float DeltaSeconds);
    void TestFight(float DeltaSeconds);
    void TickApproach(float DeltaSeconds);
    void TestApproach(float DeltaSeconds);

    UPROPERTY() TObjectPtr<class UCapsuleComponent> Warden;
    UPROPERTY() TObjectPtr<USceneComponent> Torso;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Arms;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Plates;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Water;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Heart;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Wave;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Exit;
    /** Light over the gate, seen above the trees, until the player has Pour. */
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Beacon;
    UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> PoolLamps;
    UPROPERTY() TObjectPtr<UPointLightComponent> HeartLamp;
    UPROPERTY() TObjectPtr<UPointLightComponent> ExitLamp;
    UPROPERTY() TObjectPtr<UBoxComponent> ApproachGate;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ApproachVeil;

    EMood State = EMood::Walking;
    float Clock = 0, Circuit = 0, Crouch = 0, Raise = 0, WaveRadius = -1;
    FVector WaveFrom = FVector::ZeroVector;
    double DryAt[3], TouchedAt[3];
    float Before[3];
    bool bFriendDown = false, bNearGate = false;
    bool bApproach = false;
    bool bApproachPassed = false;
    float StoneHold[2] = {}, ApproachOpen = 0;
    float ApproachTestClock = -1;

    float TestClock = -1;
    bool bTestSolo = false, bTestWatch = false, bTestHit = false, bTestExit = false;
};
