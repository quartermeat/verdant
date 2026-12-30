#pragma once

#include "GameFramework/Actor.h"
#include "HospitalRoom.generated.h"

class UPointLightComponent;
class URectLightComponent;
class UStaticMeshComponent;

/** Self-contained set for the bedside. The campaign clock drives all changes. */
UCLASS()
class AHospitalRoom : public AActor
{
    GENERATED_BODY()
public:
    AHospitalRoom();
    virtual void BeginPlay() override;
    void Present(float Fraction);
    void CloseDoor(float Amount);
    void Seated(bool bInChair);

private:
    UPROPERTY() TObjectPtr<URectLightComponent> WindowLight;
    UPROPERTY() TObjectPtr<UPointLightComponent> CeilingLight;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Diffusers;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Door;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Reflection;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Hanging;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Lap;
};
