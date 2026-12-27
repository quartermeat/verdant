#pragma once
#include "Components/StaticMeshComponent.h"
#include "PlantShapes.h"

/** Stone pieces shared by every dungeon. */
namespace HallShapes
{
    const FLinearColor Stone(0.16f, 0.15f, 0.17f, 0), DarkStone(0.07f, 0.065f, 0.08f, 0), PaleStone(0.3f, 0.28f, 0.27f, 0);

    inline FVector Round(float Degrees, float R, float Z) { return FVector(FMath::Cos(FMath::DegreesToRadians(Degrees)) * R, FMath::Sin(FMath::DegreesToRadians(Degrees)) * R, Z); }
    inline void Quad(FShape& S, FVector A, FVector B, FVector C, FVector D, FVector Facing, FLinearColor Color)
    {
        S.Tri(A, B, C, Facing, Color, 0, 0, 0);
        S.Tri(A, C, D, Facing, Color, 0, 0, 0);
    }
    inline void Slab(FShape& S, FVector At, FVector H, FLinearColor Color)
    {
        for (int32 Axis = 0; Axis < 3; ++Axis)
            for (const float Side : {-1.f, 1.f})
            {
                FVector N = FVector::ZeroVector, U = N, V = N;
                N[Axis] = Side; U[(Axis + 1) % 3] = H[(Axis + 1) % 3]; V[(Axis + 2) % 3] = H[(Axis + 2) % 3];
                const FVector C = At + N * H[Axis];
                Quad(S, C - U - V, C + U - V, C + U + V, C - U + V, N, Color);
            }
    }
    /** A lathe-turned stone: pairs of height and radius, faceted. */
    inline void Turned(FShape& S, FVector At, TArray<FVector2f> Profile, int32 Facets, FLinearColor Color)
    {
        for (int32 I = 0; I + 1 < Profile.Num(); ++I)
            for (int32 K = 0; K < Facets; ++K)
            {
                const float A = 360.f * K / Facets, B = 360.f * (K + 1) / Facets;
                const FVector Out = Round((A + B) / 2, 1, 0) + FVector(0, 0, (Profile[I].Y - Profile[I + 1].Y) / FMath::Max(1.f, FMath::Abs(Profile[I + 1].X - Profile[I].X)));
                const FLinearColor Shade = Color * (0.85f + 0.3f * FMath::Frac(FMath::Sin(K * 12.9f + I * 78.2f) * 43758.5f));
                Quad(S, At + Round(A, Profile[I].Y, Profile[I].X), At + Round(B, Profile[I].Y, Profile[I].X), At + Round(B, Profile[I + 1].Y, Profile[I + 1].X), At + Round(A, Profile[I + 1].Y, Profile[I + 1].X), Out, FLinearColor(Shade.R, Shade.G, Shade.B, Color.A));
            }
    }

    inline FShape Doorway(FLinearColor Glow)
    {
        // Faces +X, with a glowing veil.
        FShape S;
        for (const float Side : {-1.f, 1.f}) Turned(S, FVector(0, Side * 190, -120), {{0, 85}, {150, 75}, {180, 55}, {470, 50}, {500, 80}}, 7, PaleStone);
        Slab(S, FVector(0, 0, 420), FVector(75, 290, 50), Stone);
        Slab(S, FVector(0, 0, 495), FVector(55, 170, 30), PaleStone);
        Slab(S, FVector(-10, 0, 130), FVector(4, 150, 245), Glow);
        return S;
    }
    inline FShape Disc(FLinearColor Color, float Radius = 340)
    {
        FShape S;
        for (int32 I = 0; I < 32; ++I) S.Tri(FVector::ZeroVector, Round(I * 11.25f, Radius, 0), Round((I + 1) * 11.25f, Radius, 0), FVector::UpVector, Color, 0, 0, 0);
        return S;
    }
    /** A stone bowl to pour into. */
    inline FShape BowlShape(float R)
    {
        FShape S;
        Turned(S, FVector::ZeroVector, {{-60, R * 0.75f}, {20, R * 0.8f}, {55, R}, {62, R * 0.95f}, {58, R * 0.82f}, {12, R * 0.6f}, {10, 1}}, 16, PaleStone);
        return S;
    }
    /** Sets the water in a bowl; it widens as it rises, as the bowl does. */
    inline void Fill(UStaticMeshComponent* Water, const FVector& Bowl, float Full)
    {
        const float Wide = 0.72f + 0.24f * Full;
        Water->SetVisibility(Full > 0);
        Water->SetWorldLocation(Bowl + FVector(0, 0, 14 + 40 * Full));
        Water->SetWorldScale3D(FVector(Wide, Wide, 1));
    }
}
