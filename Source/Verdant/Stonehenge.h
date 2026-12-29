#pragma once
#include "Dom/JsonObject.h"
#include "GameFramework/Actor.h"
#include "Stonehenge.generated.h"

/** The open-air restoration. Only finished arches persist. A held beam waits indefinitely for the other half of the job. */
UCLASS()
class AStonehenge : public AActor
{
    GENERATED_BODY()
public:
    AStonehenge();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    TSharedRef<FJsonObject> Describe() const;
    FVector Target() const;
    int32 BasinId() const;
    FString Next() const;
    FString Hint() const;
    /** True if the tool was aimed at our fixture, even when the pack was empty. */
    bool TryLift(const FVector& Eye, const FVector& Aim, float DeltaSeconds);
    bool TrySet(const FVector& Eye, const FVector& Aim);
    bool Replay();
    bool IsRevealing() const { return Reveal >= 0; }
    FString Notice;
    double NoticeAt = -100;

private:
    struct FArch
    {
        FVector Foot, Bowl, Socket;
        float Yaw = 0;
        // Registered components owned by this actor for its lifetime.
        class UStaticMeshComponent *Beam = nullptr, *Brace = nullptr, *Roots = nullptr, *Pool = nullptr, *Crown = nullptr;
        UStaticMeshComponent* Spring = nullptr;
    };
    FArch Arches[3];
    UPROPERTY() TObjectPtr<class APlanetWorld> Planet;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Marker;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Stars;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Gust;
    UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> Channels;
    UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> Flowers;
    UStaticMeshComponent* Part(const struct FShape& Shape, FVector Where, float Yaw = 0);
    void Build(int32 I, float Angle);
    void Show(float Time);
    void Test(float DeltaSeconds);
    FString Solid() const;
    bool Aimed(const FVector& Eye, const FVector& Aim, const FVector& At, float Radius) const;
    int32 Current = 0;
    bool bBraced = false;
    float Raised = 0, Reveal = -1, TestClock = -1, TestCompletedFor = 0;
    double LastLift = -100;
    FString Previous;
};
