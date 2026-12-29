#pragma once
#include "Dungeon.h"
#include "BellYard.generated.h"

/** A safe place to trade rides and practise seating a lintel together. */
UCLASS()
class ABellYard : public ADungeon
{
    GENERATED_BODY()
public:
    ABellYard();
    static FVector2D GatePlace() { return FVector2D(-1500, -1400); }
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual bool Holds(const FVector& P) const override;
    virtual FVector Clamp(const FVector& P) const override;
    virtual int32 SpringFor(int32 Basin) const override;
    virtual int32 NextPour(int32 Current) const override;
    virtual FString WaitToPour() const override;
    virtual bool SnapBlock(const FVector& P, FIntVector& Cell) const override;
    virtual bool AllowsBlock(const FIntVector& Cell) const override;
    virtual TArray<FIntVector> PlanBlocks(const FString& Shape, const FVector& Spot) const override;
    virtual TSharedRef<FJsonObject> Describe() const override;

    bool BoardCarl() const;
    int32 LessonBlock() const;

private:
    void Enter();
    void Leave();
    void Chime(float Volume);
    void Test(float DeltaSeconds);
    bool Riding(const ACharacter* Who) const;
    FString Hint() const;

    UPROPERTY() TObjectPtr<UStaticMeshComponent> Water;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Socket;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ExitDoor;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Bell;
    UPROPERTY() TObjectPtr<class UAudioComponent> Chiming;
    bool bRung = false, bPlayerRode = false, bCarlRode = false, bBeamUp = false, bSupported = false, bDone = false;
    bool bHigh = false, bOutsideLift = false, bNearGate = false;
    float Echo = 0, TestClock = -1, StepTime = 0;
    int32 TestStep = 0;
};
