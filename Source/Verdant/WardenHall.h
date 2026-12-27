#pragma once
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "WardenHall.generated.h"

class ACompanion;
class APlanetWorld;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * The first dungeon's boss chamber and its gate by the landing site (docs/DUNGEON-1.md, rooms 6 and 7).
 * Three pools feed the Warden. It kneels only while all three are dry; then its armour, and after that its heart, can be mined.
 * The chamber is a closed room high above the planet. The gate and the door on the ledge lead in and out.
 */
UCLASS()
class AWardenHall : public AActor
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

    TSharedRef<FJsonObject> Describe() const;

    /** For the HUD. */
    bool bInside = false;
    FString Event;
    int32 EventId = 0;
    double EventAt = -100;
    FString Mood() const;
    bool IsBeaten() const { return State == EMood::Fallen; }

private:
    enum class EMood : uint8 { Walking, Winding, Slamming, Kneeling, Fallen };
    void SetMood(EMood Next);
    void Announce(const FString& Text);
    void Reset();
    void Enter();
    void Leave();
    void Send(ACharacter* Who, const FVector& To, float Yaw);
    void TickPools(float DeltaSeconds);
    void TickWarden(float DeltaSeconds);
    void TickWave(float DeltaSeconds);
    void Pose(float DeltaSeconds);
    void TestFight(float DeltaSeconds);
    UStaticMeshComponent* Part(const struct FShape& Shape, const TCHAR* Material, USceneComponent* Parent);
    UPointLightComponent* Lamp(const FVector& At, FLinearColor Color, float Candelas, float Radius);
    void Block(const FVector& At, const FVector& Half, float Yaw = 0);

    UPROPERTY() TObjectPtr<APlanetWorld> Planet;
    UPROPERTY() TObjectPtr<class ACharacter> Player;
    UPROPERTY() TObjectPtr<ACompanion> Carl;
    UPROPERTY() TObjectPtr<class UCapsuleComponent> Warden;
    UPROPERTY() TObjectPtr<USceneComponent> Torso;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Arms;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Plates;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Water;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Heart;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Wave;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Exit;
    UPROPERTY() TArray<TObjectPtr<UPointLightComponent>> PoolLamps;
    UPROPERTY() TObjectPtr<UPointLightComponent> HeartLamp;
    UPROPERTY() TObjectPtr<UPointLightComponent> ExitLamp;

    EMood State = EMood::Walking;
    float Clock = 0, Circuit = 0, Crouch = 0, Raise = 0, WaveRadius = -1;
    FVector WaveFrom = FVector::ZeroVector;
    double DryAt[3], TouchedAt[3];
    float Before[3];
    bool bFriendDown = false;

    float TestClock = -1;
    bool bTestSolo = false, bTestWatch = false, bTestHit = false, bTestExit = false;
};
