#include "PlantShapes.h"
#include "Engine/StaticMesh.h"
#include "MeshDescription.h"
#include "MeshDescriptionBuilder.h"
#include "StaticMeshAttributes.h"

void FShape::Tri(FVector A, FVector B, FVector C, FVector Facing, FLinearColor Color, float SA, float SB, float SC)
{
    FVector N = (B - C) ^ (A - C);
    if ((N | Facing) < 0) { Swap(B, C); Swap(SB, SC); N = -N; }
    N = N.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
    Positions.Append({A, B, C});
    Normals.Append({N, N, N});
    Colors.Append({Color, Color, Color});
    Sway.Append({SA, SB, SC});
}

void FShape::Smooth(FVector A, FVector B, FVector C, FVector NA, FVector NB, FVector NC, FLinearColor Color, float S)
{
    if ((((B - C) ^ (A - C)) | (NA + NB + NC)) < 0) { Swap(B, C); Swap(NB, NC); }
    Positions.Append({A, B, C});
    Normals.Append({NA, NB, NC});
    Colors.Append({Color, Color, Color});
    Sway.Append({S, S, S});
}

void FShape::Tube(const TArray<FVector>& Spine, const TArray<float>& Radii, int32 Sides, FLinearColor Color, float TopSway)
{
    const auto Rim = [&](int32 I, int32 S, FVector& P, FVector& N)
    {
        const FVector Dir = (Spine[FMath::Min(I + 1, Spine.Num() - 1)] - Spine[FMath::Max(I - 1, 0)]).GetSafeNormal();
        FVector U, V;
        Dir.FindBestAxisVectors(U, V);
        const float A = UE_TWO_PI * S / Sides;
        N = U * FMath::Cos(A) + V * FMath::Sin(A);
        P = Spine[I] + N * Radii[I];
    };
    for (int32 I = 0; I + 1 < Spine.Num(); ++I)
        for (int32 S = 0; S < Sides; ++S)
        {
            FVector P[4], N[4];
            Rim(I, S, P[0], N[0]); Rim(I, S + 1, P[1], N[1]); Rim(I + 1, S, P[2], N[2]); Rim(I + 1, S + 1, P[3], N[3]);
            const float W = TopSway * I / Spine.Num();
            Smooth(P[0], P[1], P[2], N[0], N[1], N[2], Color, W);
            Smooth(P[1], P[3], P[2], N[1], N[3], N[2], Color, W);
        }
}

void FShape::Leaf(FVector Base, FVector Along, FVector Side, float Length, float Width, FVector Shade, FLinearColor Color, float S)
{
    const FVector Tip = Base + Along * Length - FVector(0, 0, Length * 0.25f);
    const FVector Mid = Base + Along * Length * 0.45f;
    const int32 First = Positions.Num();
    Tri(Base, Mid + Side * Width, Tip, Shade, Color, S * 0.6f, S, S);
    Tri(Base, Tip, Mid - Side * Width, Shade, Color, S * 0.6f, S, S);
    // Canopy-wide normals make a mass of leaves shade as one soft volume.
    for (int32 I = First; I < Normals.Num(); ++I) Normals[I] = Shade;
}

void FShape::Dome(FVector Centre, float Radius, float Height, int32 Sides, FLinearColor Color, FLinearColor Rim, float S)
{
    constexpr int32 Rows = 6;
    const auto At = [&](int32 R, int32 A, FVector& P, FVector& N)
    {
        const float T = UE_HALF_PI * R / Rows, Q = UE_TWO_PI * A / Sides;
        P = Centre + FVector(FMath::Cos(Q) * FMath::Sin(T) * Radius, FMath::Sin(Q) * FMath::Sin(T) * Radius, FMath::Cos(T) * Height);
        N = FVector(FMath::Cos(Q) * FMath::Sin(T), FMath::Sin(Q) * FMath::Sin(T), FMath::Cos(T) * Radius / Height).GetSafeNormal();
    };
    for (int32 R = 0; R < Rows; ++R)
        for (int32 A = 0; A < Sides; ++A)
        {
            FVector P[4], N[4];
            At(R, A, P[0], N[0]); At(R, A + 1, P[1], N[1]); At(R + 1, A, P[2], N[2]); At(R + 1, A + 1, P[3], N[3]);
            const FLinearColor C = R == Rows - 1 ? Rim : Color;
            if (R > 0) Smooth(P[0], P[1], P[2], N[0], N[1], N[2], C, S);
            Smooth(P[1], P[3], P[2], N[1], N[3], N[2], C, S);
            if (R == Rows - 1) Tri(P[2], P[3], Centre + FVector(0, 0, Height * 0.15f), FVector::DownVector, Rim, S, S, S);
        }
}

UStaticMesh* FShape::Build(UObject* Outer) const
{
    FMeshDescription Description;
    FStaticMeshAttributes Attributes(Description);
    Attributes.Register();
    FMeshDescriptionBuilder Builder;
    Builder.SetMeshDescription(&Description);
    Builder.EnablePolyGroups();
    Builder.SetNumUVLayers(1);
    const FPolygonGroupID Group = Builder.AppendPolygonGroup();
    Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Main");
    for (int32 I = 0; I + 2 < Positions.Num(); I += 3)
    {
        FVertexInstanceID Corner[3];
        for (int32 K = 0; K < 3; ++K)
        {
            Corner[K] = Builder.AppendInstance(Builder.AppendVertex(Positions[I + K]));
            Builder.SetInstanceNormal(Corner[K], Normals[I + K]);
            Builder.SetInstanceUV(Corner[K], FVector2D(K * 0.5f, Sway[I + K]), 0);
            // The mesh build applies the sRGB curve but the VertexColor node never undoes it, so cancel it here.
            const FLinearColor C = Colors[I + K];
            Builder.SetInstanceColor(Corner[K], FVector4f(FMath::Pow(C.R, 2.2f), FMath::Pow(C.G, 2.2f), FMath::Pow(C.B, 2.2f), C.A));
        }
        Builder.AppendTriangle(Corner[0], Corner[1], Corner[2], Group);
    }
    UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer);
    // Procedural meshes have no imported slot. Shipping builds omit that parameter.
    Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Main")));
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bFastBuild = true;
    Params.bBuildSimpleCollision = false;
    Params.bCommitMeshDescription = false;
    Mesh->BuildFromMeshDescriptions({&Description}, Params);
    return Mesh;
}

static FLinearColor Vary(FRandomStream& R, FLinearColor C, float Amount)
{
    return (C * R.FRandRange(1 - Amount, 1 + Amount)).GetClamped();
}

static void LeafCluster(FShape& S, FRandomStream& R, FVector Centre, FVector Extent, int32 Count, float Size, FLinearColor Color, FVector TreeCentre)
{
    for (int32 I = 0; I < Count; ++I)
    {
        const FVector Dir = R.VRand();
        const FVector P = Centre + Dir * Extent * FMath::Pow(R.FRand(), 0.4f);
        const FVector Along = (Dir + R.VRand() * 0.7f).GetSafeNormal();
        const FVector Side = (Along ^ R.VRand()).GetSafeNormal();
        const FVector Shade = ((P - TreeCentre).GetSafeNormal() + FVector(0, 0, 0.6f)).GetSafeNormal();
        S.Leaf(P, Along, Side, Size * R.FRandRange(0.7f, 1.3f), Size * 0.3f, Shade, Vary(R, Color, 0.3f), 0.7f);
    }
}

FShape Plants::CanopyTree(int32 Seed, FLinearColor Bark, FLinearColor Leaf)
{
    FRandomStream R(Seed);
    FShape S;
    const float Height = R.FRandRange(1100, 1900);
    TArray<FVector> Spine; TArray<float> Radii;
    const float Turn = R.FRandRange(0, UE_TWO_PI), Lean = R.FRandRange(60, 170);
    for (int32 I = 0; I <= 10; ++I)
    {
        const float T = I / 10.f;
        Spine.Add(FVector(FMath::Cos(Turn + T * 3) * Lean * T, FMath::Sin(Turn + T * 3) * Lean * T, Height * T - 60));
        Radii.Add(FMath::Lerp(62.f, 22.f, FMath::Pow(T, 0.6f)) + 70 * FMath::Exp(-T * 14));
    }
    S.Tube(Spine, Radii, 10, Bark, 0.1f);
    const FVector Top = Spine.Last();
    const int32 Limbs = R.RandRange(6, 8);
    for (int32 L = 0; L < Limbs; ++L)
    {
        const float A = UE_TWO_PI * L / Limbs + R.FRandRange(-0.3f, 0.3f), Reach = R.FRandRange(420, 720), Rise = R.FRandRange(150, 380);
        const FVector Out(FMath::Cos(A), FMath::Sin(A), 0);
        TArray<FVector> Arm; TArray<float> Thick;
        for (int32 I = 0; I <= 5; ++I)
        {
            const float T = I / 5.f;
            Arm.Add(Top - FVector(0, 0, 80) + Out * Reach * T + FVector(0, 0, Rise * FMath::Sqrt(T)));
            Thick.Add(FMath::Lerp(20.f, 5.f, T));
        }
        S.Tube(Arm, Thick, 6, Bark, 0.2f);
        LeafCluster(S, R, Arm.Last(), FVector(300, 300, 130), 210, 95, Leaf, Top - FVector(0, 0, 200));
    }
    LeafCluster(S, R, Top + FVector(0, 0, 280), FVector(420, 420, 170), 320, 95, Leaf, Top - FVector(0, 0, 200));
    return S;
}

FShape Plants::Spire(int32 Seed, FLinearColor Bark, FLinearColor Leaf)
{
    // A corkscrew trunk with fronds that fan out along it.
    FRandomStream R(Seed);
    FShape S;
    const float Height = R.FRandRange(1700, 2900), Coil = R.FRandRange(70, 130);
    TArray<FVector> Spine; TArray<float> Radii;
    for (int32 I = 0; I <= 30; ++I)
    {
        const float T = I / 30.f, A = T * 13;
        Spine.Add(FVector(FMath::Cos(A), FMath::Sin(A), 0) * Coil * (1 - T * 0.7f) * FMath::Min(1.f, T * 6) + FVector(0, 0, Height * T - 60));
        Radii.Add(FMath::Lerp(48.f, 6.f, T));
    }
    S.Tube(Spine, Radii, 8, Bark, 0.25f);
    for (int32 I = 7; I <= 30; ++I)
        for (int32 F = 0; F < 7; ++F)
        {
            const float A = R.FRandRange(0, UE_TWO_PI), Size = FMath::Lerp(330.f, 110.f, I / 30.f);
            const FVector Out(FMath::Cos(A), FMath::Sin(A), R.FRandRange(0.1f, 0.6f));
            const FVector Side(-FMath::Sin(A), FMath::Cos(A), 0);
            S.Leaf(Spine[I], Out.GetSafeNormal(), Side, Size, Size * 0.13f, (Out + FVector(0, 0, 1)).GetSafeNormal(), Vary(R, Leaf, 0.35f), 0.8f);
        }
    return S;
}

FShape Plants::Mushroom(int32 Seed, FLinearColor Stem, FLinearColor Cap, FLinearColor Glow)
{
    // Vertex colour alpha is the glow mask.
    FRandomStream R(Seed);
    FShape S;
    Stem.A = 0; Cap.A = 0.12f; Glow.A = 1;
    for (int32 M = 0, Count = R.RandRange(1, 4); M < Count; ++M)
    {
        const float H = M ? R.FRandRange(90, 260) : R.FRandRange(320, 620), Rad = H * R.FRandRange(0.45f, 0.7f);
        const FVector Base = M ? FVector(R.FRandRange(-230, 230), R.FRandRange(-230, 230), -25) : FVector(0, 0, -25);
        const FVector Bend(R.FRandRange(-0.15f, 0.15f) * H, R.FRandRange(-0.15f, 0.15f) * H, 0);
        S.Tube({Base, Base + Bend * 0.3f + FVector(0, 0, H * 0.5f), Base + Bend + FVector(0, 0, H)}, {H * 0.09f, H * 0.05f, H * 0.045f}, 10, Stem, 0.05f);
        S.Dome(Base + Bend + FVector(0, 0, H - Rad * 0.1f), Rad, Rad * 0.6f, 22, Cap, Glow, 0.1f);
    }
    return S;
}

FShape Plants::Flower(int32 Seed, FLinearColor Stem, FLinearColor Petal)
{
    FRandomStream R(Seed);
    FShape S;
    Stem.A = 0; Petal.A = 1;
    for (int32 F = 0; F < 3; ++F)
    {
        const float H = R.FRandRange(35, 85);
        const FVector Base(R.FRandRange(-28, 28), R.FRandRange(-28, 28), -4), Head = Base + FVector(R.FRandRange(-9, 9), R.FRandRange(-9, 9), H);
        S.Tube({Base, (Base + Head) / 2, Head}, {1.3f, 1.f, 0.8f}, 4, Stem, 0.4f);
        for (int32 P = 0; P < 6; ++P)
        {
            const float A = UE_TWO_PI * P / 6;
            const FVector Out = FVector(FMath::Cos(A), FMath::Sin(A), 0.55f).GetSafeNormal();
            S.Leaf(Head, Out, FVector(-FMath::Sin(A), FMath::Cos(A), 0), 15, 4.5f, FVector::UpVector, Petal, 0.5f);
        }
    }
    return S;
}

FShape Plants::GrassTuft(int32 Seed, FLinearColor Color)
{
    FRandomStream R(Seed);
    FShape S;
    for (int32 B = 0; B < 34; ++B)
    {
        const float A = R.FRandRange(0, UE_TWO_PI), H = R.FRandRange(26, 62), W = R.FRandRange(1.6f, 3.2f);
        const FVector Base(R.FRandRange(-60, 60), R.FRandRange(-60, 60), -5), Side(FMath::Cos(A), FMath::Sin(A), 0), Bend(-Side.Y, Side.X, 0);
        const FVector Mid = Base + FVector(0, 0, H * 0.6f) + Bend * H * 0.12f, Tip = Base + FVector(0, 0, H) + Bend * H * 0.42f;
        const FLinearColor C = Vary(R, Color, 0.3f), Root = C * 0.55f, Bright = C * 1.35f;
        const int32 First = S.Positions.Num();
        S.Tri(Base - Side * W, Base + Side * W, Mid + Side * W * 0.7f, Bend, Root, 0, 0, 0.5f);
        S.Tri(Base - Side * W, Mid + Side * W * 0.7f, Mid - Side * W * 0.7f, Bend, C, 0, 0.5f, 0.5f);
        S.Tri(Mid - Side * W * 0.7f, Mid + Side * W * 0.7f, Tip, Bend, Bright, 0.5f, 0.5f, 1);
        // Upward normals let grass take the ground's light.
        for (int32 I = First; I < S.Normals.Num(); ++I) S.Normals[I] = (FVector::UpVector + Bend * 0.2f).GetSafeNormal();
    }
    return S;
}

FShape Plants::Rock(int32 Seed, FLinearColor Color, FLinearColor Moss)
{
    FRandomStream R(Seed);
    FShape S;
    const FVector Shift = R.VRand() * 100, Squash(R.FRandRange(0.8f, 1.4f), R.FRandRange(0.8f, 1.4f), R.FRandRange(0.6f, 1.1f));
    const auto At = [&](int32 I, int32 J)
    {
        const float T = UE_PI * I / 12, Q = UE_TWO_PI * (J % 18) / 18;
        const FVector D(FMath::Sin(T) * FMath::Cos(Q), FMath::Sin(T) * FMath::Sin(Q), FMath::Cos(T));
        return D * Squash * 100 * (1 + 0.35f * FMath::PerlinNoise3D(D * 1.4f + Shift) + 0.14f * FMath::PerlinNoise3D(D * 4 + Shift));
    };
    for (int32 I = 0; I < 12; ++I)
        for (int32 J = 0; J < 18; ++J)
        {
            const FVector A = At(I, J), B = At(I, J + 1), C = At(I + 1, J), D = At(I + 1, J + 1);
            const FLinearColor Tone = A.Z > 45 ? Vary(R, Moss, 0.2f) : Vary(R, Color, 0.15f);
            if (I > 0) S.Tri(A, B, C, A, Tone, 0, 0, 0);
            if (I < 11) S.Tri(B, D, C, D, Tone, 0, 0, 0);
        }
    return S;
}

FShape Plants::Ring(float Inner, float Outer)
{
    FShape S;
    constexpr int32 Sides = 160, Bands = 14;
    for (int32 B = 0; B < Bands; ++B)
    {
        const float R0 = FMath::Lerp(Inner, Outer, B / float(Bands)), R1 = FMath::Lerp(Inner, Outer, (B + 0.82f) / Bands);
        const FLinearColor C = FLinearColor(0.85f, 0.7f, 0.62f) * (0.35f + 0.65f * FMath::Abs(FMath::Sin(B * 2.3f)));
        for (int32 I = 0; I < Sides; ++I)
        {
            const FVector U(FMath::Cos(UE_TWO_PI * I / Sides), FMath::Sin(UE_TWO_PI * I / Sides), 0), V(FMath::Cos(UE_TWO_PI * (I + 1) / Sides), FMath::Sin(UE_TWO_PI * (I + 1) / Sides), 0);
            S.Tri(U * R0, U * R1, V * R0, FVector::UpVector, C, 0, 0, 0);
            S.Tri(V * R0, U * R1, V * R1, FVector::UpVector, C, 0, 0, 0);
        }
    }
    return S;
}

FShape Plants::Crystal(int32 Seed, FLinearColor Color)
{
    FRandomStream R(Seed);
    FShape S;
    for (int32 I = 0, Count = R.RandRange(6, 9); I < Count; ++I)
    {
        const float A = UE_TWO_PI * I / Count, H = I ? R.FRandRange(70, 170) : 230, W = H * R.FRandRange(0.11f, 0.17f);
        const FVector Axis = I ? FVector(FMath::Cos(A) * 0.6f, FMath::Sin(A) * 0.6f, 1).GetSafeNormal() : FVector::UpVector;
        const FVector Base = I ? FVector(FMath::Cos(A), FMath::Sin(A), 0) * 28 - FVector(0, 0, 20) : FVector(0, 0, -20);
        FVector U, V;
        Axis.FindBestAxisVectors(U, V);
        FLinearColor Face = Vary(R, Color, 0.25f);
        for (int32 K = 0; K < 6; ++K)
        {
            const FVector P = (U * FMath::Cos(K * UE_PI / 3) + V * FMath::Sin(K * UE_PI / 3)) * W, Q = (U * FMath::Cos((K + 1) * UE_PI / 3) + V * FMath::Sin((K + 1) * UE_PI / 3)) * W;
            const FVector Up = Axis * H * 0.75f, Tip = Base + Axis * H, Out = P + Q;
            Face.A = 0.2f + 0.3f * (K % 2);
            S.Tri(Base + P, Base + Q, Base + P + Up, Out, Face, 0, 0, 0);
            S.Tri(Base + Q, Base + Q + Up, Base + P + Up, Out, Face, 0, 0, 0);
            S.Tri(Base + P + Up, Base + Q + Up, Tip, Out + Axis * W, Face, 0, 0, 0);
        }
    }
    return S;
}

FShape Plants::Pool(int32 Seed, FLinearColor Color)
{
    FRandomStream R(Seed);
    FShape S;
    FLinearColor Still = Color, Bright = Color, Stone(0.12f, 0.1f, 0.12f, 0);
    Still.A = 0.15f; Bright.A = 0.7f;
    S.Dome(FVector(0, 0, 6), 125, 10, 28, Still, Bright, 0);
    for (int32 I = 0; I < 15; ++I)
    {
        const float A = UE_TWO_PI * I / 15 + R.FRandRange(-0.1f, 0.1f);
        S.Dome(FVector(FMath::Cos(A), FMath::Sin(A), 0) * 138 - FVector(0, 0, 14), R.FRandRange(24, 38), R.FRandRange(30, 52), 7, Stone, Stone, 0);
    }
    for (int32 I = 0; I < 4; ++I) S.Dome(FVector(R.FRandRange(-60, 60), R.FRandRange(-60, 60), 12), R.FRandRange(8, 18), R.FRandRange(8, 16), 10, Bright, Bright, 0);
    return S;
}

FShape Plants::Vent(int32 Seed, FLinearColor Color)
{
    FRandomStream R(Seed);
    FShape S;
    const FLinearColor Stone(0.13f, 0.11f, 0.13f, 0);
    S.Tube({FVector(0, 0, -25), FVector(0, 0, 30), FVector(0, 0, 75), FVector(0, 0, 92)}, {115, 78, 46, 40}, 12, Stone, 0);
    // Wisps thin out as they rise and sway like a plume.
    for (int32 I = 0; I < 16; ++I)
    {
        const float T = I / 15.f, Size = FMath::Lerp(24.f, 7.f, T);
        FLinearColor Wisp = Color;
        Wisp.A = FMath::Lerp(0.9f, 0.35f, T);
        S.Dome(FVector(R.FRandRange(-1, 1) * 45 * T, R.FRandRange(-1, 1) * 45 * T, 95 + T * 260), Size, Size, 8, Wisp, Wisp, 0.5f + T * 3);
    }
    return S;
}

FShape Plants::MiningTool()
{
    // Points along +X, sized to sit in the lower right of the view.
    FShape S;
    const FLinearColor Shell(0.32f, 0.34f, 0.36f, 0), Dark(0.03f, 0.03f, 0.04f, 0), Lamp(0.2f, 0.9f, 1, 1);
    S.Tube({FVector(-14, 0, 0), FVector(-12, 0, 0), FVector(8, 0, 0), FVector(12, 0, 0)}, {0.1f, 4, 4.4f, 2.6f}, 14, Shell, 0);
    S.Tube({FVector(11, 0, 0), FVector(25, 0, 0), FVector(27, 0, 0)}, {1.8f, 1.5f, 2.4f}, 12, Dark, 0);
    S.Tube({FVector(-1, 0, 0), FVector(1, 0, 0), FVector(3, 0, 0)}, {4.5f, 4.9f, 4.5f}, 16, Lamp, 0);
    S.Tube({FVector(-6, 0, -2), FVector(-9, 0, -14)}, {2, 1.8f}, 10, Dark, 0);
    for (int32 I = 0; I < 3; ++I)
    {
        const float A = UE_TWO_PI * I / 3;
        const FVector Side(0, FMath::Cos(A), FMath::Sin(A));
        S.Tube({FVector(12, 0, 0) + Side * 3, FVector(22, 0, 0) + Side * 4.4f, FVector(30, 0, 0) + Side * 2}, {0.7f, 0.6f, 0.2f}, 6, Shell, 0);
    }
    return S;
}

FShape Plants::Robot()
{
    FShape S;
    const FLinearColor Shell(0.75f, 0.72f, 0.62f, 0), Trim(0.85f, 0.28f, 0.06f, 0), Dark(0.03f, 0.03f, 0.04f, 0), Lamp(0.2f, 0.9f, 1, 1);
    const auto Egg = [&S](FVector Centre, float Radius, float Height, FLinearColor Color)
    {
        TArray<FVector> Spine; TArray<float> Radii;
        for (int32 I = 0; I <= 12; ++I)
        {
            const float A = UE_PI * I / 12;
            Spine.Add(Centre - FVector(0, 0, FMath::Cos(A) * Height)); Radii.Add(FMath::Max(0.1f, FMath::Sin(A) * Radius));
        }
        S.Tube(Spine, Radii, 24, Color, 0);
    };
    Egg(FVector(0, 0, -8), 31, 38, Shell);
    S.Tube({FVector(0, 0, -13), FVector(0, 0, -10), FVector(0, 0, -5), FVector(0, 0, -2)}, {30.5f, 32.5f, 32.5f, 30.5f}, 24, Trim, 0);
    Egg(FVector(0, 0, 46), 25, 22, Shell);
    // A dark visor with two bright eyes.
    Egg(FVector(9, 0, 47), 19, 13, Dark);
    for (const float Side : {-1.f, 1.f})
    {
        Egg(FVector(26, Side * 7, 49), 3.2f, 5, Lamp);
        S.Tube({FVector(0, Side * 30, 4), FVector(8, Side * 40, -8), FVector(30, Side * 40, 0)}, {5, 4.5f, 4}, 10, Dark, 0);
        S.Tube({FVector(0, Side * 24, 48), FVector(0, Side * 27, 48)}, {8, 7}, 14, Trim, 0);
    }
    S.Tube({FVector(-4, 0, 66), FVector(-9, 0, 86)}, {1.4f, 1}, 8, Dark, 0);
    Egg(FVector(-9, 0, 88), 4, 4, Lamp);
    // The hover ring that carries him.
    S.Tube({FVector(0, 0, -58), FVector(0, 0, -54), FVector(0, 0, -44)}, {15, 20, 12}, 20, Dark, 0);
    S.Tube({FVector(0, 0, -62), FVector(0, 0, -58)}, {11, 15}, 20, Lamp, 0);
    return S;
}

FShape Plants::Beam()
{
    // Unit length along +X; the walker stretches it to the target.
    FShape S;
    S.Tube({FVector(0, 0, 0), FVector(0.5f, 0, 0), FVector(1, 0, 0)}, {0.8f, 1.3f, 2.2f}, 10, FLinearColor::White, 0);
    return S;
}
