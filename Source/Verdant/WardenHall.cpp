#include "WardenHall.h"
#include "Approach.h"
#include "Camera/PlayerCameraManager.h"
#include "Cistern.h"
#include "Companion.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PlanetWorld.h"
#include "PlantShapes.h"
#include "Wanderer.h"
#include "HallShapes.h"

DEFINE_LOG_CATEGORY_STATIC(LogWarden, Log, All);
using namespace HallShapes;

namespace
{
    // The room, in centimetres around its floor's centre. High up, it is clear of the ground and its thick low fog.
    const FVector Centre(0, 0, 80000);
    const FVector ApproachCentre(0, -8500, 80000);
    constexpr float Radius = 3000, Tall = 1500, LedgeTop = 500, LedgeEdge = -2100, LedgeHalf = 700;
    constexpr int32 Sides = 16;

    // The fight. At 18 a second, one person needs 20 s for a pool. Dry time is under two pools' work, so one person can
    // never dry all three. Once it kneels, the pools wait: every kneel is equally long, however slowly they were drained.
    // World/bosses.json can change these while the game runs.
    float PoolAmount = 360, DrySeconds = 38, PlateAmount = 90, HeartAmount = 450;
    float RefillAfter = 3, RefillRate = 25, KneelSeconds = 20;
    float WalkSeconds = 5, WindSeconds = 4.5f, SlamSeconds = 1.2f, WaveSpeed = 900;
    constexpr float WaveHeight = 60;
    const FKnob Knobs[] = {
        {TEXT("pool_amount"), PoolAmount, 10, 5000}, {TEXT("pool_dry_seconds"), DrySeconds, 1, 600}, {TEXT("pool_refill_after"), RefillAfter, 0, 600}, {TEXT("pool_refill_rate"), RefillRate, 0, 1000},
        {TEXT("armour_amount"), PlateAmount, 1, 5000}, {TEXT("heart_amount"), HeartAmount, 1, 10000}, {TEXT("kneel_seconds"), KneelSeconds, 1, 600},
        {TEXT("walk_seconds"), WalkSeconds, 0.5f, 120}, {TEXT("wind_up_seconds"), WindSeconds, 0.5f, 60}, {TEXT("slam_seconds"), SlamSeconds, 0.2f, 30}, {TEXT("wave_speed"), WaveSpeed, 100, 4000}};

    // Reserved deposits: three pools, four plates, one heart.
    constexpr int32 FirstPlate = 3, HeartId = 7;
    const TCHAR* PoolNames[] = {TEXT("red pool"), TEXT("blue pool"), TEXT("gold pool")};
    const TCHAR* PlateNames[] = {TEXT("front armour"), TEXT("right armour"), TEXT("back armour"), TEXT("left armour")};
    const FLinearColor PoolColors[] = {FLinearColor(1, 0.12f, 0.08f), FLinearColor(0.08f, 0.35f, 1), FLinearColor(1, 0.65f, 0.08f)};

    FVector PoolAt(int32 I) { return Centre + FRotator(0, I * 120.f, 0).Vector() * 2100; }
    FVector LedgeSpot(float Y) { return Centre + FVector(-2380, Y, LedgeTop + 95); }

    FShape Room()
    {
        FShape S;
        for (int32 I = 0; I < Sides; ++I)
        {
            const float A = 360.f * I / Sides, B = 360.f * (I + 1) / Sides, M = (A + B) / 2;
            for (int32 R = 0; R < 5; ++R)
            {
                const float In = Radius * R / 5, Out = Radius * (R + 1) / 5;
                Quad(S, Round(A, In, 0), Round(A, Out, 0), Round(B, Out, 0), Round(B, In, 0), FVector::UpVector, (I + R) % 2 ? Stone : PaleStone * 0.75f);
            }
            Quad(S, Round(A, Radius, 0), Round(B, Radius, 0), Round(B, Radius, Tall), Round(A, Radius, Tall), -Round(M, 1, 0), I % 2 ? Stone : DarkStone);
            S.Tri(Round(A, Radius, Tall), Round(B, Radius, Tall), FVector(0, 0, Tall + 900), FVector::DownVector, DarkStone, 0, 0, 0);
            // A rib on every corner carries the eye up into the dark.
            const FVector Foot = Round(A, Radius - 60, 0);
            Turned(S, Foot, {{0, 150}, {60, 150}, {110, 95}, {Tall - 200, 80}, {Tall, 170}}, 6, PaleStone);
        }
        // The ledge, its kerb and a bench to plan on.
        Slab(S, FVector((LedgeEdge - Radius) / 2, 0, LedgeTop / 2), FVector((LedgeEdge + Radius) / 2, LedgeHalf, LedgeTop / 2), PaleStone);
        Slab(S, FVector(-2600, 420, LedgeTop + 22), FVector(40, 170, 22), Stone);
        for (int32 I = 0; I < 3; ++I) Turned(S, PoolAt(I) - Centre, {{0, 420}, {30, 400}, {34, 350}, {2, 335}}, 24, PaleStone);
        return S;
    }
    FShape WaveRing()
    {
        // One unit across, so scale sets its radius.
        FShape S;
        const FLinearColor Foam(0.5f, 0.85f, 1, 0.6f), Deep(0.06f, 0.3f, 0.5f, 0.35f);
        for (int32 I = 0; I < 72; ++I)
        {
            const float A = I * 5, B = A + 5;
            Quad(S, Round(A, 1, 0), Round(B, 1, 0), Round(B, 0.985f, WaveHeight), Round(A, 0.985f, WaveHeight), Round(A, 1, 0.3f), Foam);
            Quad(S, Round(A, 0.985f, WaveHeight), Round(B, 0.985f, WaveHeight), Round(B, 0.93f, 0), Round(A, 0.93f, 0), Round(A, -1, 0.5f), Deep);
        }
        return S;
    }
    FShape WardenBody()
    {
        FShape S;
        const FLinearColor Eye(1, 0.35f, 0.08f, 1);
        for (const float Side : {-1.f, 1.f})
        {
            Turned(S, FVector(0, Side * 70, 0), {{0, 72}, {40, 70}, {60, 48}, {150, 58}, {175, 30}}, 7, DarkStone);
            Slab(S, FVector(62, Side * 24, 452), FVector(8, 11, 6), Eye);
        }
        Turned(S, FVector::ZeroVector, {{140, 60}, {170, 105}, {260, 125}, {350, 150}, {390, 120}, {405, 50}}, 9, Stone);
        Turned(S, FVector(8, 0, 0), {{395, 45}, {415, 62}, {470, 58}, {505, 30}, {512, 1}}, 7, PaleStone);
        return S;
    }
    FShape WardenArm()
    {
        FShape S;
        Turned(S, FVector::ZeroVector, {{-250, 20}, {-235, 62}, {-180, 70}, {-150, 40}, {-60, 38}, {-20, 62}, {30, 55}, {50, 10}}, 7, Stone);
        return S;
    }
    FShape HeartShape()
    {
        FShape S;
        Turned(S, FVector::ZeroVector, {{-48, 1}, {-30, 34}, {0, 48}, {30, 34}, {48, 1}}, 10, FLinearColor(1, 0.55f, 0.1f, 1));
        return S;
    }
}

AWardenHall::AWardenHall()
{
    FirstId = 0; EndId = APlanetWorld::WardenDeposits;
    Warden = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Warden"));
    Warden->SetupAttachment(RootComponent);
    Warden->InitCapsuleSize(130, 260);
    Warden->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Torso = CreateDefaultSubobject<USceneComponent>(TEXT("Torso"));
    Torso->SetupAttachment(Warden);
}

bool AWardenHall::Contains(const FVector& P) { return (P.Z > Centre.Z - 3000 && FVector::Dist2D(P, Centre) < Radius + 500) || Approach::In(P, ApproachCentre); }
bool AWardenHall::InArena(const FVector& P) { return FVector::Dist2D(P, Centre) < Radius + 500 && P.Z > Centre.Z - 3000 && P.Z < Centre.Z + LedgeTop - 50; }
FVector AWardenHall::ClampInside(const FVector& P)
{
    if (Approach::In(P, ApproachCentre)) return ApproachCentre + FVector(FMath::Clamp(P.X - ApproachCentre.X, -1600.0, 1600.0), FMath::Clamp(P.Y - ApproachCentre.Y, -420.0, 420.0), P.Z - ApproachCentre.Z);
    const FVector D = (P - Centre) * FVector(1, 1, 0);
    return Centre + D.GetClampedToMaxSize(Radius - 350);
}
FVector AWardenHall::Clamp(const FVector& P) const
{
    if (bApproach) return ApproachCentre + FVector(FMath::Clamp(P.X - ApproachCentre.X, -1600.0, 1600.0), FMath::Clamp(P.Y - ApproachCentre.Y, -420.0, 420.0), P.Z - ApproachCentre.Z);
    return ClampInside(P);
}

void AWardenHall::BeginPlay()
{
    Super::BeginPlay();

    Part(Approach::Walkway(Stone), TEXT("M_Ground"), RootComponent)->SetWorldLocation(ApproachCentre);
    Block(ApproachCentre + FVector(0, 0, -70), FVector(Approach::HalfLength, Approach::HalfWidth, 70));
    for (const float Side : {-1.f, 1.f}) Block(ApproachCentre + FVector(0, Side * Approach::HalfWidth, 160), FVector(Approach::HalfLength, 35, 160));
    for (int32 I = 0; I < 2; ++I)
        Part(Approach::Mark(PoolColors[I]), TEXT("M_Glow"), RootComponent)->SetWorldLocation(ApproachCentre + FVector(-480, I ? 290 : -290, 8));
    ApproachVeil = Part(Doorway(FLinearColor(0.15f, 0.5f, 0.9f, 0.7f)), TEXT("M_Glow"), RootComponent);
    ApproachVeil->SetWorldLocation(ApproachCentre + FVector(350, 0, 0));
    ApproachGate = Block(ApproachCentre + FVector(350, 0, 180), FVector(45, Approach::HalfWidth, 180));
    Part(Doorway(FLinearColor(0.75f, 0.85f, 1, 0.8f)), TEXT("M_Glow"), RootComponent)->SetWorldLocation(ApproachCentre + FVector(1700, 0, 0));
    Lamp(ApproachCentre + FVector(-480, 0, 300), FLinearColor(0.4f, 0.7f, 1), 50, 1700);

    Part(Room(), TEXT("M_Ground"), RootComponent)->SetWorldLocation(Centre);
    Block(Centre - FVector(0, 0, 100), FVector(Radius + 300, Radius + 300, 100));
    for (int32 I = 0; I < Sides; ++I)
    {
        const float Yaw = 360.f * (I + 0.5f) / Sides;
        Block(Centre + Round(Yaw, Radius + 60, Tall / 2), FVector(100, 700, Tall), Yaw);
    }
    Block(Centre + FVector((LedgeEdge - Radius) / 2, 0, LedgeTop / 2), FVector((LedgeEdge + Radius) / 2, LedgeHalf, LedgeTop / 2));
    Part(Doorway(FLinearColor(0.75f, 0.85f, 1, 0.8f)), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Centre + FVector(-2890, 0, LedgeTop));
    Lamp(Centre + FVector(-2700, 0, LedgeTop + 250), FLinearColor(0.7f, 0.8f, 1), 12, 1400);

    // The ledge is too high to climb, so victory opens a second way out at its foot.
    Exit = Part(Doorway(FLinearColor(0.3f, 1, 0.55f, 1)), TEXT("M_Glow"), RootComponent);
    Exit->SetWorldLocation(Centre + FVector(LedgeEdge + 25, 0, 0));
    ExitLamp = Lamp(Centre + FVector(LedgeEdge + 300, 0, 250), FLinearColor(0.3f, 1, 0.55f), 60, 2500);

    const FVector2D Gate = GatePlace();
    const FVector GateAt(Gate.X, Gate.Y, Planet->HeightAt(Gate.X, Gate.Y));
    Part(Doorway(FLinearColor(0.2f, 0.6f, 1, 1)), TEXT("M_Glow"), RootComponent)->SetWorldLocationAndRotation(GateAt, FRotator(0, (-GateAt).Rotation().Yaw, 0));
    // This is where a new player starts, and its gate looks like the others. A light stands over it until they have Pour.
    FShape Light;
    Light.Tube({FVector(0, 0, 525), FVector(0, 0, 2500), FVector(0, 0, 6000)}, {38, 30, 4}, 10, FLinearColor(0.2f, 0.6f, 1, 1), 0);
    Beacon = Part(Light, TEXT("M_Glow"), RootComponent);
    Beacon->SetWorldLocation(GateAt);
    Beacon->SetCastShadow(false);

    for (int32 I = 0; I < 3; ++I)
    {
        FLinearColor C = PoolColors[I]; C.A = 0.13f;
        Water.Add(Part(Disc(C), TEXT("M_Glow"), RootComponent));
        PoolLamps.Add(Lamp(PoolAt(I) + FVector(0, 0, 260), PoolColors[I], 60, 2800));
    }
    for (int32 I = 0; I < 3; ++I) Lamp(Centre + Round(60 + I * 120, 1500, 1150), FLinearColor(0.6f, 0.7f, 1), 85, 4500);

    Part(WardenBody(), TEXT("M_Glow"), Torso)->SetRelativeLocation(FVector(0, 0, -260));
    for (const float Side : {-1.f, 1.f})
    {
        Arms.Add(Part(WardenArm(), TEXT("M_Glow"), Torso));
        Arms.Last()->SetRelativeLocation(FVector(0, Side * 185, 95));
    }
    for (int32 I = 0; I < 4; ++I)
    {
        Plates.Add(Part(Plants::Crystal(300 + I, FLinearColor(1, 0.35f, 0.08f)), TEXT("M_Glow"), Torso));
        const FVector Out = FRotator(0, I * 90.f, 0).Vector();
        Plates.Last()->SetRelativeLocationAndRotation(Out * 120 + FVector(0, 0, 40), FRotationMatrix::MakeFromZ(Out).Rotator());
        Plates.Last()->SetRelativeScale3D(FVector(0.62f));
    }
    Heart = Part(HeartShape(), TEXT("M_Glow"), Torso);
    Heart->SetRelativeLocation(FVector(128, 0, 40));
    HeartLamp = Lamp(Centre, FLinearColor(1, 0.45f, 0.1f), 30, 1300);
    Wave = Part(WaveRing(), TEXT("M_Glow"), RootComponent);
    Wave->SetCastShadow(false);
    Wave->SetVisibility(false);
    Reset();

    FString Mode;
    if (FParse::Param(FCommandLine::Get(), TEXT("FightTest"))) TestClock = 0;
    if (FParse::Param(FCommandLine::Get(), TEXT("FightWatch"))) { TestClock = 0; bTestWatch = true; }
    if (FParse::Param(FCommandLine::Get(), TEXT("FightExit"))) { TestClock = 0; bTestExit = true; }
    if (FParse::Param(FCommandLine::Get(), TEXT("FightSolo"))) { TestClock = 0; bTestSolo = true; }
    FString ApproachMode;
    const bool bApproachTest = FParse::Value(FCommandLine::Get(), TEXT("ApproachTest="), ApproachMode);
    if ((bApproachTest && ApproachMode.Equals(TEXT("hall"), ESearchCase::IgnoreCase)) || (!bApproachTest && FParse::Param(FCommandLine::Get(), TEXT("ApproachTest"))))
    {
        FString SavePath;
        if (FParse::Value(FCommandLine::Get(), TEXT("SaveFile="), SavePath) && !SavePath.IsEmpty())
        {
            ApproachTestClock = 0; Planet->Progress.Gates.Remove(TEXT("hall_approach")); Planet->Progress.Skills.Remove(TEXT("pour"));
        }
        else { UE_LOG(LogWarden, Error, TEXT("APPROACH TEST requires -SaveFile=PATH")); FPlatformMisc::RequestExit(true); }
    }
}

void AWardenHall::Reset()
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    const auto Set = [&](int32 Id, const TCHAR* Label, const TCHAR* Kind, float Amount, float Size, bool bLocked)
    {
        FDeposit& D = All[Id];
        D.Kind = Planet->KindNamed(Kind); D.Label = Label; D.Left = D.Full = Amount; D.bLocked = bLocked;
        D.Place = FTransform(FQuat::Identity, FVector::ZeroVector, FVector(Size));
    };
    for (int32 I = 0; I < 3; ++I)
    {
        Set(I, PoolNames[I], TEXT("Water"), PoolAmount, 2.3f, false);
        All[I].Place.SetLocation(PoolAt(I) - FVector(0, 0, 130));
        DryAt[I] = -1; TouchedAt[I] = -100; Before[I] = PoolAmount;
    }
    for (int32 I = 0; I < 4; ++I) Set(FirstPlate + I, PlateNames[I], TEXT("Emberglass"), PlateAmount, 0.85f, true);
    Set(HeartId, TEXT("Warden's heart"), TEXT("Nectar"), HeartAmount, 0.85f, true);
    State = EMood::Walking; Clock = 0; Circuit = 0; Crouch = Raise = 0; WaveRadius = -1; bFriendDown = false;
    Warden->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    Exit->SetVisibility(false); ExitLamp->SetVisibility(false);
}

FString AWardenHall::Mood() const
{
    switch (State)
    {
    case EMood::Winding: return TEXT("raising its fists");
    case EMood::Slamming: return TEXT("striking the floor");
    case EMood::Kneeling: return FString::Printf(TEXT("kneeling, helpless for %d s"), FMath::CeilToInt32(FMath::Max(0.f, KneelSeconds - Clock)));
    case EMood::Fallen: return TEXT("fallen");
    default: return TEXT("walking its round");
    }
}

void AWardenHall::SetMood(EMood Next)
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    const bool bWoke = State == EMood::Kneeling && Next == EMood::Walking;
    State = Next; Clock = 0;
    if (bWoke)
    {
        // The water surges back, and armour that was only chipped heals.
        for (int32 I = 0; I < 3; ++I) { All[I].Left = Before[I] = PoolAmount; DryAt[I] = -1; }
        for (int32 I = 0; I < 4; ++I) if (All[FirstPlate + I].Left > 0) All[FirstPlate + I].Left = PlateAmount;
    }
}

void AWardenHall::Enter()
{
    Reset();
    bInside = true;
    Planet->SetIndoors(true);
    bApproach = !Planet->CanPour() && !Planet->Progress.Gates.Contains(TEXT("hall_approach")) && TestClock < 0;
    EndId = bApproach ? 0 : APlanetWorld::WardenDeposits;
    StoneHold[0] = StoneHold[1] = ApproachOpen = 0; bApproachPassed = false;
    ApproachGate->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); ApproachVeil->SetVisibility(true);
    Send(Player, bApproach ? ApproachCentre + FVector(-1450, 120, 95) : LedgeSpot(0), 0);
    if (Carl) { Send(Carl, bApproach ? ApproachCentre + FVector(-1450, -120, 95) : LedgeSpot(-220), 0); Carl->Interrupt(bApproach ? TEXT("Two floor stones open the way. I can stand on either stone when you ask; then we can cross together.") : TEXT("You and your friend entered the Warden's hall and stand on the safe ledge.")); }
    Announce(bApproach ? TEXT("Two stones. Two friends. The way waits for both.") : TEXT("While its waters run, the Warden cannot break."));
}

void AWardenHall::Leave()
{
    bInside = false;
    bApproach = false;
    bNearGate = true;
    EndId = APlanetWorld::WardenDeposits;
    Planet->SetIndoors(false);
    const FVector2D G = GatePlace() - GatePlace().GetSafeNormal() * 500;
    const FVector2D Look = State == EMood::Fallen ? ACistern::GatePlace() - G : -G;
    const float Yaw = FVector(Look, 0).Rotation().Yaw;
    Send(Player, FVector(G, Planet->HeightAt(G.X, G.Y) + 120), Yaw);
    if (Carl) { Send(Carl, FVector(G.X + 150, G.Y - 200, Planet->HeightAt(G.X + 150, G.Y - 200) + 120), Yaw); Carl->Interrupt(TEXT("You and your friend are back outside.")); }
    WaveRadius = -1; Wave->SetVisibility(false);
}

void AWardenHall::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!FindPeople()) return;
    if (Retune(TEXT("warden"), Knobs))
    {
        for (int32 I = 0; I < 3; ++I) { Resize(I, PoolAmount); Before[I] = Planet->AllDeposits()[I].Left; }
        for (int32 I = 0; I < 4; ++I) Resize(FirstPlate + I, PlateAmount);
        Resize(HeartId, HeartAmount);
    }
    if (ApproachTestClock >= 0) TestApproach(DeltaSeconds);
    if (TestClock >= 0) TestFight(DeltaSeconds);
    const FVector P = Player->GetActorLocation();
    if (!bInside)
    {
        const FVector2D G = GatePlace();
        const float Away = FVector2D::Distance(FVector2D(P), G);
        Beacon->SetVisibility(!Planet->CanPour());
        if (Away < 170 && P.Z < Centre.Z - 5000) { Enter(); return; }
        // Said once each time the player walks up, as at the sealed gates.
        if (!bNearGate && Away < 800 && !Planet->CanPour() && !At(GetWorld(), P)) Announce(TEXT("The Drowned Hall. Walk into the light."));
        bNearGate = Away < (bNearGate ? 1000 : 800);
        return;
    }
    if (bApproach) { TickApproach(DeltaSeconds); return; }
    if (P.Z > Centre.Z + LedgeTop && P.X < Centre.X - 2770 && FMath::Abs(P.Y - Centre.Y) < 170) { Leave(); return; }
    if (State == EMood::Fallen && InArena(P) && P.X < Centre.X + LedgeEdge + 130 && FMath::Abs(P.Y - Centre.Y) < 170) { Leave(); return; }
    if (!bFriendDown && InArena(P)) { bFriendDown = true; if (State != EMood::Fallen) Announce(TEXT("Your friend dropped into the arena. The fight is on.")); }
    TickPools(DeltaSeconds);
    TickWarden(DeltaSeconds);
    TickWave(DeltaSeconds);
    Pose(DeltaSeconds);
}

FVector AWardenHall::ApproachStone(bool bNorth) const
{
    return ApproachCentre + FVector(-480, bNorth ? 290 : -290, 0);
}

void AWardenHall::TickApproach(float DeltaSeconds)
{
    const FVector P = Player->GetActorLocation() - ApproachCentre;
    if (P.Z < -350 || P.X < -1800) { Leave(); return; }
    for (int32 I = 0; I < 2; ++I)
    {
        const FVector Plate = ApproachStone(I == 1);
        const bool bOn = Approach::On(Player->GetActorLocation(), Plate, 260) || (Carl && Approach::On(Carl->GetActorLocation(), Plate, 260));
        StoneHold[I] = bOn ? 9.f : FMath::Max(0.f, StoneHold[I] - DeltaSeconds);
    }
    if (ApproachOpen <= 0 && StoneHold[0] > 0 && StoneHold[1] > 0)
    {
        ApproachOpen = 24;
        ApproachGate->SetCollisionEnabled(ECollisionEnabled::NoCollision); ApproachVeil->SetVisibility(false);
        Announce(TEXT("Both stones answered. The passage is open; come through."));
    }
    if (ApproachOpen > 0 && (ApproachOpen -= DeltaSeconds) <= 0)
    {
        ApproachGate->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); ApproachVeil->SetVisibility(true);
    }
    if (ApproachOpen > 0 && P.X > 550) bApproachPassed = true;
    if (P.X > 1500 && bApproachPassed)
    {
        Planet->Progress.Gates.Add(TEXT("hall_approach")); bApproach = false; EndId = APlanetWorld::WardenDeposits;
        Send(Player, LedgeSpot(0), 0);
        if (Carl) { Send(Carl, LedgeSpot(-220), 0); Carl->Interrupt(TEXT("We crossed the Two Stones together. The Warden waits below the ledge.")); }
        Announce(TEXT("While its waters run, the Warden cannot break."));
    }
}

void AWardenHall::TestApproach(float DeltaSeconds)
{
    const float Was = ApproachTestClock; ApproachTestClock += DeltaSeconds;
    const auto At = [&](float T) { return Was < T && ApproachTestClock >= T; };
    if (At(2)) Enter();
    if (At(4) && bApproach)
    {
        Send(Player, ApproachCentre + FVector(-480, 290, 95), 0);
        if (Carl) Send(Carl, ApproachCentre + FVector(-480, -290, 95), 0);
    }
    if (At(5) && bApproach && !Carl) Send(Player, ApproachCentre + FVector(-480, -290, 95), 0);
    if (At(6) && bApproach) Send(Player, ApproachCentre + FVector(650, 0, 95), 0);
    if (At(7) && bApproach) Send(Player, ApproachCentre + FVector(1550, 0, 95), 0);
    if (At(9))
    {
        const bool bPass = !bApproach && Planet->Progress.Gates.Contains(TEXT("hall_approach"));
        UE_LOG(LogWarden, Display, TEXT("APPROACH TEST hall %s"), bPass ? TEXT("PASS") : TEXT("FAIL"));
        ApproachTestClock = -1; FPlatformMisc::RequestExit(!bPass);
    }
}

void AWardenHall::TickPools(float DeltaSeconds)
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    const double Now = GetWorld()->GetTimeSeconds();
    int32 Dry = 0;
    for (int32 I = 0; I < 3; ++I)
    {
        FDeposit& D = All[I];
        if (D.Left < Before[I]) TouchedAt[I] = Now;
        if (State != EMood::Fallen && State != EMood::Kneeling)
        {
            if (D.Left <= 0 && DryAt[I] < 0) { DryAt[I] = Now; if (Dry < 3) UE_LOG(LogWarden, Display, TEXT("The %s is dry"), PoolNames[I]); }
            if (DryAt[I] >= 0 && Now - DryAt[I] > DrySeconds)
            {
                DryAt[I] = -1; D.Left = PoolAmount * 0.3f; TouchedAt[I] = -100;
                Announce(FString::Printf(TEXT("The %s is filling again."), PoolNames[I]));
            }
            // Left alone, a half-drained pool fills back up, so it can't be saved for later.
            if (D.Left > 0 && Now - TouchedAt[I] > RefillAfter) D.Left = FMath::Min(PoolAmount, D.Left + RefillRate * DeltaSeconds);
        }
        Before[I] = D.Left;
        Dry += D.Left <= 0;
        const float Full = D.Left / PoolAmount;
        Water[I]->SetWorldLocation(PoolAt(I) + FVector(0, 0, 3 + 25 * Full));
        Water[I]->SetVisibility(Full > 0);
        PoolLamps[I]->SetIntensity(18 + 42 * Full);
    }
    if (Dry == 3 && State != EMood::Kneeling && State != EMood::Fallen)
    {
        SetMood(EMood::Kneeling);
        Announce(All[HeartId].Left < HeartAmount ? TEXT("All three pools are dry. The Warden kneels again!") : TEXT("All three pools are dry. The Warden kneels, and its armour can be mined!"));
    }
    else if (State == EMood::Kneeling && Clock > KneelSeconds)
    {
        SetMood(EMood::Walking);
        Announce(TEXT("The water surges back. The Warden rises!"));
    }
}

void AWardenHall::TickWarden(float DeltaSeconds)
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    Clock += DeltaSeconds;
    int32 PlatesLeft = 0;
    for (int32 I = 0; I < 4; ++I) PlatesLeft += All[FirstPlate + I].Left > 0;
    const bool bOpen = State == EMood::Kneeling;
    for (int32 I = 0; I < 4; ++I) All[FirstPlate + I].bLocked = !bOpen;
    if (bOpen && !PlatesLeft && All[HeartId].bLocked) Announce(TEXT("The armour is gone. Drain its heart!"));
    All[HeartId].bLocked = !bOpen || PlatesLeft;

    if (State != EMood::Fallen && All[HeartId].Left <= 0)
    {
        SetMood(EMood::Fallen);
        for (int32 I = 0; I < 3; ++I) All[I].Left = 0;
        WaveRadius = -1; Wave->SetVisibility(false);
        Exit->SetVisibility(true); ExitLamp->SetVisibility(true);
        const bool bFirst = !Planet->CanPour();
        Planet->Progress.Skills.Add(TEXT("pour"));
        Planet->Progress.Beaten.Add(TEXT("warden"));
        Announce(bFirst ? TEXT("The Warden's heart gives you Pour. You can put back what you took.") : TEXT("The Warden has fallen. A green door opens below the ledge."));
    }

    // It only fights people on the floor.
    const bool bPlayer = InArena(Player->GetActorLocation()), bCarl = Carl && InArena(Carl->GetActorLocation());
    FVector Here = Warden->GetComponentLocation();
    float Yaw = Warden->GetComponentRotation().Yaw;
    if (State == EMood::Walking)
    {
        Circuit += DeltaSeconds * 7;
        Here = Centre + Round(Circuit, 850, 260);
        Yaw = FMath::FixedTurn(Yaw, Circuit + 90, 90 * DeltaSeconds);
        if (Clock > WalkSeconds && (bPlayer || bCarl)) { SetMood(EMood::Winding); UE_LOG(LogWarden, Display, TEXT("It raises its fists")); }
    }
    else if (State == EMood::Winding)
    {
        const bool bAtPlayer = bPlayer && (!bCarl || FVector::Dist2D(Here, Player->GetActorLocation()) < FVector::Dist2D(Here, Carl->GetActorLocation()));
        const AActor* Prey = bAtPlayer || !Carl ? Cast<AActor>(Player) : Cast<AActor>(Carl);
        Yaw = FMath::FixedTurn(Yaw, (Prey->GetActorLocation() - Here).Rotation().Yaw, 80 * DeltaSeconds);
        if (Clock > WindSeconds) { SetMood(EMood::Slamming); WaveFrom = FVector(Here.X, Here.Y, Centre.Z); WaveRadius = 160; }
    }
    else if (State == EMood::Slamming && Clock > SlamSeconds) SetMood(EMood::Walking);
    Warden->SetWorldLocationAndRotation(Here, FRotator(0, Yaw, 0));
}

void AWardenHall::TickWave(float DeltaSeconds)
{
    Wave->SetVisibility(WaveRadius > 0);
    if (WaveRadius <= 0) return;
    WaveRadius += WaveSpeed * DeltaSeconds;
    if (WaveRadius > Radius * 1.4f) { WaveRadius = -1; return; }
    Wave->SetWorldLocation(WaveFrom + FVector(0, 0, 2));
    Wave->SetWorldScale3D(FVector(WaveRadius, WaveRadius, 1));
    for (ACharacter* Who : {Player.Get(), Cast<ACharacter>(Carl.Get())})
    {
        if (!Who || !InArena(Who->GetActorLocation())) continue;
        const float Ahead = FVector::Dist2D(Who->GetActorLocation(), WaveFrom) - WaveRadius;
        // Carl's thinking is far too slow for this, so his body jumps by itself.
        if (Who == Carl && Ahead > 0 && Ahead < 300 && Who->GetCharacterMovement()->IsMovingOnGround()) Who->LaunchCharacter(FVector(0, 0, 620), false, true);
        const float Feet = Who->GetActorLocation().Z - Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Centre.Z;
        if (Ahead > 0 || Ahead < -WaveSpeed * DeltaSeconds - 60 || Feet > WaveHeight) continue;
        const bool bCarl = Who == Carl;
        Send(Who, LedgeSpot(bCarl ? -220 : 0), 0);
        if (bCarl && !Carl->IsMining()) Carl->Interrupt(TEXT("The wave washed you back to the ledge."));
        Announce(bCarl ? TEXT("The wave washed Carl back to the ledge.") : TEXT("The wave washed your friend back to the ledge."));
    }
}

void AWardenHall::Pose(float DeltaSeconds)
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    const float Time = GetWorld()->GetTimeSeconds();
    Crouch = FMath::FInterpTo(Crouch, State == EMood::Fallen ? 2.6f : State == EMood::Kneeling ? 1 : 0, DeltaSeconds, State == EMood::Fallen ? 1.2f : 4);
    const float Lift = State == EMood::Winding ? FMath::Min(1.f, Clock / 1.2f) * 165 + FMath::Sin(Time * 40) * 3 : State == EMood::Slamming ? 60 : FMath::Sin(Time * 2) * 9;
    Raise = FMath::FInterpTo(Raise, Lift, DeltaSeconds, State == EMood::Slamming ? 22 : 5);
    Torso->SetRelativeLocationAndRotation(FVector(0, 0, -115 * Crouch + (State == EMood::Walking ? FMath::Abs(FMath::Sin(Time * 2)) * 7 : 0)), FRotator(-9 * Crouch, 0, 0));
    for (int32 I = 0; I < 2; ++I) Arms[I]->SetRelativeRotation(FRotator(State == EMood::Walking ? Raise * (I ? 1 : -1) : Raise, 0, 0));
    if (State == EMood::Fallen && Crouch > 1.5f) Warden->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    for (int32 I = 0; I < 4; ++I)
    {
        const FDeposit& D = All[FirstPlate + I];
        Plates[I]->SetVisibility(D.Left > 0);
        Plates[I]->SetRelativeScale3D(FVector(0.62f * (0.4f + 0.6f * D.Left / PlateAmount)));
        All[FirstPlate + I].Place.SetLocation(Plates[I]->GetComponentLocation() - FVector(0, 0, 60));
    }
    All[HeartId].Place.SetLocation(Heart->GetComponentLocation() - FVector(0, 0, 60));
    const float Life = All[HeartId].Left / HeartAmount;
    Heart->SetVisibility(Life > 0);
    Heart->SetRelativeScale3D(FVector((0.5f + 0.5f * Life) * (1 + 0.06f * FMath::Sin(Time * 6))));
    HeartLamp->SetWorldLocation(Heart->GetComponentLocation() + Warden->GetForwardVector() * 90);
    HeartLamp->SetIntensity((State == EMood::Winding ? 45 : 9) * Life);
}

float AWardenHall::Tension() const { return IsBeaten() || !Player || !InArena(Player->GetActorLocation()) ? 0 : State == EMood::Kneeling ? 1 : 0.75f; }

TSharedRef<FJsonObject> AWardenHall::Describe() const
{
    const TArray<FDeposit>& All = Planet->AllDeposits();
    const double Now = GetWorld()->GetTimeSeconds();
    const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
    if (bApproach)
    {
        O->SetStringField(TEXT("place"), TEXT("Two Stones, before the Warden"));
        O->SetStringField(TEXT("task"), TEXT("Two stones ahead. Use stand north for the right stone or stand south for the left. Have your friend step on the other. Each remembers a step for nine seconds. Cross forward (compass north). South returns outside."));
        O->SetStringField(TEXT("south_stone"), StoneHold[0] > 0 ? TEXT("pressed") : TEXT("waiting"));
        O->SetStringField(TEXT("north_stone"), StoneHold[1] > 0 ? TEXT("pressed") : TEXT("waiting"));
        O->SetStringField(TEXT("gate"), ApproachOpen > 0 ? TEXT("open") : TEXT("closed"));
        O->SetStringField(TEXT("event"), Event); O->SetNumberField(TEXT("event_id"), EventId);
        return O;
    }
    O->SetStringField(TEXT("place"), TEXT("the Warden's hall"));
    O->SetStringField(TEXT("inscription"), TEXT("While its waters run, the Warden cannot break."));
    O->SetStringField(TEXT("warden"), Mood());
    int32 Left = 0;
    for (int32 I = 0; I < 4; ++I) Left += All[FirstPlate + I].Left > 0;
    O->SetNumberField(TEXT("armour_pieces_left"), Left);
    O->SetNumberField(TEXT("heart_percent"), FMath::CeilToInt(100 * All[HeartId].Left / HeartAmount));
    const TSharedRef<FJsonObject> Pools = MakeShared<FJsonObject>();
    for (int32 I = 0; I < 3; ++I)
        Pools->SetStringField(FString::Printf(TEXT("%s (id %d)"), PoolNames[I], I), All[I].Left > 0 ? FString::Printf(TEXT("%d%% full"), FMath::CeilToInt(100 * All[I].Left / PoolAmount))
            : State == EMood::Fallen ? FString(TEXT("dry")) : FString::Printf(TEXT("dry, refills in %d s"), FMath::Max(0, FMath::RoundToInt32(State == EMood::Kneeling ? KneelSeconds - Clock : DrySeconds - (Now - DryAt[I])))));
    O->SetObjectField(TEXT("pools"), Pools);
    O->SetStringField(TEXT("you_are"), Carl && InArena(Carl->GetActorLocation()) ? TEXT("on the arena floor") : TEXT("on the safe ledge"));
    O->SetStringField(TEXT("friend_is"), InArena(Player->GetActorLocation()) ? TEXT("on the arena floor") : TEXT("on the safe ledge"));
    O->SetStringField(TEXT("way_out"), State == EMood::Fallen ? TEXT("the green door at the foot of the ledge, on the arena floor. Your friend walks through it and you come along") : TEXT("the door at the back of the safe ledge. The ledge is too high to climb from the floor"));
    O->SetStringField(TEXT("event"), Event);
    O->SetNumberField(TEXT("event_id"), EventId);
    return O;
}

/** -FightTest plays the player's part with Carl and walks out; -FightExit fells the Warden at once to check the way out; -FightSolo tries it alone. -FightWatch looks on from the ledge, then lets the wave hit and leaves. All log the outcome and quit. */
void AWardenHall::TestFight(float DeltaSeconds)
{
    AWanderer* Walker = Cast<AWanderer>(Player);
    APlayerController* PC = Cast<APlayerController>(Player->GetController());
    if (!Walker || !PC) return;
    const float Was = TestClock;
    TestClock += DeltaSeconds;
    const auto At = [&](float T) { return Was < T && TestClock >= T; };
    if (At(6)) { const FVector2D G = GatePlace(); Player->TeleportTo(FVector(G, Planet->HeightAt(G.X, G.Y) + 120), FRotator::ZeroRotator, false, true); }
    if (At(9) && !bTestSolo && !bTestWatch) Carl->Tell(TEXT("Carl, when I drop down you drain the red pool, then help me with the gold one. When it kneels, break its armour with me."));
    if (At(9) && bTestSolo) Carl->Tell(TEXT("Carl, stay up here on the ledge and wait. I am doing this alone."));
    if (At(150) || (State == EMood::Fallen && !bInside))
    {
        UE_LOG(LogWarden, Display, TEXT("TEST %s after %.0f s"), State == EMood::Fallen ? bInside ? TEXT("WON BUT STUCK INSIDE") : TEXT("WON AND WALKED OUT") : TEXT("NOT WON"), TestClock - 16);
        FPlatformMisc::RequestExit(false);
        TestClock = -1;
        return;
    }
    Walker->bAutoMine = false;
    if (bTestWatch)
    {
        PC->SetControlRotation((Warden->GetComponentLocation() - Player->GetActorLocation()).Rotation());
        // Then he drops down, stands still for the wave, and walks out through the door.
        if (TestClock < 30) return;
        if (bInside && !bTestHit) { if (!InArena(Player->GetActorLocation())) { if (bFriendDown) bTestHit = true; else Player->AddMovementInput(FVector::ForwardVector); } }
        else if (bInside) Player->AddMovementInput(-FVector::ForwardVector);
        else if (bTestHit) { UE_LOG(LogWarden, Display, TEXT("TEST washed back, then left through the door")); bTestHit = false; }
        return;
    }
    if (TestClock < 16 || !bInside) return;
    const TArray<FDeposit>& All = Planet->AllDeposits();
    const FVector Here = Player->GetActorLocation(), Eye = Here + FVector(0, 0, 72);
    if (bTestExit && InArena(Here)) Planet->DepositsForDungeon()[HeartId].Left = 0;
    if (State == EMood::Fallen)
    {
        const FVector Out = Centre + FVector(LedgeEdge, 0, 200) - Here;
        PC->SetControlRotation(Out.Rotation());
        if (Clock > 5) Player->AddMovementInput(Out.GetSafeNormal2D());
        return;
    }
    // Blue first, then gold, then red; when it kneels, the nearest piece of it.
    int32 Goal = INDEX_NONE;
    for (const int32 I : {1, 2, 0}) if (Goal == INDEX_NONE && All[I].Left > 0) Goal = I;
    if (State == EMood::Kneeling)
    {
        float Best = MAX_flt;
        for (int32 I = FirstPlate; I <= HeartId; ++I)
            if (const float D = FVector::Dist(Here, All[I].Place.GetLocation()); All[I].Left > 0 && !All[I].bLocked && D < Best) { Best = D; Goal = I; }
    }
    if (Goal == INDEX_NONE) return;
    const FVector Aim = All[Goal].Place.GetLocation() + FVector(0, 0, 70 * All[Goal].Place.GetScale3D().X);
    PC->SetControlRotation((Aim - Eye).Rotation());
    Walker->bAutoMine = true;
    if (FVector::Dist(Aim, Eye) > 800 || !InArena(Here)) Player->AddMovementInput((Aim - Here).GetSafeNormal2D());
    const float Ahead = FVector::Dist2D(Here, WaveFrom) - WaveRadius;
    if (WaveRadius > 0 && Ahead > 0 && Ahead < 280 && Player->GetCharacterMovement()->IsMovingOnGround()) Player->LaunchCharacter(FVector(0, 0, 620), false, true);
}
