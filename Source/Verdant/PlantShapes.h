#pragma once
#include "CoreMinimal.h"

class UStaticMesh;

/** Triangle soup with vertex colours. UV.y carries wind weight: 0 is rooted, 1 sways fully. */
struct FShape
{
    TArray<FVector> Positions;
    TArray<FVector> Normals;
    TArray<FLinearColor> Colors;
    TArray<float> Sway;

    /** Winds the triangle so its front faces along Facing. */
    void Tri(FVector A, FVector B, FVector C, FVector Facing, FLinearColor Color, float SA, float SB, float SC);
    void Smooth(FVector A, FVector B, FVector C, FVector NA, FVector NB, FVector NC, FLinearColor Color, float Sway);
    void Tube(const TArray<FVector>& Spine, const TArray<float>& Radii, int32 Sides, FLinearColor Color, float TopSway);
    void Leaf(FVector Base, FVector Along, FVector Side, float Length, float Width, FVector Shade, FLinearColor Color, float Sway);
    void Dome(FVector Centre, float Radius, float Height, int32 Sides, FLinearColor Color, FLinearColor Rim, float Sway);

    UStaticMesh* Build(UObject* Outer) const;
};

namespace Plants
{
    FShape CanopyTree(int32 Seed, FLinearColor Bark, FLinearColor Leaf);
    FShape Spire(int32 Seed, FLinearColor Bark, FLinearColor Leaf);
    FShape Mushroom(int32 Seed, FLinearColor Stem, FLinearColor Cap, FLinearColor Glow);
    FShape Flower(int32 Seed, FLinearColor Stem, FLinearColor Petal);
    FShape GrassTuft(int32 Seed, FLinearColor Color);
    FShape Rock(int32 Seed, FLinearColor Color, FLinearColor Moss);
    FShape Ring(float Inner, float Outer);
    FShape Crystal(int32 Seed, FLinearColor Color);
    FShape Pool(int32 Seed, FLinearColor Color);
    FShape Vent(int32 Seed, FLinearColor Color);
    FShape MiningTool();
    /** Carl's body, facing +X, centred on his capsule. */
    FShape Robot();
    FShape Beam();
}
