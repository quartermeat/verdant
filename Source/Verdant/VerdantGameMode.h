#pragma once
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "VerdantGameMode.generated.h"

/** Keys and mouse are still read while Carl's thinking holds the world still, so none pile up for later. */
UCLASS()
class AVerdantController : public APlayerController
{
    GENERATED_BODY()
public:
    AVerdantController() { bShouldPerformFullTickWhenPaused = true; }
};

UCLASS()
class AVerdantGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AVerdantGameMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void RestartPlayer(AController* NewPlayer) override;
    void WakeFromHospital(APlayerController* Visitor, const TArray<FString>& Described);

    UPROPERTY() TObjectPtr<class ACompanion> Carl;

private:
    UPROPERTY() TObjectPtr<class APlanetWorld> Planet;
};
