#include "Garden.h"
#include "Approach.h"
#include "Companion.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HallShapes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PlanetWorld.h"
#include "Wanderer.h"

DEFINE_LOG_CATEGORY_STATIC(LogGarden, Log, All);
using namespace HallShapes;

namespace
{
    const FVector Centre(26000, 0, 80000);
    const FVector ApproachCentre(26000, -8500, 80000);
    constexpr int32 ScaleBasin = APlanetWorld::ApproachStart, ScaleSpring = ScaleBasin + 1;
    constexpr float Radius = 2600, Tall = 1500, LedgeTop = 450, LedgeEdge = -1750, LedgeHalf = 650, RootsAt = 1250, HeartHigh = 400;
    constexpr int32 Sides = 16;

    // Pouring moves 30 a second, so a root takes one person 5 s, plus about 2.5 to reach the next. Pinned, it dries in 20.
    // Alone, the first dries while the fourth is being poured. Two people with full packs need about 13 s.
    // The springs give 54 a second, so a packful of 300, enough for two roots, takes about 6 s.
    // World/bosses.json can change these while the game runs.
    float RootFull = 150, RootLeak = 7.5f, HeartFull = 900, OpenSeconds = 14, SpringRate = 150;
    float SweepEvery = 10, WarnSeconds = 2.2f, SweepSpeed = 72, SprayEvery = 13, SpraySeconds = 2, SprayAmount = 45;
    constexpr float GateFull = 120, SpringFull = 300, SpringFlow = 3, ArmLong = 2400, ArmHigh = 60;
    const FKnob Knobs[] = {
        {TEXT("root_amount"), RootFull, 5, 5000}, {TEXT("root_dries_per_second"), RootLeak, 0, 500}, {TEXT("heart_amount"), HeartFull, 5, 10000}, {TEXT("heart_open_seconds"), OpenSeconds, 1, 600}, {TEXT("spring_refill_rate"), SpringRate, 1, 2000},
        {TEXT("sweep_every"), SweepEvery, 1, 300}, {TEXT("sweep_warning_seconds"), WarnSeconds, 0.3f, 30}, {TEXT("sweep_speed"), SweepSpeed, 5, 360},
        {TEXT("spray_every"), SprayEvery, 1, 600}, {TEXT("spray_seconds"), SpraySeconds, 0.2f, 60}, {TEXT("spray_amount"), SprayAmount, 0, 5000}};

    constexpr int32 FirstRoot = APlanetWorld::GardenRoots, HeartId = FirstRoot + 4, Silver = HeartId + 1, Gold = HeartId + 2;
    const TCHAR* RootNames[] = {TEXT("north-east root"), TEXT("south-east root"), TEXT("south-west root"), TEXT("north-west root")};
    const FLinearColor SilverGlow(0.7f, 0.75f, 0.95f, 0.25f), GoldGlow(1, 0.6f, 0.1f, 0.3f);
    const FLinearColor Withered(0.17f, 0.12f, 0.08f, 0), DeadLeaf(0.2f, 0.15f, 0.09f);

    FVector RootAt(int32 I) { return Centre + Round(45 + I * 90, RootsAt, 0); }
    FVector SpringAt(int32 I) { return Centre + Round(I ? -90 : 90, 2050, 0); }
    FVector LedgeSpot(float Y) { return Centre + FVector(-2030, Y, LedgeTop + 95); }

    void Append(FShape& To, const FShape& From, const FTransform& At)
    {
        for (const FVector& P : From.Positions) To.Positions.Add(At.TransformPosition(P));
        for (const FVector& N : From.Normals) To.Normals.Add(At.TransformVectorNoScale(N));
        To.Colors.Append(From.Colors); To.Sway.Append(From.Sway);
    }
    FShape Room()
    {
        FShape S;
        for (int32 I = 0; I < Sides; ++I)
        {
            const float A = 360.f * I / Sides, B = 360.f * (I + 1) / Sides;
            const FLinearColor Dust(0.2f, 0.16f, 0.11f, 0);
            for (int32 R = 0; R < 4; ++R)
                Quad(S, Round(A, Radius * R / 4, 0), Round(A, Radius * (R + 1) / 4, 0), Round(B, Radius * (R + 1) / 4, 0), Round(B, Radius * R / 4, 0), FVector::UpVector, Dust * ((I + R) % 2 ? 1.f : 0.85f));
            Quad(S, Round(A, Radius, 0), Round(B, Radius, 0), Round(B, Radius, Tall), Round(A, Radius, Tall), -Round((A + B) / 2, 1, 0), I % 2 ? Stone : DarkStone);
            S.Tri(Round(A, Radius, Tall), Round(B, Radius, Tall), FVector(0, 0, Tall + 700), FVector::DownVector, DarkStone, 0, 0, 0);
            if (I != Sides / 2) Turned(S, Round(A, Radius - 40, 0), {{0, 130}, {60, 125}, {110, 80}, {Tall - 180, 70}, {Tall, 150}}, 6, PaleStone);
        }
        Slab(S, FVector((LedgeEdge - Radius) / 2, 0, LedgeTop / 2), FVector((LedgeEdge + Radius) / 2, LedgeHalf, LedgeTop / 2), PaleStone);
        for (int32 I = 0; I < 2; ++I) Turned(S, SpringAt(I) - Centre, {{0, 235}, {26, 225}, {30, 195}, {2, 185}}, 20, PaleStone);
        for (int32 I = 0; I < 4; ++I) Turned(S, RootAt(I) - Centre, {{0, 235}, {30, 225}, {36, 200}, {4, 185}}, 20, Stone);
        return S;
    }
    FShape Husk()
    {
        FShape S;
        Turned(S, FVector::ZeroVector, {{0, 230}, {40, 190}, {120, 130}, {220, 105}, {300, 120}, {340, 150}, {350, 60}}, 9, Withered);
        for (int32 I = 0; I < 4; ++I)
        {
            // Each root arches out of the trunk and lies down in its basin.
            const float A = 45 + I * 90;
            S.Tube({Round(A, 90, 130), Round(A + 6, 330, 210), Round(A - 5, 640, 130), Round(A + 4, 960, 75), Round(A, 1170, 40), Round(A - 3, 1330, 8)}, {75, 62, 52, 44, 36, 14}, 8, Withered, 0);
        }
        return S;
    }
    FShape ArmShape()
    {
        FShape S;
        TArray<FVector> Spine; TArray<float> Girth;
        for (int32 I = 0; I <= 12; ++I) { const float T = I / 12.f; Spine.Add(FVector(120 + T * (ArmLong - 120), FMath::Sin(T * 9) * 38, 34 - T * 10)); Girth.Add(62 - 42 * T); }
        S.Tube(Spine, Girth, 8, FLinearColor(0.32f, 0.13f, 0.07f, 0.12f), 0);
        // Thorns make it readable from afar.
        for (int32 I = 1; I < 12; ++I) Turned(S, Spine[I], {{0, 22}, {75, 1}}, 5, FLinearColor(1, 0.3f, 0.08f, 0.5f));
        return S;
    }
    FShape Petal()
    {
        FShape S;
        const FLinearColor Deep(0.6f, 0.05f, 0.25f, 0.04f), Tip(0.95f, 0.35f, 0.5f, 0.12f);
        // A cupped blade along +X, drawn on both sides.
        for (int32 I = 0; I < 6; ++I)
        {
            const float A = I / 6.f, B = (I + 1) / 6.f, WA = FMath::Sin(A * 2.75f + 0.25f) * 95, WB = I == 5 ? 2 : FMath::Sin(B * 2.75f + 0.25f) * 95;
            const FVector PA(A * 330, 0, A * A * -45), PB(B * 330, 0, B * B * -45);
            for (const float Side : {-1.f, 1.f})
                for (const float Face : {-1.f, 1.f}) Quad(S, PA, PB, PB + FVector(0, Side * WB, 28), PA + FVector(0, Side * WA, 28), FVector(0, 0, Face), FMath::Lerp(Deep, Tip, A));
        }
        return S;
    }
    FShape HeartShape()
    {
        FShape S;
        Turned(S, FVector::ZeroVector, {{-60, 1}, {-40, 42}, {0, 62}, {40, 42}, {60, 1}}, 12, FLinearColor(1, 0.65f, 0.15f, 1));
        return S;
    }
    FShape Trees(bool bAlive)
    {
        FShape S;
        for (int32 I = 0; I < 14; ++I)
        {
            const float A = 26 + I * 23.6f;
            if (A > 158 && A < 202) continue;   // The ledge stands here.
            const FLinearColor Leaf = !bAlive ? DeadLeaf : I % 3 ? FLinearColor(0.04f, 0.3f, 0.13f) : FLinearColor(0.75f, 0.2f, 0.45f);
            Append(S, Plants::CanopyTree(200 + I, bAlive ? FLinearColor(0.13f, 0.08f, 0.07f) : FLinearColor(0.12f, 0.1f, 0.08f), Leaf), FTransform(FRotator(0, I * 77, 0), Round(A, 2330, 0), FVector(bAlive ? 0.75f : 0.6f)));
        }
        return S;
    }
    FShape Meadow(int32 Ring)
    {
        FShape S;
        FRandomStream R(700 + Ring);
        const FLinearColor Grass(0.09f, 0.31f, 0.07f), Colors[] = {FLinearColor(0.1f, 0.9f, 0.8f), FLinearColor(0.9f, 0.35f, 0.9f), FLinearColor(1, 0.65f, 0.15f)};
        const FShape Blade = Plants::GrassTuft(5, Grass);
        const FShape Heads[] = {Plants::Flower(80, Grass, Colors[0]), Plants::Flower(81, Grass, Colors[1]), Plants::Flower(82, Grass, Colors[2])};
        for (int32 I = 0; I < 150 + Ring * 110; ++I)
        {
            const FVector P = Round(R.FRandRange(0, 360), FMath::Lerp(260.f, 2450.f, (Ring + R.FRand()) / 3), 0);
            if (P.X < LedgeEdge && FMath::Abs(P.Y) < LedgeHalf) continue;
            Append(S, R.FRand() < 0.55f ? Blade : Heads[R.RandRange(0, 2)], FTransform(FRotator(0, R.FRandRange(0, 360), 0), P, FVector(R.FRandRange(1.0f, 1.9f))));
        }
        return S;
    }
}

AGarden::AGarden() { FirstId = FirstRoot; EndId = Gold + 1; }

bool AGarden::Holds(const FVector& P) const { return (P.Z > Centre.Z - 3000 && FVector::Dist2D(P, Centre) < Radius + 500) || Approach::In(P, ApproachCentre); }
bool AGarden::OnFloor(const FVector& P) const { return FVector::Dist2D(P, Centre) < Radius + 500 && P.Z > Centre.Z - 3000 && P.Z < Centre.Z + LedgeTop - 50; }
FVector AGarden::Clamp(const FVector& P) const { if (bApproach) return ApproachCentre + FVector(FMath::Clamp(P.X - ApproachCentre.X, -1600.0, 1600.0), FMath::Clamp(P.Y - ApproachCentre.Y, -420.0, 420.0), P.Z - ApproachCentre.Z); return Centre + ((P - Centre) * FVector(1, 1, 0)).GetClampedToMaxSize(Radius - 350); }
FVector AGarden::Around(const FVector& From, const FVector& To) const
{
    if (Approach::In(From, ApproachCentre)) return To;
    // Past the trunk on whichever side is shorter.
    const FVector Closest = FMath::ClosestPointOnSegment(FVector(Centre.X, Centre.Y, 0), From * FVector(1, 1, 0), To * FVector(1, 1, 0));
    const FVector Off = Closest - FVector(Centre.X, Centre.Y, 0);
    if (Off.Size() > 320) return To;
    const FVector Way = (To - From).GetSafeNormal2D(), Side = FVector(-Way.Y, Way.X, 0) * ((Off | FVector(-Way.Y, Way.X, 0)) < 0 ? -1 : 1);
    return FVector(Centre.X, Centre.Y, To.Z) + Side * 520;
}
int32 AGarden::SpringFor(int32 Basin) const { return Basin == ScaleBasin ? ScaleSpring : Basin == HeartId ? Gold : Silver; }
int32 AGarden::Pinned() const { int32 N = 0; for (const bool b : bPinned) N += b; return N; }

int32 AGarden::NextPour(int32 Current) const
{
    if (bApproach) return ScaleBasin;
    if (State == EMood::Bloomed) return INDEX_NONE;
    if (State == EMood::Open) return HeartId;
    // Stays with a root until it is pinned, then takes the nearest free one that is not the player's.
    if (Current >= FirstRoot && Current < HeartId && !bPinned[Current - FirstRoot]) return Current;
    int32 Theirs = INDEX_NONE, Free = 0, Best = Current;
    float Near = MAX_flt;
    for (int32 I = 0; I < 4; ++I)
    {
        Free += !bPinned[I];
        if (const float D = Player ? FVector::Dist2D(Player->GetActorLocation(), RootAt(I)) : 0; !bPinned[I] && D < Near) { Near = D; Theirs = I; }
    }
    Near = MAX_flt;
    for (int32 I = 0; I < 4; ++I)
        if (const float D = Carl ? FVector::Dist2D(Carl->GetActorLocation(), RootAt(I)) : 0; !bPinned[I] && (I != Theirs || Free == 1) && D < Near) { Near = D; Best = FirstRoot + I; }
    return Best;
}

void AGarden::BeginPlay()
{
    Super::BeginPlay();
    Part(Approach::Walkway(Stone), TEXT("M_Ground"), RootComponent)->SetWorldLocation(ApproachCentre);
    Block(ApproachCentre + FVector(0, 0, -70), FVector(Approach::HalfLength, Approach::HalfWidth, 70));
    for (const float Side : {-1.f, 1.f}) Block(ApproachCentre + FVector(0, Side * Approach::HalfWidth, 160), FVector(Approach::HalfLength, 35, 160));
    Part(BowlShape(150), TEXT("M_Ground"), RootComponent)->SetWorldLocation(ApproachCentre + FVector(-100, 0, 0));
    ApproachSilver = Part(Disc(SilverGlow, 125), TEXT("M_Glow"), RootComponent);
    ApproachSilver->SetWorldLocation(ApproachCentre + FVector(-100, 0, 2));
    FShape Balance;
    Slab(Balance, FVector::ZeroVector, FVector(550, 30, 25), PaleStone);
    for (const float Side : {-1.f, 1.f}) Slab(Balance, FVector(Side * 530, 0, -150), FVector(22, 22, 130), SilverGlow);
    ApproachBeam = Part(Balance, TEXT("M_Glow"), RootComponent);
    ApproachBeam->SetWorldLocation(ApproachCentre + FVector(450, 0, 510));
    FShape Fulcrum;
    Turned(Fulcrum, FVector(450, 0, 0), {{0, 90}, {420, 55}, {510, 80}}, 8, Stone);
    Part(Fulcrum, TEXT("M_Ground"), RootComponent)->SetWorldLocation(ApproachCentre);
    Part(Approach::Mark(SilverGlow), TEXT("M_Glow"), RootComponent)->SetWorldLocation(ApproachCentre + FVector(-1100, 250, 8));
    Part(Plants::Crystal(401, SilverGlow), TEXT("M_Glow"), RootComponent)->SetWorldLocation(ApproachCentre + FVector(-1100, 250, 30));
    ApproachVeil = Part(Doorway(FLinearColor(0.8f, 0.7f, 0.9f, 0.7f)), TEXT("M_Glow"), RootComponent);
    ApproachVeil->SetWorldLocation(ApproachCentre + FVector(450, 0, 0));
    ApproachGate = Block(ApproachCentre + FVector(450, 0, 180), FVector(45, Approach::HalfWidth, 180));
    Part(Doorway(FLinearColor(1, 0.8f, 0.45f, 0.8f)), TEXT("M_Glow"), RootComponent)->SetWorldLocation(ApproachCentre + FVector(1700, 0, 0));
    Lamp(ApproachCentre + FVector(-300, 0, 320), SilverGlow, 70, 1700);
    Part(Room(), TEXT("M_Ground"), RootComponent)->SetWorldLocation(Centre);
    Block(Centre - FVector(0, 0, 100), FVector(Radius + 300, Radius + 300, 100));
    for (int32 I = 0; I < Sides; ++I) { const float Yaw = 360.f * (I + 0.5f) / Sides; Block(Centre + Round(Yaw, Radius + 60, Tall / 2), FVector(100, 620, Tall), Yaw); }
    Block(Centre + FVector((LedgeEdge - Radius) / 2, 0, LedgeTop / 2), FVector((LedgeEdge + Radius) / 2, LedgeHalf, LedgeTop / 2));
    // Its trunk, turned a little so nobody catches on a corner between two roots.
    for (const float Yaw : {0.f, 45.f}) Block(Centre + FVector(0, 0, 170), FVector(135, 135, 170), Yaw);
    Part(Doorway(FLinearColor(1, 0.8f, 0.45f, 0.8f)), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Centre + FVector(-Radius + 110, 0, LedgeTop));
    Lamp(Centre + FVector(-2300, 0, LedgeTop + 260), FLinearColor(1, 0.8f, 0.5f), 12, 1400);
    Exit = Part(Doorway(FLinearColor(0.3f, 1, 0.55f, 1)), TEXT("M_Glow"), RootComponent);
    Exit->SetWorldLocation(Centre + FVector(LedgeEdge + 25, 0, 0));
    ExitLamp = Lamp(Centre + FVector(LedgeEdge + 300, 0, 250), FLinearColor(0.3f, 1, 0.55f), 50, 2300);
    for (int32 I = 0; I < 3; ++I) SkyLamps.Add(Lamp(Centre + Round(60 + I * 120, 1300, 1150), FLinearColor::White, 60, 4200));

    for (int32 I = 0; I < 2; ++I)
    {
        Part(Disc(I ? GoldGlow : SilverGlow, 192), TEXT("M_Glow"), RootComponent)->SetWorldLocation(SpringAt(I) + FVector(0, 0, 22));
        Lamp(SpringAt(I) + FVector(0, 0, 200), I ? GoldGlow : SilverGlow, 25, 1500);
    }
    for (int32 I = 0; I < 4; ++I)
    {
        RootWater.Add(Part(Disc(SilverGlow, 190), TEXT("M_Glow"), RootComponent));
        RootLamps.Add(Lamp(RootAt(I) + FVector(0, 0, 170), SilverGlow, 0, 1300));
    }
    Part(Husk(), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Centre);
    const FShape Blade = Petal();
    for (int32 I = 0; I < 14; ++I) Petals.Add(Part(Blade, TEXT("M_Glow"), RootComponent));
    Heart = Part(HeartShape(), TEXT("M_Glow"), RootComponent);
    Heart->SetWorldLocation(Centre + FVector(0, 0, HeartHigh));
    HeartLamp = Lamp(Centre + FVector(0, 0, HeartHigh + 160), FLinearColor(1, 0.6f, 0.2f), 0, 2600);
    Arm = Part(ArmShape(), TEXT("M_Glow"), RootComponent);
    Spray = Part(Plants::Beam(), TEXT("M_Beam"), RootComponent);
    if (UMaterialInstanceDynamic* M = Spray->CreateDynamicMaterialInstance(0)) M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.1f, 0.5f, 1));
    DeadTrees = Part(Trees(false), TEXT("M_Foliage"), RootComponent); DeadTrees->SetWorldLocation(Centre);
    LiveTrees = Part(Trees(true), TEXT("M_Foliage"), RootComponent); LiveTrees->SetWorldLocation(Centre);
    for (int32 I = 0; I < 3; ++I) { Flowers.Add(Part(Meadow(I), TEXT("M_Glow"), RootComponent)); Flowers.Last()->SetWorldLocation(Centre); Flowers.Last()->SetCastShadow(false); }

    BuildGate(GatePlace(), APlanetWorld::GardenBasin, TEXT("garden"), TEXT("Nectar"), GateFull, FLinearColor(1, 0.65f, 0.2f, 1));
    Reset();
    Pose(0);
    const auto Flag = [](const TCHAR* Name) { return FParse::Param(FCommandLine::Get(), Name); };
    bTestSolo = Flag(TEXT("GardenSolo")); bTestBloom = Flag(TEXT("GardenBloom"));
    if (Flag(TEXT("GardenTest")) || bTestSolo || bTestBloom) { TestClock = 0; Planet->Progress.Skills.Add(TEXT("pour")); }
    FString ApproachMode;
    if (FParse::Value(FCommandLine::Get(), TEXT("ApproachTest="), ApproachMode) && ApproachMode.Equals(TEXT("garden"), ESearchCase::IgnoreCase))
    {
        FString SavePath;
        if (FParse::Value(FCommandLine::Get(), TEXT("SaveFile="), SavePath) && !SavePath.IsEmpty())
        {
            ApproachTestClock = 0; Planet->Progress.Skills.Add(TEXT("pour")); Planet->Progress.Skills.Remove(TEXT("set"));
            Planet->Progress.Beaten.Remove(TEXT("husk")); Planet->Progress.Gates.Remove(TEXT("garden_approach"));
        }
        else { UE_LOG(LogGarden, Error, TEXT("APPROACH TEST requires -SaveFile=PATH")); FPlatformMisc::RequestExit(true); }
    }
}

void AGarden::Reset()
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    const auto Set = [&](int32 Id, const TCHAR* Label, const TCHAR* Kind, float Full, float Left, const FVector& At, float Size, bool bBasin)
    {
        FDeposit& D = All[Id];
        D.Kind = Planet->KindNamed(Kind); D.Label = Label; D.Full = Full; D.Left = Left; D.bBasin = bBasin; D.bLocked = false;
        D.Wants = bBasin ? Kind : TEXT("");
        D.Place = FTransform(FQuat::Identity, At - FVector(0, 0, 70 * Size), FVector(Size));
    };
    for (int32 I = 0; I < 4; ++I)
    {
        Set(FirstRoot + I, RootNames[I], TEXT("Mercuria"), RootFull, 0, RootAt(I) + FVector(0, 0, 25), 1.5f, true);
        bPinned[I] = false; Before[I] = 0; PouredAt[I] = -100;
    }
    Set(HeartId, TEXT("Husk's heart"), TEXT("Nectar"), HeartFull, 0, Centre + FVector(0, 0, HeartHigh), 1.2f, true);
    All[HeartId].bLocked = true;
    Set(Silver, TEXT("silver spring"), TEXT("Mercuria"), SpringFull, SpringFull, SpringAt(0) + FVector(0, 0, 20), 1.4f, false);
    Set(Gold, TEXT("golden spring"), TEXT("Nectar"), SpringFull, SpringFull, SpringAt(1) + FVector(0, 0, 20), 1.4f, false);
    All[Silver].Flow = All[Gold].Flow = SpringFlow;
    State = EMood::Asleep; Clock = Gape = Bloom = Warning = ArmLeft = ArmLift = SprayLeft = 0; UntilSweep = 5; UntilSpray = SprayEvery; SprayRoot = INDEX_NONE; bWarned = false;
}

void AGarden::Enter()
{
    Reset();
    bInside = true;
    Planet->SetIndoors(true);
    bApproach = Planet->DepositsForDungeon().IsValidIndex(ScaleSpring) && !Planet->CanSet() && !Planet->Progress.Beaten.Contains(TEXT("husk")) && !Planet->Progress.Gates.Contains(TEXT("garden_approach")) && TestClock < 0;
    ApproachOpen = 0; bApproachPassed = false; ApproachGate->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); ApproachVeil->SetVisibility(true);
    if (bApproach)
    {
        FirstId = ScaleBasin; EndId = ScaleSpring + 1;
        TArray<FDeposit>& All = Planet->DepositsForDungeon();
        FDeposit& Basin = All[ScaleBasin];
        Basin.Label = TEXT("Scales pan"); Basin.Kind = Planet->KindNamed(TEXT("Mercuria")); Basin.Wants = TEXT("Mercuria"); Basin.bBasin = true; Basin.bLocked = false; Basin.Full = 120; Basin.Left = 0;
        Basin.Place = FTransform(FQuat::Identity, ApproachCentre + FVector(-100, 0, 0), FVector(1.2f));
        FDeposit& Spring = All[ScaleSpring];
        Spring.Label = TEXT("Scales silver spring"); Spring.Kind = Basin.Kind; Spring.bBasin = false; Spring.bLocked = false; Spring.Flow = 3; Spring.Full = Spring.Left = 300;
        Spring.Place = FTransform(FQuat::Identity, ApproachCentre + FVector(-1100, 250, -35), FVector(1.3f));
    }
    Send(Player, bApproach ? ApproachCentre + FVector(-1500, -120, 95) : LedgeSpot(0), 0);
    if (Carl) { Send(Carl, bApproach ? ApproachCentre + FVector(-1500, 120, 95) : LedgeSpot(-220), 0); Carl->Interrupt(bApproach ? TEXT("The Scales pan takes Mercuria. I can refill from the silver spring and pour it while you cross to the far latch. We can switch jobs.") : TEXT("You and your friend entered the Dry Garden and stand on its ledge. The Husk sleeps below.")); }
    Announce(bApproach ? TEXT("The silver pan has weight enough to lift the way.") : TEXT("It has thirsted so long that it strikes at every hand."));
}

void AGarden::Leave()
{
    bInside = false;
    bApproach = false; FirstId = FirstRoot; EndId = Gold + 1;
    Planet->SetIndoors(false);
    const FVector2D G = GatePlace() - GatePlace().GetSafeNormal() * 520;
    const float Yaw = FVector(-G, 0).Rotation().Yaw;
    Send(Player, FVector(G, Planet->HeightAt(G.X, G.Y) + 120), Yaw);
    if (Carl) { Send(Carl, FVector(G.X + 220, G.Y + 40, Planet->HeightAt(G.X + 220, G.Y + 40) + 120), Yaw); Carl->Interrupt(TEXT("You and your friend are back outside.")); }
}

void AGarden::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!FindPeople()) return;
    if (Retune(TEXT("husk"), Knobs))
    {
        for (int32 I = 0; I < 4; ++I) { Resize(FirstRoot + I, RootFull); Before[I] = Planet->AllDeposits()[FirstRoot + I].Left; }
        Resize(HeartId, HeartFull);
    }
    if (ApproachTestClock >= 0) TestApproach(DeltaSeconds);
    if (TestClock >= 0) Test(DeltaSeconds);
    if (!bInside)
    {
        if (TickGate(TEXT("This basin wants Nectar."))) Enter();
        return;
    }
    if (bApproach) { TickApproach(DeltaSeconds); return; }
    const FVector P = Player->GetActorLocation() - Centre;
    if (FMath::Abs(P.Y) < 170 && (P.Z > LedgeTop ? P.X < -Radius + 230 : State == EMood::Bloomed && P.X < LedgeEdge + 130)) { Leave(); return; }
    Clock += DeltaSeconds;
    TickRoots(DeltaSeconds);
    TickArm(DeltaSeconds);
    Pose(DeltaSeconds);
}

void AGarden::TestApproach(float DeltaSeconds)
{
    const float Was = ApproachTestClock; ApproachTestClock += DeltaSeconds;
    const auto At = [&](float T) { return Was < T && ApproachTestClock >= T; };
    if (At(2)) Enter();
    if (At(4) && bApproach) Planet->DepositsForDungeon()[ScaleBasin].Left = Planet->DepositsForDungeon()[ScaleBasin].Full;
    if (At(6) && bApproach) Send(Player, ApproachCentre + FVector(1300, 0, 95), 0);
    if (At(8))
    {
        const bool bPass = !bApproach && Planet->Progress.Gates.Contains(TEXT("garden_approach"));
        UE_LOG(LogGarden, Display, TEXT("APPROACH TEST garden %s"), bPass ? TEXT("PASS") : TEXT("FAIL"));
        ApproachTestClock = -1; FPlatformMisc::RequestExit(!bPass);
    }
}

void AGarden::TickApproach(float DeltaSeconds)
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    FDeposit& Pan = All[ScaleBasin];
    FDeposit& Spring = All[ScaleSpring];
    Spring.Left = FMath::Min(Spring.Full, Spring.Left + 150 * DeltaSeconds);
    const bool bWeighted = Pan.Left >= Pan.Full - 0.5f;
    if (ApproachOpen <= 0 && !bWeighted) Pan.Left = FMath::Max(0.f, Pan.Left - 2 * DeltaSeconds);
    Fill(ApproachSilver, ApproachCentre + FVector(-100, 0, 0), Pan.Left / Pan.Full);
    ApproachBeam->SetWorldRotation(FRotator(-18 * Pan.Left / Pan.Full, 0, 0));
    if (ApproachOpen <= 0 && bWeighted)
    {
        ApproachOpen = 25;
        ApproachGate->SetCollisionEnabled(ECollisionEnabled::NoCollision); ApproachVeil->SetVisibility(false);
        Announce(TEXT("The Mercuria weighs the pan down. The way rises; find the latch beyond it."));
    }
    if (ApproachOpen > 0 && (ApproachOpen -= DeltaSeconds) <= 0)
    {
        Pan.Left = 0; ApproachGate->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); ApproachVeil->SetVisibility(true);
    }
    const FVector P = Player->GetActorLocation() - ApproachCentre;
    const FVector C = Carl ? Carl->GetActorLocation() - ApproachCentre : FVector(-10000, 0, 0);
    if (P.Z < -350 || P.X < -1800) { Leave(); return; }
    if (ApproachOpen > 0 && (P.X > 550 || (Carl && Approach::In(Carl->GetActorLocation(), ApproachCentre) && C.X > 550))) bApproachPassed = true;
    if ((P.X > 1250 || (Carl && Approach::In(Carl->GetActorLocation(), ApproachCentre) && C.X > 1250)) && bApproachPassed)
    {
        Planet->Progress.Gates.Add(TEXT("garden_approach")); bApproach = false; FirstId = FirstRoot; EndId = Gold + 1;
        Send(Player, LedgeSpot(0), 0);
        if (Carl) { Send(Carl, LedgeSpot(-220), 0); Carl->Interrupt(TEXT("We weighed the Scales and found the latch. The Husk sleeps below the ledge.")); }
        Announce(TEXT("It has thirsted so long that it strikes at every hand."));
    }
}

void AGarden::TickRoots(float DeltaSeconds)
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    const double Now = GetWorld()->GetTimeSeconds();
    for (const int32 Id : {Silver, Gold}) All[Id].Left = FMath::Min(SpringFull, All[Id].Left + SpringRate * DeltaSeconds);
    if (State == EMood::Bloomed) return;

    // It washes one pinned root now and then, always the fullest.
    if (State == EMood::Awake && SprayRoot == INDEX_NONE && (UntilSpray -= DeltaSeconds) <= 0)
    {
        float Most = 0;
        for (int32 I = 0; I < 4; ++I) if (bPinned[I] && All[FirstRoot + I].Left > Most) { Most = All[FirstRoot + I].Left; SprayRoot = I; }
        UntilSpray = SprayEvery;
        if (SprayRoot != INDEX_NONE) { SprayLeft = SpraySeconds; Announce(FString::Printf(TEXT("The Husk sprays water on the %s!"), RootNames[SprayRoot])); }
    }
    if (SprayRoot != INDEX_NONE)
    {
        All[FirstRoot + SprayRoot].Left -= SprayAmount / SpraySeconds * DeltaSeconds;
        if ((SprayLeft -= DeltaSeconds) <= 0 || State != EMood::Awake) SprayRoot = INDEX_NONE;
    }

    for (int32 I = 0; I < 4; ++I)
    {
        FDeposit& D = All[FirstRoot + I];
        if (D.Left > Before[I]) PouredAt[I] = Now;
        if (!bPinned[I] && D.Left >= RootFull)
        {
            bPinned[I] = true;
            if (State == EMood::Asleep) { State = EMood::Awake; Clock = 0; Announce(TEXT("One root is pinned. The Husk wakes!")); }
            else Announce(FString::Printf(TEXT("The %s is pinned. %d of 4."), RootNames[I], Pinned()));
        }
        // It dries unless someone is pouring, but not while the bud is open.
        if (State != EMood::Open && Now - PouredAt[I] > 1) D.Left -= RootLeak * DeltaSeconds;
        D.Left = FMath::Max(0.f, D.Left);
        if (bPinned[I] && D.Left <= 0) { bPinned[I] = false; Announce(FString::Printf(TEXT("The %s tears free!"), RootNames[I])); }
        Before[I] = D.Left;
        D.bLocked = State == EMood::Open;
    }

    if (State == EMood::Awake && Pinned() == 4)
    {
        State = EMood::Open; Clock = 0; ArmLeft = Warning = 0; SprayRoot = INDEX_NONE;
        Announce(All[HeartId].Left > 0 ? TEXT("All four roots are pinned. Its heart opens again!") : TEXT("All four roots are pinned. Its heart opens: pour Nectar!"));
    }
    All[HeartId].bLocked = State != EMood::Open;
    if (State == EMood::Open && All[HeartId].Left >= HeartFull)
    {
        State = EMood::Bloomed; Clock = 0;
        for (int32 I = 0; I < 4; ++I) All[FirstRoot + I].bLocked = true;
        All[HeartId].bLocked = true;
        Planet->Progress.Beaten.Add(TEXT("husk"));
        const bool bFirst = !Planet->CanSet();
        Planet->Progress.Skills.Add(TEXT("set"));
        Announce(bFirst ? TEXT("It blooms, and gives you Set: what you dug up, you can put down.") : TEXT("It drinks its fill, and it blooms."));
        if (Carl) Carl->Interrupt(TEXT("The Husk's heart is full. It bloomed, and the whole garden came back to life. A green door opened below the ledge."));
    }
    else if (State == EMood::Open && Clock > OpenSeconds)
    {
        State = EMood::Awake; Clock = 0; UntilSweep = 3; UntilSpray = SprayEvery;
        for (int32 I = 0; I < 4; ++I) { bPinned[I] = false; All[FirstRoot + I].Left = Before[I] = 0; }
        Announce(TEXT("Its heart closes and the roots tear free. What it drank, it keeps."));
    }
}

void AGarden::TickArm(float DeltaSeconds)
{
    const bool bAnyone = OnFloor(Player->GetActorLocation()) || (Carl && OnFloor(Carl->GetActorLocation()));
    if (State != EMood::Awake) { ArmLeft = Warning = 0; return; }
    if (Warning > 0)
    {
        if ((Warning -= DeltaSeconds) <= 0) ArmLeft = 360;
        return;
    }
    if (ArmLeft <= 0)
    {
        if (!bAnyone || (UntilSweep -= DeltaSeconds) > 0) return;
        // It rises beside the Husk as the player sees it, never hidden behind it, and comes the long way round to them.
        const FVector D = Player->GetActorLocation() - Centre;
        ArmWay = -ArmWay; ArmAngle = D.Rotation().Yaw - 125 * ArmWay; Warning = WarnSeconds; UntilSweep = SweepEvery;
        UE_LOG(LogGarden, Display, TEXT("It lifts an arm"));
        if (!bWarned) { bWarned = true; Announce(TEXT("It lifts an arm to sweep the floor. Jump it!")); }
        return;
    }
    // Every pinned root slows it.
    const float Step = SweepSpeed * (1 - 0.12f * Pinned()) * DeltaSeconds;
    for (ACharacter* Who : {Player.Get(), Cast<ACharacter>(Carl.Get())})
    {
        if (!Who || !OnFloor(Who->GetActorLocation())) continue;
        const FVector D = Who->GetActorLocation() - Centre;
        const float Ahead = FRotator::NormalizeAxis(D.Rotation().Yaw - ArmAngle) * ArmWay, Out = D.Size2D();
        // Carl's thinking is far too slow for this, so his body jumps by itself.
        if (Who == Carl && Ahead > 0 && Ahead < 28 && Who->GetCharacterMovement()->IsMovingOnGround()) Who->LaunchCharacter(FVector(0, 0, 620), false, true);
        const float Feet = D.Z - Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        if (Out > ArmLong || Feet > ArmHigh || Ahead > 0 || Ahead < -Step - 3) continue;
        const bool bCarl = Who == Carl;
        Send(Who, LedgeSpot(bCarl ? -220 : 0), 0);
        TestHits += !bCarl;
        Announce(bCarl ? TEXT("The arm threw Carl back to the ledge.") : TEXT("The arm threw your friend back to the ledge."));
    }
    ArmAngle += Step * ArmWay; ArmLeft -= Step;
}

void AGarden::Pose(float DeltaSeconds)
{
    const TArray<FDeposit>& All = Planet->AllDeposits();
    const float Time = GetWorld()->GetTimeSeconds();
    const bool bBloomed = State == EMood::Bloomed;
    for (int32 I = 0; I < 4; ++I)
    {
        const float Full = All[FirstRoot + I].Left / RootFull;
        RootWater[I]->SetVisibility(Full > 0 && !bBloomed);
        RootWater[I]->SetWorldLocation(RootAt(I) + FVector(0, 0, 5 + 24 * Full));
        RootLamps[I]->SetIntensity(bBloomed ? 0 : bPinned[I] ? 30 : 8 * Full);
    }
    // The bud: shut, open, then in full flower.
    Gape = FMath::FInterpTo(Gape, bBloomed ? 1.f : State == EMood::Open ? 0.6f : 0.f, DeltaSeconds, bBloomed ? 0.9f : 3);
    Bloom = bBloomed ? FMath::Min(1.f, Bloom + DeltaSeconds / 5) : 0;
    const float Fed = All[HeartId].Left / HeartFull, Breath = FMath::Sin(Time * 1.7f) * 2;
    for (int32 I = 0; I < Petals.Num(); ++I)
    {
        const bool bInner = I >= 8;
        const float Yaw = bInner ? (I - 8) * 60.f + 20 : I * 45.f, Pitch = FMath::Lerp(bInner ? 86.f : 80.f, bInner ? 38.f : 6.f, Gape) + Breath;
        Petals[I]->SetWorldLocationAndRotation(Centre + Round(Yaw, 38, 325), FRotator(Pitch, Yaw, 0));
        Petals[I]->SetWorldScale3D(FVector(0.75f + 0.15f * Fed + (bInner ? 0.45f : 0.9f) * Bloom));
    }
    Heart->SetVisibility(Gape > 0.1f || Fed > 0);
    Heart->SetWorldScale3D(FVector((0.45f + 0.55f * Fed) * (1 + 0.05f * FMath::Sin(Time * 5))));
    HeartLamp->SetIntensity(6 * Fed + 30 * Gape + 90 * Bloom);

    const float Lift = Warning > 0 ? 34 * FMath::Min(1.f, (WarnSeconds - Warning) * 2) + FMath::Sin(Time * 38) * 1.2f : 0;
    ArmLift = FMath::FInterpTo(ArmLift, Lift, DeltaSeconds, 9);
    Arm->SetVisibility(Warning > 0 || ArmLeft > 0);
    Arm->SetWorldLocationAndRotation(Centre, FRotator(ArmLift, ArmAngle, 0));

    Spray->SetVisibility(SprayRoot != INDEX_NONE);
    if (SprayRoot != INDEX_NONE)
    {
        const FVector From = Centre + FVector(0, 0, 560), Way = RootAt(SprayRoot) - From;
        Spray->SetWorldLocationAndRotation(From, Way.Rotation());
        Spray->SetWorldScale3D(FVector(Way.Size(), 9, 9));
    }
    // Life spreads outward from the flower.
    DeadTrees->SetVisibility(Bloom < 0.55f);
    LiveTrees->SetVisibility(Bloom >= 0.55f);
    LiveTrees->SetWorldScale3D(FVector(1, 1, FMath::SmoothStep(0.45f, 1.f, Bloom)));
    for (int32 I = 0; I < 3; ++I)
    {
        const float Up = FMath::SmoothStep(I * 0.22f, I * 0.22f + 0.45f, Bloom);
        Flowers[I]->SetVisibility(Up > 0.01f);
        Flowers[I]->SetWorldScale3D(FVector(1, 1, FMath::Max(0.01f, Up)));
    }
    for (UPointLightComponent* L : SkyLamps)
    {
        L->SetLightColor(FMath::Lerp(FLinearColor(1, 0.72f, 0.45f), FLinearColor(1, 0.93f, 0.82f), Bloom));
        L->SetIntensity(65 + 150 * Bloom);
    }
    Exit->SetVisibility(Bloom >= 1); ExitLamp->SetVisibility(Bloom >= 1);
}

TSharedRef<FJsonObject> AGarden::Describe() const
{
    const TArray<FDeposit>& All = Planet->AllDeposits();
    const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
    if (bApproach)
    {
        O->SetStringField(TEXT("place"), TEXT("the Scales, before the Dry Garden"));
        O->SetStringField(TEXT("task"), TEXT("Pour Mercuria into the Scales pan (id 45); the silver spring (id 46) refills. Either friend can pour while the other walks north to the far latch. The latch reunites you. Return south to leave."));
        O->SetNumberField(TEXT("pan_percent"), FMath::RoundToInt32(100 * All[ScaleBasin].Left / All[ScaleBasin].Full));
        O->SetStringField(TEXT("gate"), ApproachOpen > 0 ? TEXT("open") : TEXT("closed"));
        O->SetStringField(TEXT("event"), Event); O->SetNumberField(TEXT("event_id"), EventId);
        return O;
    }
    O->SetStringField(TEXT("place"), TEXT("the Dry Garden"));
    O->SetStringField(TEXT("inscription"), TEXT("It has thirsted so long that it strikes at every hand."));
    O->SetStringField(TEXT("husk"), State == EMood::Asleep ? TEXT("asleep until its first root is pinned") : State == EMood::Awake ? TEXT("awake, its heart shut")
        : State == EMood::Open ? *FString::Printf(TEXT("held still with its heart open for %d s"), FMath::CeilToInt32(FMath::Max(0.f, OpenSeconds - Clock))) : TEXT("in full bloom, at peace"));
    const TSharedRef<FJsonObject> Roots = MakeShared<FJsonObject>();
    for (int32 I = 0; I < 4; ++I)
        Roots->SetStringField(FString::Printf(TEXT("%s (id %d)"), RootNames[I], FirstRoot + I), bPinned[I] ? FString::Printf(TEXT("pinned, dries in %d s"), FMath::RoundToInt32(All[FirstRoot + I].Left / RootLeak)) : FString::Printf(TEXT("free, basin %d%% full"), FMath::RoundToInt32(100 * All[FirstRoot + I].Left / RootFull)));
    if (State != EMood::Bloomed) O->SetObjectField(TEXT("roots"), Roots);
    O->SetNumberField(TEXT("heart_percent_full"), FMath::FloorToInt32(100 * All[HeartId].Left / HeartFull));
    O->SetStringField(TEXT("you_are"), Carl && OnFloor(Carl->GetActorLocation()) ? TEXT("on the garden floor") : TEXT("on the safe ledge"));
    O->SetStringField(TEXT("friend_is"), OnFloor(Player->GetActorLocation()) ? TEXT("on the garden floor") : TEXT("on the safe ledge"));
    O->SetStringField(TEXT("way_out"), State == EMood::Bloomed ? TEXT("the green door at the foot of the ledge. Your friend walks through it and you come along") : TEXT("the door at the back of the ledge, which is too high to climb from the floor"));
    O->SetStringField(TEXT("event"), Event);
    O->SetNumberField(TEXT("event_id"), EventId);
    return O;
}

/** -GardenTest plays the player's part with Carl: opens the gate, stocks up, fights and leaves. -GardenSolo keeps Carl on the ledge. -GardenBloom wins at once, to see the garden wake. All log the outcome and quit. */
void AGarden::Test(float DeltaSeconds)
{
    AWanderer* Walker = Cast<AWanderer>(Player);
    APlayerController* PC = Walker ? Cast<APlayerController>(Walker->GetController()) : nullptr;
    if (!PC) return;
    const float Was = TestClock;
    TestClock += DeltaSeconds;
    static float Entered = -1, Woke = -1;
    static bool bWon = false;
    if (Was < 5 && TestClock >= 5)
    {
        const FVector2D G = GatePlace() - GatePlace().GetSafeNormal() * 600;
        Player->TeleportTo(FVector(G, Planet->HeightAt(G.X, G.Y) + 120), FRotator::ZeroRotator, false, true);
        Planet->Progress.Pack.FindOrAdd(TEXT("Nectar")) = 200;
        Planet->Progress.Pack.FindOrAdd(TEXT("Water")) = 200;
    }
    if (TestClock < 6) return;
    if (Woke < 0 && State == EMood::Awake) Woke = TestClock;
    if (State == EMood::Bloomed && !bWon) { bWon = true; UE_LOG(LogGarden, Display, TEXT("TEST BLOOMED %.0f s after waking, thrown back %d times"), TestClock - Woke, TestHits); }
    if ((bWon && !bInside) || TestClock > 170)
    {
        UE_LOG(LogGarden, Display, TEXT("TEST %s, heart %.0f of %.0f, water untouched %.0f"), bWon && !bInside ? TEXT("WON AND WALKED OUT") : TEXT("NOT WON"), Planet->AllDeposits()[HeartId].Left, HeartFull, Planet->Progress.Pack.FindRef(TEXT("Water")));
        FPlatformMisc::RequestExit(false);
        TestClock = -1;
        return;
    }
    Walker->bAutoMine = false;
    const FVector Here = Player->GetActorLocation();
    const auto Go = [&](const FVector& There) { const FVector To = bInside ? Around(Here, There) : There; PC->SetControlRotation((To - Here).GetSafeNormal2D().Rotation()); Player->AddMovementInput((To - Here).GetSafeNormal2D()); };
    const auto Use = [&](int32 Id)
    {
        const FDeposit& D = Planet->AllDeposits()[Id];
        const FVector Aim = D.Place.GetLocation() + FVector(0, 0, 70 * D.Place.GetScale3D().X), Eye = Here + FVector(0, 0, 72);
        if (FVector::Dist(Aim, Eye) > 700) Go(Aim);
        PC->SetControlRotation((Aim - Eye).Rotation());
        Walker->bAutoMine = true;
    };
    if (!bInside) { if (IsOpen()) Go(FVector(GatePlace(), Here.Z)); else Use(APlanetWorld::GardenBasin); return; }
    if (Entered < 0) Entered = TestClock;
    if (Was < Entered + 3 && TestClock >= Entered + 3 && Carl) Carl->Tell(bTestSolo ? TEXT("Carl, stay up here on the ledge and wait. I am doing this alone.") : TEXT("Carl, come down with me and pour Mercuria on the roots. When its heart opens, we both pour Nectar."));
    if (TestClock < Entered + 8) { PC->SetControlRotation(FRotator(-8, 0, 0)); return; }
    if (bTestBloom && State != EMood::Bloomed) { Planet->DepositsForDungeon()[HeartId].Left = HeartFull; State = EMood::Open; }
    if (State == EMood::Bloomed)
    {
        const FVector Out = Centre + FVector(LedgeEdge, 0, 200);
        if (Clock < 9) PC->SetControlRotation((Centre + FVector(0, 0, 350) - Here).Rotation());
        else if (!OnFloor(Here)) Go(Centre + FVector(0, 200, 100));
        else if (FMath::Abs(Here.Y - Centre.Y) > 120 && Here.X < Centre.X - 1200) Go(FVector(Here.X, Centre.Y, Here.Z));
        else Go(Out);
        return;
    }
    if (!OnFloor(Here)) { Go(Centre + FVector(0, 0, 100)); return; }
    // Jumps the arm as a person would.
    // Alone, takes the first sweep standing, to see it land.
    if (bTestSolo && !TestHits && State == EMood::Awake) { PC->SetControlRotation((Centre + FVector(0, 0, 200) - Here).Rotation()); return; }
    if (bTestSolo && !TestHits) {}
    else if (const float Ahead = FRotator::NormalizeAxis((Here - Centre).Rotation().Yaw - ArmAngle) * ArmWay; ArmLeft > 0 && Ahead > 0 && Ahead < 28 && Player->GetCharacterMovement()->IsMovingOnGround()) Player->LaunchCharacter(FVector(0, 0, 620), false, true);
    const TCHAR* Need = State == EMood::Open ? TEXT("Nectar") : TEXT("Mercuria");
    static bool bFilling = false;
    const float Has = Planet->Progress.Pack.FindRef(Need);
    // Fills up on both before waking it.
    if (State == EMood::Asleep && Has >= 300 && Planet->Progress.Pack.FindRef(TEXT("Nectar")) < 300) { Use(Gold); return; }
    if (Has < 1 || (State == EMood::Asleep && Has < 300)) bFilling = true; else if (Has >= 300) bFilling = false;
    if (bFilling) { Use(State == EMood::Open ? Gold : Silver); return; }
    if (State == EMood::Open) { Use(HeartId); return; }
    float Best = MAX_flt; int32 Root = FirstRoot;
    for (int32 I = 0; I < 4; ++I) if (const float D = FVector::Dist2D(Here, RootAt(I)); !bPinned[I] && D < Best) { Best = D; Root = FirstRoot + I; }
    Use(Root);
}
