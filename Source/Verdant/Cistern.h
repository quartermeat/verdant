#pragma once
#include "Dungeon.h"
#include "Cistern.generated.h"

class UBoxComponent;

/**
 * A short place that teaches Pour. Its gate opens when the dry basin beside it is filled.
 * Inside, liquid poured into a bowl raises the water in a pit, and three stones float up on it to make the way across. The pit leaks.
 */
UCLASS()
class ACistern : public ADungeon
{
    GENERATED_BODY()
public:
    ACistern();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    static FVector2D GatePlace() { return FVector2D(1900, -1000); }
    virtual bool Holds(const FVector& P) const override;
    virtual FVector Clamp(const FVector& P) const override;
    virtual FVector Reachable(const FVector& P) const override;
    virtual TSharedRef<FJsonObject> Describe() const override;

private:
    void Reset();
    void Enter();
    void Leave();
    void TickGate();
    void TickPit(float DeltaSeconds);
    void Test(float DeltaSeconds);
    float Level() const;

    UPROPERTY() TObjectPtr<UStaticMeshComponent> DarkVeil;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> LitVeil;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> GateWater;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> BowlWater;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> SpringWater;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PitWater;
    UPROPERTY() TObjectPtr<UPointLightComponent> PitLamp;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Stones;
    UPROPERTY() TArray<TObjectPtr<UBoxComponent>> StoneBlocks;

    FVector BasinAt = FVector::ZeroVector;
    bool bOpen = false, bNear = false, bRaised = false, bCrossed = false;
    float SpringBefore = 0, TestClock = -1;
    double TouchedAt = -100;
};
