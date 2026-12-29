#include "Approach.h"

namespace Approach
{
    FShape Walkway(const FLinearColor& Floor)
    {
        FShape S;
        HallShapes::Slab(S, FVector(0, 0, -35), FVector(HalfLength, HalfWidth, 35), Floor);
        for (const float Side : {-1.f, 1.f})
            HallShapes::Slab(S, FVector(0, Side * (HalfWidth - 20), 18), FVector(HalfLength, 20, 18), HallShapes::PaleStone);
        return S;
    }

    FShape Mark(const FLinearColor& Color, float Radius)
    {
        FShape S;
        HallShapes::Turned(S, FVector::ZeroVector, {{0, Radius}, {4, Radius}, {5, Radius - 22}, {3, Radius - 22}}, 20, Color);
        return S;
    }

    bool On(const FVector& Person, const FVector& Spot, float Radius)
    {
        return FVector::Dist2D(Person, Spot) < Radius && FMath::Abs(Person.Z - Spot.Z) < 190;
    }

    bool In(const FVector& Person, const FVector& Centre)
    {
        const FVector D = Person - Centre;
        return FMath::Abs(D.X) < HalfLength + 450 && FMath::Abs(D.Y) < HalfWidth + 450 && FMath::Abs(D.Z) < 1200;
    }
}
