#pragma once
#include "CoreMinimal.h"
#include "HallShapes.h"

/** Small, separate rooms before the three boss ledges. All positions are world space. */
namespace Approach
{
    constexpr float HalfLength = 1850, HalfWidth = 580;
    FShape Walkway(const FLinearColor& Floor);
    FShape Mark(const FLinearColor& Color, float Radius = 145);
    bool On(const FVector& Person, const FVector& Spot, float Radius = 210);
    bool In(const FVector& Person, const FVector& Centre);
}
