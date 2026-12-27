#pragma once
#include "GameFramework/HUD.h"
#include "VerdantHUD.generated.h"

/** Crosshair, what the tool is aimed at, and what has been collected. */
UCLASS()
class AVerdantHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};
