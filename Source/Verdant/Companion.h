#pragma once
#include "GameFramework/Character.h"
#include "HttpResultCallback.h"
#include "HttpRouteHandle.h"
#include "Companion.generated.h"

class APlanetWorld;
struct FHttpServerRequest;

/**
 * Carl's body: the same legs, reach and mining tool as the player. His mind is a separate program (Carl/main.go)
 * that reads GET /state and posts one order at a time to POST /act on 127.0.0.1:8777. The body carries each order out.
 */
UCLASS()
class ACompanion : public ACharacter
{
    GENERATED_BODY()
public:
    ACompanion();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;

    TMap<FString, float> Pack;
    FString Doing = TEXT("waiting"), Speech;
    double SpokeAt = -100;
    /** False when no mind has asked for the state lately. */
    bool IsAwake() const;

private:
    enum class EOrder : uint8 { None, Walk, Mine, Follow };
    bool OnState(const FHttpServerRequest& Request, const FHttpResultCallback& Done);
    bool OnAct(const FHttpServerRequest& Request, const FHttpResultCallback& Done);
    bool OnPhoto(const FHttpServerRequest& Request, const FHttpResultCallback& Done);
    void Listen();
    void Finish(const FString& Result);
    /** Steers one tick toward Goal. True once within Near of it. */
    bool WalkToward(const FVector& Goal, float Near, float DeltaSeconds);
    void UseTool(int32 Deposit, float DeltaSeconds);

    UPROPERTY() TObjectPtr<APlanetWorld> Planet;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Body;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Tool;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Beam;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> BeamMaterial;
    UPROPERTY() TObjectPtr<class UCameraComponent> Camera;

    EOrder Order = EOrder::None;
    int32 Deposit = INDEX_NONE, OrderCount = 0, Stuck = 0;
    FVector Goal = FVector::ZeroVector, Checkpoint = FVector::ZeroVector;
    float Gathered = 0, TimeLeft = 0, UntilCheck = 0, Dodge = 0, DodgeAngle = 0, UntilListen = 3;
    FString LastResult = TEXT("You just landed.");
    double HeardAt = -100;
    TArray<FHttpRouteHandle> Routes;
};
