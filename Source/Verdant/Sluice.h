#pragma once
#include "Dungeon.h"
#include "Sluice.generated.h"

class UBoxComponent;

/**
 * A short place that needs Set and Pour together. Its gate's basin leaks until a block stops the leak.
 * Inside, blocks plug the drains of a pit, poured water then lifts a raft across it, and blocks make the climb to the door.
 */
UCLASS()
class ASluice : public ADungeon
{
    GENERATED_BODY()
public:
    ASluice();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    static FVector2D GatePlace() { return FVector2D(-850, 1900); }
    virtual bool Holds(const FVector& P) const override;
    virtual FVector Clamp(const FVector& P) const override { return Reachable(P); }
    virtual FVector Reachable(const FVector& P) const override;
    virtual int32 SpringFor(int32 Basin) const override;
    virtual int32 NextPour(int32 Current) const override;
    virtual bool SnapBlock(const FVector& P, FIntVector& Cell) const override;
    virtual bool LeakPlug(FIntVector& Cell) const override { Cell = GatePlug; return !IsOpen() && GateLeak() > 0; }
    virtual bool AllowsBlock(const FIntVector& Cell) const override;
    virtual TArray<FIntVector> PlanBlocks(const FString& Shape, const FVector& Spot) const override;
    virtual TSharedRef<FJsonObject> Describe() const override;
    virtual int32 Tune() const override { return 2; }

protected:
    virtual float GateLeak() const override;

private:
    void Reset();
    void Enter();
    void Leave();
    void TickWater(float DeltaSeconds);
    void Test(float DeltaSeconds);
    float Level() const;
    int32 OpenDrains() const;
    bool Plugged(int32 Hole) const;

    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Rims;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Streams;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> GateRim;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> GateStream;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> PitWater;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> InletWater;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Seam;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Raft;
    UPROPERTY() TObjectPtr<UBoxComponent> RaftBody;
    UPROPERTY() TObjectPtr<UPointLightComponent> PitLamp;

    FIntVector GatePlug = FIntVector::ZeroValue;
    int32 WasOpen = 0;
    bool bLeakSaid = false, bSpilled = false, bRaised = false, bThrough = false;
    float TestClock = -1, Dripping = 0;
};
