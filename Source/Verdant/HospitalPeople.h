#pragma once
#include "GameFramework/Actor.h"
#include "HospitalPeople.generated.h"

/** The patient and the two visitors. The prologue clock controls every pose. */
UCLASS()
class AHospitalPeople : public AActor
{
    GENERATED_BODY()

public:
    AHospitalPeople();
    virtual void BeginPlay() override;
    void Present(float Fraction);

private:
    UPROPERTY() TArray<TObjectPtr<class UStaticMeshComponent>> Pieces;
};
