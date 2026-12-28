#include "PlanetWorld.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Companion.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PlantShapes.h"
#include "ProceduralMeshComponent.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include "Wanderer.h"
#include "WardenHall.h"
#include "Blocks.h"
#include "Cistern.h"
#include "Garden.h"

DEFINE_LOG_CATEGORY_STATIC(LogVerdant, Log, All);

namespace
{
    constexpr float Extent = 120000;    // Half the world's width: 2.4 km across.
    constexpr int32 Chunks = 12, Quads = 40;
    constexpr float GrassCell = 3000;
    constexpr int32 GrassRing = 3;

    using FObj = TSharedPtr<FJsonObject>;
    FObj Section(const FObj& O, const TCHAR* K) { const FObj* S; return O && O->TryGetObjectField(K, S) ? *S : MakeShared<FJsonObject>(); }
    float Num(const FObj& O, const TCHAR* K, float D) { double V; return O->TryGetNumberField(K, V) ? float(V) : D; }
    bool Flag(const FObj& O, const TCHAR* K, bool D) { bool V; return O->TryGetBoolField(K, V) ? V : D; }
    FLinearColor Col(const FObj& O, const TCHAR* K, FLinearColor D)
    {
        const TArray<TSharedPtr<FJsonValue>>* A;
        return O->TryGetArrayField(K, A) && A->Num() >= 3 ? FLinearColor((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber()) : D;
    }
    UMaterialInterface* Mat(const TCHAR* Name)
    {
        UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Verdant/%s.%s"), Name, Name));
        if (!M) UE_LOG(LogVerdant, Error, TEXT("Missing material %s. Run: make assets"), Name);
        return M;
    }
    float Fbm(FVector2D P, int32 Octaves)
    {
        float Sum = 0, Amp = 0.5f;
        for (int32 I = 0; I < Octaves; ++I, P = P * 2.03 + FVector2D(17.3, 9.1), Amp *= 0.5f) Sum += FMath::PerlinNoise2D(P) * Amp;
        return Sum;
    }
    // Nothing grows in front of the dungeon.
    bool NearGate(float X, float Y)
    {
        for (const FVector2D& G : ADungeon::AllGates()) if (FVector2D::Distance(FVector2D(X, Y), G) < 750) return true;
        return false;
    }
    FString ConfigPath() { return FPaths::ProjectDir() / TEXT("World/planet.json"); }
}

APlanetWorld::APlanetWorld()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    const auto Attach = [this](USceneComponent* C) { C->SetupAttachment(RootComponent); };
    Attach(Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun")));
    Attach(Atmosphere = CreateDefaultSubobject<USkyAtmosphereComponent>(TEXT("Atmosphere")));
    Attach(SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight")));
    Attach(Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog")));
    Attach(Clouds = CreateDefaultSubobject<UVolumetricCloudComponent>(TEXT("Clouds")));
    Attach(Post = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Post")));
    Attach(Giant = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Giant")));
    Attach(Rings = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Rings")));
    Attach(Water = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Water")));
    for (USceneComponent* C : TArray<USceneComponent*>{Sun, SkyLight, Giant, Rings, Water}) C->SetMobility(EComponentMobility::Movable);
    Sun->bAtmosphereSunLight = true;
    SkyLight->bRealTimeCapture = true;
    Post->bUnbound = true;
}

void APlanetWorld::EnsureBuilt()
{
    if (bBuilt) return;
    Progress.Load();
    Refresh();
    Blocks = GetWorld()->SpawnActor<ABlocks>();
    Blocks->Restore(this);
}

void APlanetWorld::EndPlay(const EEndPlayReason::Type Reason)
{
    UntilSave = 0;
    Remember(0);
    Super::EndPlay(Reason);
}

void APlanetWorld::Remember(float DeltaSeconds)
{
    // Whoever has just arrived gets their pack back; after that the packs are what is kept.
    if (!Player.IsValid() && (Player = Cast<AWanderer>(UGameplayStatics::GetPlayerPawn(this, 0))).IsValid()) Player->Pack = Progress.Pack;
    if (!Buddy.IsValid() && (Buddy = Cast<ACompanion>(UGameplayStatics::GetActorOfClass(this, ACompanion::StaticClass()))).IsValid()) Buddy->Pack = Progress.CarlPack;
    if ((UntilSave -= DeltaSeconds) > 0) return;
    UntilSave = 5;
    if (Player.IsValid()) Progress.Pack = Player->Pack;
    if (Buddy.IsValid()) Progress.CarlPack = Buddy->Pack;
    Progress.Save();
}

void APlanetWorld::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if ((UntilPoll -= DeltaSeconds) <= 0)
    {
        UntilPoll = 0.25f;
        if (IFileManager::Get().GetTimeStamp(*ConfigPath()) != Stamp) Refresh();
        Regrow();
    }
    Remember(DeltaSeconds);
    StreamGrass();
    if (const APlayerController* PC = GetWorld()->GetFirstPlayerController(); PC && PC->GetPawn())
    {
        const FVector P = PC->GetPawn()->GetActorLocation() + GiantOffset;
        Giant->SetWorldLocation(P);
        Rings->SetWorldLocation(P);
    }
    if (!TourFolder.IsEmpty() || FParse::Value(FCommandLine::Get(), TEXT("-Tour="), TourFolder)) TakeTour(DeltaSeconds);
}

bool APlanetWorld::SectionChanged(const TCHAR* Name)
{
    FString Text;
    if (const TSharedPtr<FJsonValue> Value = Root->TryGetField(Name)) FJsonSerializer::Serialize(Value, FString(), TJsonWriterFactory<>::Create(&Text));
    if (const FString* Old = Applied.Find(Name); Old && *Old == Text) return false;
    Applied.Add(Name, Text);
    return true;
}

void APlanetWorld::Refresh()
{
    const double Start = FPlatformTime::Seconds();
    Stamp = IFileManager::Get().GetTimeStamp(*ConfigPath());
    FString Text;
    FObj Next;
    if (!FFileHelper::LoadFileToString(Text, *ConfigPath()) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Next) || !Next)
    {
        UE_LOG(LogVerdant, Warning, TEXT("planet.json is unreadable; keeping the current world"));
        if (GEngine) GEngine->AddOnScreenDebugMessage(1, 5, FColor::Orange, TEXT("planet.json has a mistake; keeping the current world"));
        if (bBuilt) return;
        Next = MakeShared<FJsonObject>();
    }
    Root = Next;
    const bool bGround = SectionChanged(TEXT("ground"));
    if (bGround) BuildGround();
    if (SectionChanged(TEXT("water")) || bGround) BuildWater();
    if (SectionChanged(TEXT("plants")) || bGround) BuildPlants();
    if (SectionChanged(TEXT("resources")) || bGround) BuildDeposits();
    if (SectionChanged(TEXT("sky"))) ApplySky();
    const FObj Tool = Section(Root, TEXT("tool"));
    Reach = Num(Tool, TEXT("reach"), 1100); Rate = Num(Tool, TEXT("rate"), 18); RegrowSeconds = Num(Tool, TEXT("regrow_seconds"), 180);
    ApplyPlayer();
    UE_LOG(LogVerdant, Display, TEXT("World refreshed in %.2f s"), FPlatformTime::Seconds() - Start);
    if (bBuilt && GEngine) GEngine->AddOnScreenDebugMessage(1, 2, FColor::Cyan, TEXT("World refreshed"));
    bBuilt = true;
}

void APlanetWorld::ApplyPlayer()
{
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    AWanderer* Walker = PC ? Cast<AWanderer>(PC->GetPawn()) : nullptr;
    if (!Walker) return;
    const FObj S = Section(Root, TEXT("player"));
    Walker->Tune(Num(S, TEXT("walk"), 480), Num(S, TEXT("jump"), 620), Num(S, TEXT("gravity"), 0.75f));
    // Reshaped ground may have risen over the walker.
    FVector P = Walker->GetActorLocation();
    const float Floor = HeightAt(P.X, P.Y) + 100;
    if (P.Z < Floor) { P.Z = Floor; Walker->TeleportTo(P, Walker->GetActorRotation(), false, true); }
}

void APlanetWorld::ApplySky()
{
    const FObj S = Section(Root, TEXT("sky"));
    Sun->SetWorldRotation(FRotator(Num(S, TEXT("sun_pitch"), -24), Num(S, TEXT("sun_yaw"), 200), 0));
    Sun->SetIntensity(Num(S, TEXT("sun_intensity"), 9));
    Sun->SetLightColor(Col(S, TEXT("sun_color"), FLinearColor::White));
    const FLinearColor Ray = Col(S, TEXT("rayleigh"), FLinearColor(0.175f, 0.41f, 1));
    Atmosphere->SetRayleighScattering(Ray);
    Fog->SetFogDensity(Num(S, TEXT("fog_density"), 0.012f));
    Fog->SetFogHeightFalloff(0.12f);
    Fog->SetFogInscatteringColor(Col(S, TEXT("fog_color"), FLinearColor(0.35f, 0.55f, 0.6f)) * 0.2f);
    Fog->SetVolumetricFog(true);
    Clouds->SetVisibility(Flag(S, TEXT("clouds"), true));
    if (UMaterialInterface* CloudMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst"))) Clouds->SetMaterial(CloudMat);

    FPostProcessSettings& PP = Post->Settings;
    PP.bOverride_AutoExposureBias = true; PP.AutoExposureBias = Num(S, TEXT("exposure"), 0.4f);
    PP.bOverride_BloomIntensity = true; PP.BloomIntensity = Num(S, TEXT("bloom"), 0.9f);
    PP.bOverride_VignetteIntensity = true; PP.VignetteIntensity = 0.25f;

    // A ringed gas giant hangs beyond the mountains, below the clouds. It follows the walker, so it never draws nearer.
    const FObj G = Section(S, TEXT("giant"));
    const float Size = 260000 * Num(G, TEXT("size"), 1);
    GiantOffset = FRotator(Num(G, TEXT("pitch"), 17), Num(G, TEXT("yaw"), 28), 0).Vector() * 1200000;
    Giant->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    Rings->SetStaticMesh(Plants::Ring(1.35f, 2.2f).Build(this));
    for (UStaticMeshComponent* C : {Giant.Get(), Rings.Get()})
    {
        C->SetWorldLocationAndRotation(GiantOffset, FRotator(12, 40, 24));
        C->SetCastShadow(false);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    Giant->SetWorldScale3D(FVector(Size / 50));
    Rings->SetWorldScale3D(FVector(Size));
    if (UMaterialInterface* M = Mat(TEXT("M_Giant")))
    {
        UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, this);
        D->SetVectorParameterValue(TEXT("Color"), Col(G, TEXT("color"), FLinearColor(0.9f, 0.5f, 0.42f)));
        D->SetVectorParameterValue(TEXT("Band"), Col(G, TEXT("band"), FLinearColor(0.35f, 0.22f, 0.5f)));
        Giant->SetMaterial(0, D);
    }
    Rings->SetMaterial(0, Mat(TEXT("M_Rings")));
}

float APlanetWorld::HeightAt(float X, float Y) const
{
    const FVector2D P(X, Y);
    const FVector2D Q = P + Offset;
    const float Rolling = Fbm(Q / 21000, 5) * Hills * 2;
    // Sharp ridges rise toward the rim and enclose the valley.
    const float Rim = FMath::SmoothStep(0.45f, 0.95f, float(P.Size()) / Extent);
    const float Ridge = FMath::Square(1 - FMath::Abs(Fbm(Q / 38000 + FVector2D(5, 3), 6) * 2));
    // A gentle rise at the origin keeps the start dry and open.
    const float Start = FMath::Exp(-P.SizeSquared() / FMath::Square(5000.0));
    return FMath::Lerp(Rolling, 500 + Rolling * 0.15f, Start) + Rim * Ridge * Mountains;
}

FVector APlanetWorld::NormalAt(float X, float Y) const
{
    constexpr float D = 150;
    return FVector(HeightAt(X - D, Y) - HeightAt(X + D, Y), HeightAt(X, Y - D) - HeightAt(X, Y + D), 2 * D).GetSafeNormal();
}

void APlanetWorld::BuildGround()
{
    const FObj S = Section(Root, TEXT("ground"));
    FRandomStream R(int32(Num(S, TEXT("seed"), 7)));
    Offset = FVector2D(R.FRandRange(-9e5f, 9e5f), R.FRandRange(-9e5f, 9e5f));
    Hills = Num(S, TEXT("hills"), 2600); Mountains = Num(S, TEXT("mountains"), 24000); WaterLevel = Num(S, TEXT("water"), -350);
    const FLinearColor Moss = Col(S, TEXT("moss"), FLinearColor::Green), Meadow = Col(S, TEXT("meadow"), FLinearColor::Green), Sand = Col(S, TEXT("sand"), FLinearColor::White), Rock = Col(S, TEXT("rock"), FLinearColor::Gray);

    for (UProceduralMeshComponent* C : Ground) C->DestroyComponent();
    Ground.Reset();
    UMaterialInterface* Material = Mat(TEXT("M_Ground"));
    const float Size = 2 * Extent / Chunks, Step = Size / Quads;
    for (int32 CX = 0; CX < Chunks; ++CX)
        for (int32 CY = 0; CY < Chunks; ++CY)
        {
            const FVector Origin(-Extent + CX * Size, -Extent + CY * Size, 0);
            TArray<FVector> V, N; TArray<int32> T; TArray<FVector2D> UV; TArray<FLinearColor> C; TArray<FProcMeshTangent> Tangents;
            for (int32 I = 0; I <= Quads; ++I)
                for (int32 J = 0; J <= Quads; ++J)
                {
                    const float X = Origin.X + I * Step, Y = Origin.Y + J * Step, Z = HeightAt(X, Y);
                    const FVector Up = NormalAt(X, Y);
                    V.Add(FVector(I * Step, J * Step, Z)); N.Add(Up); UV.Add(FVector2D(X, Y) / 400);
                    FLinearColor K = FMath::Lerp(Moss, Meadow, FMath::Clamp(0.5f + Fbm(FVector2D(X, Y) / 3500, 3) * 1.8f, 0.f, 1.f));
                    K = FMath::Lerp(Sand, K, FMath::SmoothStep(WaterLevel + 60, WaterLevel + 330, Z));
                    K = FMath::Lerp(Rock, K, FMath::SmoothStep(0.68f, 0.84f, float(Up.Z)));
                    C.Add(K);
                    if (I < Quads && J < Quads)
                    {
                        const int32 A = I * (Quads + 1) + J, B = A + 1, D = A + Quads + 1, E = D + 1;
                        T.Append({A, B, D, D, B, E});
                    }
                }
            UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(this);
            Mesh->SetupAttachment(RootComponent);
            Mesh->SetRelativeLocation(Origin);
            Mesh->RegisterComponent();
            Mesh->CreateMeshSection_LinearColor(0, V, T, N, UV, C, Tangents, true, false);
            Mesh->SetMaterial(0, Material);
            Ground.Add(Mesh);
        }
}

void APlanetWorld::BuildWater()
{
    Water->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
    Water->SetWorldLocation(FVector(0, 0, WaterLevel));
    Water->SetWorldScale3D(FVector(Extent * 2 / 100, Extent * 2 / 100, 1));
    Water->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Water->SetCastShadow(false);
    if (UMaterialInterface* M = Mat(TEXT("M_Water")))
    {
        UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, this);
        D->SetVectorParameterValue(TEXT("Color"), Col(Section(Root, TEXT("water")), TEXT("color"), FLinearColor(0.01f, 0.11f, 0.12f)));
        Water->SetMaterial(0, D);
    }
}

UHierarchicalInstancedStaticMeshComponent* APlanetWorld::Scatter(UStaticMesh* Mesh, UMaterialInterface* Material, float CullMetres, bool bShadow, bool bSolid)
{
    auto* H = NewObject<UHierarchicalInstancedStaticMeshComponent>(this);
    H->SetupAttachment(RootComponent);
    H->SetStaticMesh(Mesh);
    H->SetMaterial(0, Material);
    H->SetCastShadow(bShadow);
    H->SetCullDistances(CullMetres * 80, CullMetres * 100);
    H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    H->RegisterComponent();
    return H;
}

void APlanetWorld::BuildPlants()
{
    const FObj S = Section(Root, TEXT("plants")), G = Section(Root, TEXT("ground"));
    for (UHierarchicalInstancedStaticMeshComponent* C : Plants) C->DestroyComponent();
    Plants.Reset();
    for (auto& Cell : GrassCells) Cell.Value->DestroyComponent();
    GrassCells.Reset();

    const FLinearColor Bark = Col(S, TEXT("bark"), FLinearColor(0.13f, 0.08f, 0.07f)), LeafA = Col(S, TEXT("leaf_a"), FLinearColor(0.04f, 0.3f, 0.13f)), LeafB = Col(S, TEXT("leaf_b"), FLinearColor(0.55f, 0.12f, 0.34f));
    const FLinearColor GlowA = Col(S, TEXT("glow_a"), FLinearColor(0.1f, 0.9f, 0.8f)), GlowB = Col(S, TEXT("glow_b"), FLinearColor(0.9f, 0.35f, 0.9f)), Grass = Col(S, TEXT("grass"), FLinearColor(0.09f, 0.31f, 0.07f));
    UMaterialInterface* Leafy = Mat(TEXT("M_Foliage")); UMaterialInterface* Glowing = Mat(TEXT("M_Glow")); UMaterialInterface* Stone = Mat(TEXT("M_Ground"));
    GrassMesh = Plants::GrassTuft(5, Grass).Build(this);

    struct FKind { FShape Shape; UMaterialInterface* Material; int32 Count; float Cull, MinScale, MaxScale, Slope, Clear; bool bShadow, bTilt; };
    const auto Count = [&](const TCHAR* K, int32 D, int32 Share) { return FMath::Clamp(int32(Num(S, K, D)), 0, 200000) / Share; };
    TArray<FKind> Species;
    for (int32 I = 0; I < 4; ++I) Species.Add({Plants::CanopyTree(40 + I, Bark, I == 3 ? LeafB : LeafA), Leafy, Count(TEXT("trees"), 2600, 4), 1600, 0.7f, 1.6f, 0.82f, 900, true, false});
    for (int32 I = 0; I < 2; ++I) Species.Add({Plants::Spire(60 + I, Bark, I ? LeafB : LeafA), Leafy, Count(TEXT("spires"), 700, 2), 1600, 0.7f, 1.5f, 0.75f, 900, true, false});
    for (int32 I = 0; I < 3; ++I) Species.Add({Plants::Mushroom(70 + I, FLinearColor(0.5f, 0.45f, 0.42f), I == 1 ? GlowB * 0.5f : GlowA * 0.35f, I == 1 ? GlowB : GlowA), Glowing, Count(TEXT("mushrooms"), 900, 3), 700, 0.5f, 1.5f, 0.8f, 500, true, false});
    for (int32 I = 0; I < 2; ++I) Species.Add({Plants::Flower(80 + I, Grass, I ? GlowB : GlowA), Glowing, Count(TEXT("flowers"), 14000, 2), 130, 0.8f, 1.7f, 0.8f, 200, false, true});
    for (int32 I = 0; I < 3; ++I) Species.Add({Plants::Rock(90 + I, Col(G, TEXT("rock"), FLinearColor::Gray), Col(G, TEXT("moss"), FLinearColor::Green)), Stone, Count(TEXT("rocks"), 900, 3), 900, 0.4f, 3.6f, 0.5f, 600, true, true});

    int32 Seed = 1000;
    for (const FKind& K : Species)
    {
        FRandomStream R(++Seed);
        auto* H = Scatter(K.Shape.Build(this), K.Material, K.Cull, K.bShadow, false);
        TArray<FTransform> Placed;
        for (int32 Try = 0; Placed.Num() < K.Count && Try < K.Count * 8; ++Try)
        {
            const float X = R.FRandRange(-0.9f, 0.9f) * Extent, Y = R.FRandRange(-0.9f, 0.9f) * Extent;
            if (FVector2D(X, Y).Size() < K.Clear || NearGate(X, Y)) continue;
            // Groves and clearings: each kind follows its own noise.
            if (Fbm(FVector2D(X, Y) / 9000 + FVector2D(Seed * 3.7, Seed * 1.9), 3) < R.FRandRange(-0.25f, 0.2f)) continue;
            const float Z = HeightAt(X, Y);
            const FVector Up = NormalAt(X, Y);
            if (Z < WaterLevel + 180 || Up.Z < K.Slope) continue;
            const FQuat Spin(FVector::UpVector, R.FRandRange(0, UE_TWO_PI));
            const FQuat Tilt = K.bTilt ? FQuat::FindBetweenNormals(FVector::UpVector, Up) : FQuat::Identity;
            Placed.Add(FTransform(Tilt * Spin, FVector(X, Y, Z), FVector(R.FRandRange(K.MinScale, K.MaxScale))));
        }
        H->AddInstances(Placed, false, true);
        Plants.Add(H);
    }
}

void APlanetWorld::StreamGrass()
{
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!bBuilt || !GrassMesh || !PC || !PC->GetPawn()) return;
    const FVector P = PC->GetPawn()->GetActorLocation();
    const FIntPoint Here(FMath::FloorToInt(P.X / GrassCell), FMath::FloorToInt(P.Y / GrassCell));
    for (auto It = GrassCells.CreateIterator(); It; ++It)
        if (FMath::Max(FMath::Abs(It.Key().X - Here.X), FMath::Abs(It.Key().Y - Here.Y)) > GrassRing + 1) { It.Value()->DestroyComponent(); It.RemoveCurrent(); }

    // Plant the nearest missing cell each frame, so walking never hitches.
    FIntPoint Best; int32 BestDistance = MAX_int32;
    for (int32 X = -GrassRing; X <= GrassRing; ++X)
        for (int32 Y = -GrassRing; Y <= GrassRing; ++Y)
            if (const FIntPoint C(Here.X + X, Here.Y + Y); X * X + Y * Y < BestDistance && !GrassCells.Contains(C)) { Best = C; BestDistance = X * X + Y * Y; }
    if (BestDistance == MAX_int32) return;

    FRandomStream R(int32(HashCombine(GetTypeHash(Best.X), GetTypeHash(Best.Y))));
    TArray<FTransform> Placed;
    const int32 Want = FMath::Clamp(int32(Num(Section(Root, TEXT("plants")), TEXT("grass_per_cell"), 1100)), 0, 6000);
    for (int32 I = 0; I < Want; ++I)
    {
        const float X = (Best.X + R.FRand()) * GrassCell, Y = (Best.Y + R.FRand()) * GrassCell, Z = HeightAt(X, Y);
        const FVector Up = NormalAt(X, Y);
        if (Z < WaterLevel + 230 || Up.Z < 0.8f) continue;
        Placed.Add(FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Up) * FQuat(FVector::UpVector, R.FRandRange(0, UE_TWO_PI)), FVector(X, Y, Z), FVector(R.FRandRange(0.7f, 1.5f))));
    }
    auto* H = Scatter(GrassMesh, Mat(TEXT("M_Foliage")), 110, false, false);
    H->AddInstances(Placed, false, true);
    GrassCells.Add(Best, H);
}

void APlanetWorld::BuildDeposits()
{
    for (UHierarchicalInstancedStaticMeshComponent* C : DepositMeshes) C->DestroyComponent();
    DepositMeshes.Reset(); Kinds.Reset(); Deposits.SetNum(DungeonDeposits);
    const TArray<TSharedPtr<FJsonValue>>* List;
    if (!Root->TryGetArrayField(TEXT("resources"), List)) return;
    for (const TSharedPtr<FJsonValue>& Entry : *List)
    {
        const FObj* Found;
        if (!Entry->TryGetObject(Found)) continue;
        const FObj O = *Found;
        const int32 Index = Kinds.Num();
        FResourceKind K;
        if (!O->TryGetStringField(TEXT("name"), K.Name)) continue;
        O->TryGetStringField(TEXT("state"), K.State);
        K.Color = Col(O, TEXT("color"), FLinearColor::White);
        K.Amount = FMath::Max(1.f, Num(O, TEXT("amount"), 80));
        Kinds.Add(K);

        // The name seeds placement, so adding a resource leaves the others where they were.
        FRandomStream R(int32(FCrc::StrCrc32(*K.Name)));
        const FShape Shape = K.State == TEXT("gas") ? Plants::Vent(Index, K.Color) : K.State == TEXT("liquid") ? Plants::Pool(Index, K.Color) : Plants::Crystal(Index, K.Color);
        auto* H = Scatter(Shape.Build(this), Mat(TEXT("M_Glow")), 900, true, false);
        TArray<FTransform> Places;
        const int32 Want = FMath::Clamp(int32(Num(O, TEXT("deposits"), 150)), 0, 5000);
        for (int32 Try = 0; Places.Num() < Want && Try < Want * 20; ++Try)
        {
            // The first few sit near the landing site.
            const float Spread = Places.Num() < 3 ? 7000 : Extent * 0.85f;
            const float X = R.FRandRange(-Spread, Spread), Y = R.FRandRange(-Spread, Spread), Z = HeightAt(X, Y);
            const FVector Up = NormalAt(X, Y);
            if (NearGate(X, Y) || FVector2D(X, Y).Size() < 700 || Z < WaterLevel + 150 || Up.Z < (K.State == TEXT("liquid") ? 0.93f : 0.7f)) continue;
            FDeposit D;
            D.Kind = Index; D.Instance = Places.Num(); D.Left = D.Full = K.Amount;
            D.Place = FTransform(FQuat::FindBetweenNormals(FVector::UpVector, Up) * FQuat(FVector::UpVector, R.FRandRange(0, UE_TWO_PI)), FVector(X, Y, Z), FVector(R.FRandRange(0.7f, 1.3f)));
            Places.Add(D.Place);
            Deposits.Add(D);
        }
        H->AddInstances(Places, false, true);
        DepositMeshes.Add(H);
    }
}

FMineTarget APlanetWorld::FindTarget(const FVector& Eye, const FVector& Aim) const
{
    FMineTarget Best;
    float Nearest = Reach;
    for (int32 I = 0; I < Deposits.Num(); ++I)
    {
        const FDeposit& D = Deposits[I];
        const float Scale = D.Place.GetScale3D().X;
        const FVector Middle = D.Place.GetLocation() + FVector(0, 0, 70 * Scale);
        const float Along = (Middle - Eye) | Aim;
        if ((D.Left <= 0 && !D.bBasin) || D.bLocked || (D.bHigh && Eye.Z < D.Place.GetLocation().Z + 70) || !Kinds.IsValidIndex(D.Kind) || Along < 0 || Along > Nearest) continue;
        if (FVector::DistSquared(Eye + Aim * Along, Middle) > FMath::Square(125 * Scale)) continue;
        Nearest = Along;
        Best.Kind = D.Kind; Best.Deposit = I; Best.Point = Eye + Aim * Along;
    }
    float Along = Nearest;
    if (const int32 Block = Blocks ? Blocks->Find(Eye, Aim, Nearest, Along) : INDEX_NONE; Block != INDEX_NONE)
    {
        Best.Block = Block; Best.Deposit = INDEX_NONE; Best.Kind = Blocks->KindOf(Block); Best.Point = Eye + Aim * Along;
    }
    // Lakes: the beam meets the surface before the ground.
    if (!Best.IsValid() && Aim.Z < -0.02f && Eye.Z > WaterLevel)
    {
        const float Down = (WaterLevel - Eye.Z) / Aim.Z;
        const FVector P = Eye + Aim * Down;
        if (Down < Reach && HeightAt(P.X, P.Y) < WaterLevel)
            if (const int32 Lake = Kinds.IndexOfByPredicate([](const FResourceKind& K) { return K.State == TEXT("liquid"); }); Lake != INDEX_NONE) { Best.Kind = Lake; Best.Point = P; }
    }
    return Best;
}

float APlanetWorld::Mine(const FMineTarget& Target, float DeltaSeconds)
{
    const float Bite = Rate * DeltaSeconds;
    if (Target.Block != INDEX_NONE) return Blocks->Take(Target.Block, Bite);
    if (Target.Deposit == INDEX_NONE) return Bite;
    FDeposit& D = Deposits[Target.Deposit];
    if (D.bBasin) return 0;
    const float Taken = FMath::Min(Bite * D.Flow, D.Left);
    D.Left -= Taken;
    if (Target.Deposit < DungeonDeposits) return Taken;
    if (D.Left <= 0) D.RegrowAt = GetWorld()->GetTimeSeconds() + RegrowSeconds;
    ShowDeposit(D);
    return Taken;
}

int32 APlanetWorld::LiquidIn(const TMap<FString, float>& Pack) const
{
    int32 Best = INDEX_NONE;
    float Most = 0;
    for (int32 I = 0; I < Kinds.Num(); ++I)
    {
        const float* Has = Pack.Find(Kinds[I].Name);
        if (Kinds[I].State != TEXT("liquid") || !Has || *Has < 0.5f) continue;
        if (Kinds[I].Name == TEXT("Water")) return I;
        if (*Has > Most) { Most = *Has; Best = I; }
    }
    return Best;
}

int32 APlanetWorld::LiquidFor(const TMap<FString, float>& Pack, const FDeposit& Basin) const
{
    if (Basin.Wants.IsEmpty()) return LiquidIn(Pack);
    return Pack.FindRef(Basin.Wants) >= 0.5f ? KindNamed(Basin.Wants) : INDEX_NONE;
}

int32 APlanetWorld::SpendGas(TMap<FString, float>& Pack, float DeltaSeconds) const
{
    int32 Best = INDEX_NONE;
    for (int32 I = 0; I < Kinds.Num(); ++I) if (Kinds[I].State == TEXT("gas") && Pack.FindRef(Kinds[I].Name) >= 0.5f && (Best == INDEX_NONE || Pack.FindRef(Kinds[I].Name) > Pack.FindRef(Kinds[Best].Name))) Best = I;
    if (Best != INDEX_NONE) Pack[Kinds[Best].Name] = FMath::Max(0.f, Pack[Kinds[Best].Name] - 10 * DeltaSeconds);
    return Best;
}

int32 APlanetWorld::Pour(TMap<FString, float>& Pack, int32 Basin, float DeltaSeconds)
{
    FDeposit& D = Deposits[Basin];
    const int32 Liquid = LiquidFor(Pack, D);
    if (!CanPour() || !D.bBasin || D.bLocked || Liquid == INDEX_NONE || D.Left >= D.Full) return INDEX_NONE;
    float& Has = Pack[Kinds[Liquid].Name];
    const float Moved = FMath::Min3(PourSpeed() * DeltaSeconds, Has, D.Full - D.Left);
    Has -= Moved; D.Left += Moved;
    return Liquid;
}

float APlanetWorld::Remaining(const FMineTarget& Target) const
{
    if (Target.Block != INDEX_NONE) return Blocks->Left(Target.Block);
    return Target.Deposit == INDEX_NONE ? 1 : Deposits[Target.Deposit].Left / Deposits[Target.Deposit].Full;
}

void APlanetWorld::ShowDeposit(const FDeposit& D)
{
    FTransform Shown = D.Place;
    const float Full = D.Left / Kinds[D.Kind].Amount;
    Shown.SetScale3D(D.Place.GetScale3D() * (Full > 0 ? 0.35f + 0.65f * Full : 0.001f));
    DepositMeshes[D.Kind]->UpdateInstanceTransform(D.Instance, Shown, false, true, true);
}

void APlanetWorld::Regrow()
{
    for (int32 I = DungeonDeposits; I < Deposits.Num(); ++I)
        if (FDeposit& D = Deposits[I]; D.Left <= 0 && GetWorld()->GetTimeSeconds() >= D.RegrowAt) { D.Left = D.Full; ShowDeposit(D); }
}

void APlanetWorld::SetIndoors(bool bIndoors)
{
    Sun->SetVisibility(!bIndoors);
    SkyLight->SetIntensity(bIndoors ? 0.2f : 1);
    Clouds->SetVisibility(!bIndoors && Flag(Section(Root, TEXT("sky")), TEXT("clouds"), true));
}

/** `-Tour=FOLDER` photographs the world from fixed stops, then quits. It works off-screen. */
void APlanetWorld::TakeTour(float DeltaSeconds)
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    AWanderer* Walker = PC ? Cast<AWanderer>(PC->GetPawn()) : nullptr;
    if (!Walker) return;
    constexpr float FirstStop = 12, PerStop = 6;
    TourClock += DeltaSeconds;
    const int32 Stop = FMath::FloorToInt((TourClock - FirstStop) / PerStop);
    if (Stop <= TourStop) return;
    if (TourStop >= 0) UE_LOG(LogVerdant, Display, TEXT("Tour stop %d done, pack holds %d kinds, %.1f fps"), TourStop, Walker->Pack.Num(), 1 / FMath::Max(DeltaSeconds, 0.0001f));
    TourStop = Stop;

    FVector Where(0, 0, 0); FRotator Look(9, 28, 0);
    const auto Visit = [&](const TCHAR* State)
    {
        for (const FDeposit& D : MakeArrayView(Deposits).RightChop(DungeonDeposits))
            if (Kinds[D.Kind].State == State)
            {
                const FVector P = D.Place.GetLocation() + FVector(-520, 0, 0), Eye(P.X, P.Y, HeightAt(P.X, P.Y) + 162);
                Where = P; Look = (D.Place.GetLocation() + FVector(0, 0, 70 * D.Place.GetScale3D().X) - Eye).Rotation();
                return;
            }
    };
    if (Stop == 1) Look = FRotator(-6, 160, 0);
    else if (Stop == 2) Visit(TEXT("solid"));
    else if (Stop == 3) Visit(TEXT("liquid"));
    else if (Stop == 4) Visit(TEXT("gas"));
    else if (Stop == 5)
    {
        // The nearest shore, facing out over the water.
        for (float R = 1000; R < Extent * 0.8f; R += 400)
            for (int32 A = 0; A < 48; ++A)
            {
                const FVector D = FRotator(0, A * 7.5f, 0).Vector();
                if (HeightAt(D.X * (R + 700), D.Y * (R + 700)) < WaterLevel - 60 && HeightAt(D.X * R, D.Y * R) > WaterLevel + 40) { Where = D * R; Look = FRotator(-14, A * 7.5f, 0); R = Extent; break; }
            }
    }
    else if (Stop >= 6) { FPlatformMisc::RequestExit(false); return; }
    Walker->bAutoMine = Stop >= 2;
    Walker->TeleportTo(FVector(Where.X, Where.Y, HeightAt(Where.X, Where.Y) + 95), FRotator::ZeroRotator, false, true);
    PC->SetControlRotation(Look);
    FTimerHandle Timer;
    GetWorldTimerManager().SetTimer(Timer, [this, Stop]() { FScreenshotRequest::RequestScreenshot(TourFolder / FString::Printf(TEXT("stop%d.png"), Stop), true, false); }, PerStop - 1.5f, false);
}
