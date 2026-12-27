#pragma once
#include "GameFramework/Character.h"

#include "PlanetWorld.h"
#include "Wanderer.generated.h"

/** First-person walker. With the mouse alone, the left button mines what it points at and otherwise walks; the right button jumps. */
UCLASS()
class AWanderer : public ACharacter
{
    GENERATED_BODY()
public:
    AWanderer();
    virtual void Tick(float DeltaSeconds) override;
    void Tune(float WalkSpeed, float JumpSpeed, float Gravity);

    FMineTarget Target;
    bool bMining = false;
    /** Holds the trigger during an unattended photo tour. */
    bool bAutoMine = false;
    /** Collected amounts by resource name. */
    TMap<FString, float> Pack;
    class APlanetWorld* GetPlanet();

private:
    void UseTool(class APlayerController* PC, float DeltaSeconds);
    UPROPERTY() TObjectPtr<APlanetWorld> Planet;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Tool;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> Beam;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> BeamMaterial;
    UPROPERTY() TObjectPtr<class UCameraComponent> Camera;
    float Stride = 0;
};
