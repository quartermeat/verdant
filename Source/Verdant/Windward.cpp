#include "Windward.h"
#include "Approach.h"
#include "Blocks.h"
#include "Companion.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HallShapes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PlanetWorld.h"
#include "Wanderer.h"

DEFINE_LOG_CATEGORY_STATIC(LogWindward, Log, All);
using namespace HallShapes;

namespace
{
    // The middle of the arena's floor, on the block grid. It floats far above the closed rooms of the other dungeons.
    const FVector Middle(-52080, 0, 160060);
    const FVector ApproachCentre(-52080, -8500, 160060);
    constexpr float Island = 1800, WallX = -1840, LeeEnd = -3050, LeeHalf = 560, ExitX = 1960, ExitHigh = 560;

    // One person fills a bowl in 8 s, two in 4 s. It sits for 13 s, flies 14 s between towers, and a gust comes about every 8 s.
    // World/bosses.json can change these while the game runs.
    float BowlFull = 240, SitSeconds = 13, RestSeconds = 14, GustEvery = 8, GustWarn = 2.4f;
    constexpr float SeamFull = 100, SpringFull = 300;
    const FKnob Knobs[] = {
        {TEXT("bowl_amount"), BowlFull, 5, 5000}, {TEXT("sit_seconds"), SitSeconds, 1, 600}, {TEXT("rest_seconds"), RestSeconds, 0, 600},
        {TEXT("gust_every"), GustEvery, 1, 300}, {TEXT("gust_warning_seconds"), GustWarn, 0.3f, 30}};
    constexpr int32 Bowls = APlanetWorld::WindBowls, Silver = Bowls + 3, SeamId = Bowls + 4, VentId = Bowls + 5;

    const FVector Towers[] = {FVector(1200, 0, 0), FVector(-600, 1080, 0), FVector(-600, -1080, 0)};
    const TCHAR* TowerNames[] = {TEXT("north"), TEXT("south-east"), TEXT("south-west")};
    constexpr float PlinthHigh = 120, TowerTop = PlinthHigh + 3 * ABlocks::Side;
    FVector BowlPlace(int32 I) { return Towers[I] * 0.7f; }
    const FVector SilverPlace(-2450, 330, 0), SeamPlace(-2450, -500, 0), VentPlace(1500, 420, 0), EntryPlace(-2800, 0, 95);
    const FLinearColor Sky(0.55f, 0.85f, 1, 0.3f), SilverGlow(0.7f, 0.74f, 0.9f, 0.16f), Hide(0.7f, 0.74f, 0.86f, 0.1f), HideDark(0.4f, 0.5f, 0.75f, 0.13f), Vein(0.45f, 0.85f, 1, 0.75f);

    FIntVector CellOf(const FVector& P) { return FIntVector(FMath::RoundToInt32(P.X / ABlocks::Side), FMath::RoundToInt32(P.Y / ABlocks::Side), FMath::RoundToInt32(P.Z / ABlocks::Up)); }
    FIntVector CoverCell() { return CellOf(ApproachCentre + FVector(250, 100, 60)); }
    FIntVector TowerCell(int32 I, int32 High) { return CellOf(Middle + Towers[I] + FVector(0, 0, PlinthHigh + 60 + High * 120)); }

    FShape Kerb(float Size, FLinearColor Color)
    {
        FShape S;
        for (const float Side : {-1.f, 1.f}) { Slab(S, FVector(Side * Size, 0, 2), FVector(6, Size + 6, 4), Color); Slab(S, FVector(0, Side * Size, 2), FVector(Size + 6, 6, 4), Color); }
        return S;
    }
    FShape BodyShape()
    {
        // A long, tapering kite with a pale mask, facing +X.
        FShape S;
        const FVector Nose(330, 0, 0), Tail(-520, 0, 30), Top(-20, 0, 85), Under(-20, 0, -70);
        for (const float Side : {-1.f, 1.f})
        {
            const FVector Rib(30, Side * 130, 0);
            S.Tri(Nose, Rib, Top, FVector(0.3f, Side, 1), Hide, 0, 0, 0); S.Tri(Rib, Tail, Top, FVector(-0.3f, Side, 1), Hide, 0, 0, 0);
            S.Tri(Nose, Rib, Under, FVector(0.3f, Side, -1), HideDark, 0, 0, 0); S.Tri(Rib, Tail, Under, FVector(-0.3f, Side, -1), HideDark, 0, 0, 0);
            Slab(S, FVector(262, Side * 34, 14), FVector(16, 9, 13), FLinearColor(0.6f, 0.95f, 1, 1));
        }
        Slab(S, FVector(250, 0, -2), FVector(18, 62, 40), FLinearColor(0.75f, 0.73f, 0.7f, 0.05f));
        return S;
    }
    FShape WingShape(float Side)
    {
        // Torn cloth between long ribs, hinged at its root.
        FShape S;
        const FVector Root[] = {FVector(170, 0, 0), FVector(40, 0, 0), FVector(-110, 0, 0), FVector(-280, 0, 0)};
        const FVector Tip[] = {FVector(120, Side * 780, 30), FVector(-130, Side * 850, 15), FVector(-300, Side * 640, 0), FVector(-430, Side * 380, 0)};
        for (int32 I = 0; I < 3; ++I)
        {
            const FVector Notch = (Tip[I] + Tip[I + 1]) * 0.5f * FVector(1, 0.86f, 1);
            const FLinearColor Cloth = Hide * (0.75f + 0.15f * I);
            for (const float Up : {-1.f, 1.f})
            {
                const FLinearColor C = Up > 0 ? Cloth : HideDark;
                S.Tri(Root[I], Tip[I], Notch, FVector(0, 0, Up), C, 0, 0, 0); S.Tri(Root[I], Notch, Root[I + 1], FVector(0, 0, Up), C, 0, 0, 0); S.Tri(Root[I + 1], Notch, Tip[I + 1], FVector(0, 0, Up), C, 0, 0, 0);
            }
        }
        // Glowing veins along the ribs, seen from below.
        for (int32 I = 0; I < 4; ++I)
        {
            const FVector Way = (Tip[I] - Root[I]).GetSafeNormal(), Wide = FVector::CrossProduct(Way, FVector::UpVector).GetSafeNormal() * (I == 0 ? 9 : 6);
            for (const float Up : {-1.f, 1.f}) { const FVector Off(0, 0, Up * 3); Quad(S, Root[I] - Wide + Off, Root[I] + Wide + Off, Tip[I] + Wide * 0.3f + Off, Tip[I] - Wide * 0.3f + Off, FVector(0, 0, Up), Vein); }
        }
        return S;
    }
    FShape Ribbon(FLinearColor Color, float Wide) { FShape S; Slab(S, FVector(0.5f, 0, 0), FVector(0.5f, Wide, 3), Color); return S; }
}

AWindward::AWindward() { FirstId = Bowls; EndId = VentId + 1; }

bool AWindward::Holds(const FVector& P) const { return (FVector::Dist2D(P, Middle) < 5000 && P.Z > Middle.Z - 6000 && P.Z < Middle.Z + 8000) || Approach::In(P, ApproachCentre); }

FVector AWindward::Reachable(const FVector& P) const
{
    if (bApproach) return ApproachCentre + FVector(FMath::Clamp(P.X - ApproachCentre.X, -1600.0, 1600.0), FMath::Clamp(P.Y - ApproachCentre.Y, -400.0, 400.0), P.Z - ApproachCentre.Z);
    FVector D = P - Middle;
    if (D.X < WallX) return Middle + FVector(FMath::Clamp(D.X, LeeEnd + 200.0, WallX - 60.0), FMath::Clamp(D.Y, 100.0 - LeeHalf, LeeHalf - 100.0), D.Z);
    if (D.Size2D() > Island - 250) D = D.GetSafeNormal2D() * (Island - 250) + FVector(0, 0, D.Z);
    // Not into a tower.
    for (const FVector& T : Towers) if (const FVector Off = (D - T) * FVector(1, 1, 0); Off.Size() < 230) D = FVector(T.X, T.Y, D.Z) + (Off.IsNearlyZero() ? -T.GetSafeNormal() : Off.GetSafeNormal()) * 230;
    return Middle + D;
}

FVector AWindward::Around(const FVector& From, const FVector& To) const
{
    if (Approach::In(From, ApproachCentre)) return To;
    // Everyone passes the great wall by its one opening.
    const FVector A = From - Middle, B = To - Middle;
    const bool bLeeA = A.X < WallX + 60, bLeeB = B.X < WallX + 60;
    if (bLeeA == bLeeB) return To;
    if (FMath::Abs(A.Y) > 90) return Middle + FVector(bLeeA ? WallX - 170 : WallX + 230, 0, A.Z);
    return Middle + FVector(bLeeA ? WallX + 260 : WallX - 200, 0, A.Z);
}

int32 AWindward::SpringFor(int32) const { return Silver; }
int32 AWindward::NextPour(int32 Current) const
{
    if (bLanded) return INDEX_NONE;
    if (Perch != INDEX_NONE) return Bowls + Perch;
    if (Current >= Bowls && Current < Bowls + 3 && !bHeld[Current - Bowls]) return Current;
    for (int32 I = 0; I < 3; ++I) if (!bHeld[I]) return Bowls + I;
    return INDEX_NONE;
}
FString AWindward::WaitToPour() const { return bLanded ? FString() : TEXT("bowl for Mercuria: closed until the Drift sits on its tower. You can pour, and your body waits beside it"); }

int32 AWindward::Mended(int32 Tower) const { int32 N = 0; for (int32 H = 0; H < 3; ++H) N += Planet->GetBlocks() && Planet->GetBlocks()->Has(TowerCell(Tower, H)); return N; }
int32 AWindward::Held() const { return bHeld[0] + bHeld[1] + bHeld[2]; }
bool AWindward::InArena(const ACharacter* Who) const { return Who && Holds(Who->GetActorLocation()) && Who->GetActorLocation().X - Middle.X > WallX + 30 && Who->GetActorLocation().X - Middle.X < ExitX - 60; }

bool AWindward::SnapBlock(const FVector& P, FIntVector& Cell) const
{
    if (Approach::In(P, ApproachCentre))
    {
        if (FVector::Dist2D(P, ApproachCentre + FVector(250, 100, 0)) < 280) { Cell = CoverCell(); return true; }
        return false;
    }
    if (!Holds(P)) return false;
    // Pointing anywhere at a broken tower puts the next stone on it.
    for (int32 I = 0; I < 3; ++I)
        if (FVector::Dist2D(P, Middle + Towers[I]) < 190)
            for (int32 H = 0; H < 3; ++H) if (Cell = TowerCell(I, H); !Planet->GetBlocks()->Has(Cell)) return true;
    const FVector D = P - Middle;
    if (FMath::Abs(D.Z) > 20) return false;
    Cell = CellOf(Middle + FVector(D.X, D.Y, 60));
    return true;
}

bool AWindward::AllowsBlock(const FIntVector& Cell) const
{
    const FVector M = ABlocks::Middle(Cell), D = M - Middle;
    if (Approach::In(M, ApproachCentre)) return Cell == CoverCell();
    if (!Holds(M))
    {
        // Steps may climb right up to the gate's high basin, but not into it or the way through.
        const FVector2D Q(M);
        return FVector2D::Distance(Q, FVector2D(BasinPlace())) < 900 && FVector2D::Distance(Q, FVector2D(BasinPlace())) > 215 && FVector2D::Distance(Q, GatePlace()) > 330;
    }
    for (int32 I = 0; I < 3; ++I)
    {
        for (int32 H = 0; H < 3; ++H) if (Cell == TowerCell(I, H)) return true;
        if (FVector::Dist2D(D, Towers[I]) < 200 || FVector::Dist2D(D, BowlPlace(I)) < 190) return false;
    }
    // Shelter, two blocks high at most. The foot of the way out stays bare until Lift is won.
    return D.Z > 50 && D.Z < 190 && D.X > WallX + 160 && D.Size2D() < (bLanded ? Island - 90 : Island - 260);
}

TArray<FIntVector> AWindward::PlanBlocks(const FString& Shape, const FVector& Spot) const
{
    if (bApproach) return Planet->GetBlocks()->Has(CoverCell()) ? TArray<FIntVector>() : TArray<FIntVector>{CoverCell()};
    TArray<FIntVector> Cells;
    if (Shape == TEXT("wall") && Player)
    {
        const FIntVector C = ShelterCell(Player);
        const bool bAlongY = FMath::Abs(At.X - Player->GetActorLocation().X) > FMath::Abs(At.Y - Player->GetActorLocation().Y);
        for (const int32 I : {0, -1, 1}) Cells.Add(C + (bAlongY ? FIntVector(0, I, 0) : FIntVector(I, 0, 0)));
    }
    else
    {
        // Anything else mends the broken tower nearest to where the player points.
        int32 Best = INDEX_NONE; float Near = MAX_flt;
        for (int32 I = 0; I < 3; ++I) if (const float D = FVector::Dist2D(Spot, Middle + Towers[I]); Mended(I) < 3 && D < Near) { Near = D; Best = I; }
        if (Best != INDEX_NONE) for (int32 H = 0; H < 3; ++H) Cells.Add(TowerCell(Best, H));
    }
    Cells.RemoveAll([this](const FIntVector& C) { return !AllowsBlock(C) || Planet->GetBlocks()->Has(C); });
    return Cells;
}

FVector AWindward::DecoySpot() const
{
    // Across the arena from the player, clear of towers and bowls.
    FVector Best = Middle + FVector(300, 0, 0);
    float Far = -1;
    const FVector P = Player ? Player->GetActorLocation() - Middle : FVector::ZeroVector;
    for (const float A : {60.f, 180.f, 300.f}) if (const FVector Q = Round(A, 950, 0); FVector::Dist2D(Q, P) > Far) { Far = FVector::Dist2D(Q, P); Best = Middle + Q; }
    return Best;
}

void AWindward::BeginPlay()
{
    Super::BeginPlay();
    Part(Approach::Walkway(PaleStone), TEXT("M_Ground"), RootComponent)->SetWorldLocation(ApproachCentre);
    Block(ApproachCentre + FVector(0, 0, -70), FVector(Approach::HalfLength, Approach::HalfWidth, 70));
    for (const float Side : {-1.f, 1.f}) Block(ApproachCentre + FVector(0, Side * Approach::HalfWidth, 160), FVector(Approach::HalfLength, 35, 160));
    FShape Cover;
    Slab(Cover, FVector(-700, 130, 150), FVector(70, 85, 150), DarkStone);
    Part(Cover, TEXT("M_Ground"), RootComponent)->SetWorldLocation(ApproachCentre);
    Block(ApproachCentre + FVector(-700, 130, 150), FVector(70, 85, 150));
    Part(Approach::Mark(Sky), TEXT("M_Glow"), RootComponent)->SetWorldLocation(ABlocks::Middle(CoverCell()) - FVector(0, 0, 58));
    Part(Plants::Crystal(405, Sky), TEXT("M_Glow"), RootComponent)->SetWorldLocation(ApproachCentre + FVector(-1250, 280, 20));
    ApproachVeil = Part(Doorway(Sky), TEXT("M_Glow"), RootComponent);
    ApproachVeil->SetWorldLocation(ApproachCentre + FVector(1050, 0, 0));
    ApproachGate = Block(ApproachCentre + FVector(1050, 0, 180), FVector(45, Approach::HalfWidth, 180));
    Part(Doorway(Sky), TEXT("M_Glow"), RootComponent)->SetWorldLocation(ApproachCentre + FVector(1700, 0, 0));
    ApproachLamp = Lamp(ApproachCentre + FVector(0, 300, 360), Sky, 25, 2000);
    for (const float X : {-700.f, 250.f, 750.f})
    {
        UStaticMeshComponent* Streak = Part(Ribbon(FLinearColor(0.7f, 0.9f, 1, 0.5f), 8), TEXT("M_Glow"), RootComponent);
        Streak->SetWorldLocationAndRotation(ApproachCentre + FVector(X, 440, 210), FRotator(0, -90, 0));
        Streak->SetVisibility(false); ApproachStreaks.Add(Streak);
    }
    FShape Rock;
    Turned(Rock, FVector::ZeroVector, {{-2600, 60}, {-1700, 520}, {-900, 1150}, {-260, 1720}, {-60, Island + 20}, {0, Island}, {0.1f, 1}}, 24, PaleStone);
    for (int32 I = 0; I < 6; ++I) Block(Middle + FVector(0, 0, -100), FVector(Island * 0.966f, Island * 0.259f, 100), I * 30);
    const auto Solid = [&](const FVector& P, const FVector& Half, FLinearColor Color) { Slab(Rock, P, Half, Color); Block(Middle + P, Half); };
    // The Lee: a quiet ledge behind a great wall with one opening.
    Solid(FVector((LeeEnd + WallX) / 2 + 60, 0, -101), FVector((WallX - LeeEnd) / 2 + 160, LeeHalf, 100), Stone);
    for (const float Side : {-1.f, 1.f})
    {
        Solid(FVector(WallX, Side * 420, 330), FVector(45, 250, 330), DarkStone);
        for (const float X : {-2750.f, -2150.f}) Turned(Rock, FVector(X, Side * (LeeHalf - 50), 0), {{0, 70}, {40, 70}, {70, 45}, {X < -2500 ? 420.f : 260.f, 40}, {X < -2500 ? 450.f : 262.f, 60}}, 6, PaleStone);
    }
    Turned(Rock, FVector((LeeEnd + WallX) / 2 + 60, 0, -200), {{-900, 40}, {-500, 300}, {-40, 520}, {0, 540}}, 10, DarkStone);
    Solid(FVector(WallX, 0, 610), FVector(45, 170, 50), DarkStone);
    // The way out: a door too high to jump to.
    Solid(FVector(ExitX + 260, 0, ExitHigh / 2 - 200), FVector(260, 380, ExitHigh / 2 + 200), DarkStone);
    // Plinths of the broken towers.
    for (const FVector& T : Towers) Solid(T + FVector(0, 0, PlinthHigh / 2), FVector(100, 100, PlinthHigh / 2), Stone);
    // Fallen stones on the rim, for scale.
    for (int32 I = 0; I < 9; ++I) Slab(Rock, Round(I * 40 + 17, Island - 110 + 30 * (I % 3), 14 + 8 * (I % 2)), FVector(50 + 14 * (I % 3), 36, 22 + 10 * (I % 2)), Stone);
    Part(Rock, TEXT("M_Ground"), RootComponent)->SetWorldLocation(Middle);

    Part(Doorway(FLinearColor(0.7f, 0.9f, 1, 0.8f)), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Middle + FVector(LeeEnd + 90, 0, 0));
    Door = Part(Doorway(FLinearColor(0.3f, 1, 0.55f, 1)), TEXT("M_Glow"), RootComponent);
    Door->SetWorldLocationAndRotation(Middle + FVector(ExitX + 420, 0, ExitHigh), FRotator(0, 180, 0));

    FShape Spring;
    Turned(Spring, FVector::ZeroVector, {{0, 185}, {26, 175}, {30, 150}, {2, 140}}, 20, PaleStone);
    Part(Spring, TEXT("M_Ground"), RootComponent)->SetWorldLocation(Middle + SilverPlace);
    Part(Disc(SilverGlow, 148), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Middle + SilverPlace + FVector(0, 0, 24));
    Part(Plants::Crystal(77, FLinearColor(0.15f, 0.75f, 1)), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Middle + SeamPlace);
    Vent = Part(Disc(FLinearColor(0.55f, 0.35f, 1, 0.5f), 80), TEXT("M_Glow"), RootComponent);
    Vent->SetWorldLocation(Middle + VentPlace + FVector(0, 0, 5));
    for (int32 I = 0; I < 3; ++I)
    {
        TowerMarks.Add(Part(Kerb(66, Sky), TEXT("M_Glow"), RootComponent));
        TowerMarks.Last()->SetWorldLocation(Middle + Towers[I] + FVector(0, 0, PlinthHigh));
        Part(BowlShape(120), TEXT("M_Ground"), RootComponent)->SetWorldLocation(Middle + BowlPlace(I));
        BowlSilver.Add(Part(Disc(SilverGlow, 100), TEXT("M_Glow"), RootComponent));
    }

    Body = Part(BodyShape(), TEXT("M_Glow"), RootComponent);
    for (const float Side : {-1.f, 1.f}) Wings.Add(Part(WingShape(Side), TEXT("M_Glow"), Body));
    for (int32 I = 0; I < 15; ++I) Tethers.Add(Part(Ribbon(FLinearColor(0.75f, 0.7f, 0.55f, 0.08f), 9), TEXT("M_Glow"), RootComponent));
    for (int32 I = 0; I < 14; ++I) { Streaks.Add(Part(Ribbon(FLinearColor(0.8f, 0.93f, 1, 0.5f), 4), TEXT("M_Glow"), RootComponent)); Streaks.Last()->SetVisibility(false); }
    Breath = Lamp(Middle, FLinearColor(0.6f, 0.9f, 1), 0, 2500);

    BuildGate(GatePlace(), APlanetWorld::WindBasin, TEXT("windward"), TEXT(""), 120, FLinearColor(0.7f, 0.9f, 1, 1), 480);
    Reset();
    if (FParse::Param(FCommandLine::Get(), TEXT("WindTest"))) { TestClock = 0; Planet->Progress.Skills.Append({TEXT("pour"), TEXT("set")}); }
    FString ApproachMode;
    if (FParse::Value(FCommandLine::Get(), TEXT("ApproachTest="), ApproachMode) && ApproachMode.Equals(TEXT("wind"), ESearchCase::IgnoreCase))
    {
        FString SavePath;
        if (FParse::Value(FCommandLine::Get(), TEXT("SaveFile="), SavePath) && !SavePath.IsEmpty())
        {
            ApproachTestClock = 0; Planet->Progress.Skills.Append({TEXT("pour"), TEXT("set")});
            Planet->Progress.Skills.Remove(TEXT("lift")); Planet->Progress.Beaten.Remove(TEXT("drift")); Planet->Progress.Gates.Remove(TEXT("wind_approach"));
            Planet->Progress.Pack.FindOrAdd(TEXT("Lumenite")) = 100;
        }
        else { UE_LOG(LogWindward, Error, TEXT("APPROACH TEST requires -SaveFile=PATH")); FPlatformMisc::RequestExit(true); }
    }
}

void AWindward::Reset()
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    for (int32 I = 0; I < 3; ++I)
    {
        FDeposit& B = All[Bowls + I];
        B.Label = FString(TowerNames[I]) + TEXT(" bowl"); B.bBasin = true; B.Wants = TEXT("Mercuria"); B.Full = BowlFull; B.Left = 0; B.bLocked = true; B.Kind = Planet->KindNamed(TEXT("Mercuria"));
        B.Place = FTransform(FQuat::Identity, Middle + BowlPlace(I), FVector(1));
        bHeld[I] = false;
    }
    const auto Give = [&](int32 Id, const TCHAR* Label, const TCHAR* Kind, float Full, const FVector& Where)
    {
        FDeposit& D = All[Id];
        D.Label = Label; D.Kind = Planet->KindNamed(Kind); D.Full = D.Left = Full; D.Flow = 3;
        D.Place = FTransform(FQuat::Identity, Middle + Where - FVector(0, 0, 50), FVector(1.2f));
    };
    Give(Silver, TEXT("silver spring"), TEXT("Mercuria"), SpringFull, SilverPlace);
    Give(SeamId, TEXT("crystal seam"), TEXT("Lumenite"), SeamFull, SeamPlace + FVector(0, 0, 40));
    Give(VentId, TEXT("Aether vent"), TEXT("Aether"), SeamFull, VentPlace);
    All[VentId].bLocked = true;
    Vent->SetVisibility(false); Door->SetVisibility(false);
    At = Middle + FVector(0, -3000, 1100); Yaw = 0; Angle = -PI / 2; Perch = INDEX_NONE; Prey = nullptr;
    Sits = Tired = Blowing = Fold = 0; UntilGust = GustEvery; Gusts = Throws = 0;
    bAwake = bLanded = bArrived = bThrough = false;
}

void AWindward::Enter()
{
    if (AWanderer* W = Cast<AWanderer>(Player)) Planet->GetBlocks()->ClearIn(*this, Planet->Progress.Pack);
    Reset();
    bInside = true;
    bApproach = !Planet->CanLift() && !Planet->Progress.Beaten.Contains(TEXT("drift")) && !Planet->Progress.Gates.Contains(TEXT("wind_approach")) && TestClock < 0;
    bShelteredGust = false; ApproachGust = 7; ApproachWarning = 0;
    ApproachGate->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics); ApproachVeil->SetVisibility(true);
    if (bApproach)
    {
        FirstId = SeamId; EndId = SeamId + 1;
        FDeposit& Seam = Planet->DepositsForDungeon()[SeamId];
        Seam.Label = TEXT("Windbreak crystal seam"); Seam.Place = FTransform(FQuat::Identity, ApproachCentre + FVector(-1250, 280, -30), FVector(1.2f));
    }
    Send(Player, bApproach ? ApproachCentre + FVector(-1550, -100, 95) : Middle + EntryPlace, 0);
    if (Carl) { Send(Carl, bApproach ? ApproachCentre + FVector(-1550, 100, 95) : Middle + EntryPlace + FVector(80, -230, 0), 0); Carl->Interrupt(bApproach ? TEXT("This is the Windbreak. We can wait behind the first stone, then set a block on the marked socket ahead. I can build it if you ask.") : TEXT("You and your friend entered the Windward and stand in the Lee, a quiet ledge behind a great wall. The Drift circles outside.")); }
    Announce(bApproach ? TEXT("The wind gathers. Stone gives it nowhere to push.") : TEXT("It has flown so long that it forgot how to land."));
}

void AWindward::Leave()
{
    bInside = false;
    bApproach = false; FirstId = Bowls; EndId = VentId + 1;
    const FVector2D G = GatePlace() - GatePlace().GetSafeNormal() * 560;
    const float Face = FVector(-G, 0).Rotation().Yaw;
    Send(Player, FVector(G, Planet->HeightAt(G.X, G.Y) + 120), Face);
    if (Carl) { Send(Carl, FVector(G.X + 220, G.Y + 40, Planet->HeightAt(G.X + 220, G.Y + 40) + 120), Face); Carl->Interrupt(TEXT("You and your friend are back outside.")); }
}

void AWindward::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!FindPeople()) return;
    if (Retune(TEXT("drift"), Knobs)) for (int32 I = 0; I < 3; ++I) Resize(Bowls + I, BowlFull);
    if (ApproachTestClock >= 0) TestApproach(DeltaSeconds);
    if (TestClock >= 0) Test(DeltaSeconds);
    if (!bInside)
    {
        if (TickGate(TEXT("This basin is out of reach, up on its pillar. Climb to it."))) Enter();
        return;
    }
    if (bApproach) { TickApproach(DeltaSeconds); return; }
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    for (const int32 Id : {Silver, SeamId, VentId}) All[Id].Left = FMath::Min(All[Id].Full, All[Id].Left + 150 * DeltaSeconds);

    for (ACharacter* Who : {Player.Get(), Cast<ACharacter>(Carl.Get())})
        if (Who && Who->GetActorLocation().Z < Middle.Z - 500)
        {
            Send(Who, Middle + EntryPlace + FVector(500, Who == Player ? 0 : -200, 0), 0);
            if (Who == Player) Announce(TEXT("Your friend fell, and landed back in the Lee."));
        }
    if (!bAwake && InArena(Player)) { bAwake = true; UntilGust = 6; Tired = 9; Announce(TEXT("The Drift turns toward you. Three towers stand broken.")); }

    TickFlight(DeltaSeconds);
    TickWind(DeltaSeconds);
    Pose(DeltaSeconds);

    const FVector P = Player->GetActorLocation() - Middle;
    if (P.X < LeeEnd + 210 && FMath::Abs(P.Y) < 170 && P.Z > 0) Leave();
    else if (bLanded && P.X > ExitX + 220 && FMath::Abs(P.Y) < 180 && P.Z > ExitHigh)
    {
        bThrough = true;
        Announce(TEXT("You rose out of the Windward."));
        Leave();
    }
}

void AWindward::TestApproach(float DeltaSeconds)
{
    const float Was = ApproachTestClock; ApproachTestClock += DeltaSeconds;
    const auto ReachedTime = [&](float T) { return Was < T && ApproachTestClock >= T; };
    if (ReachedTime(2)) Enter();
    if (ReachedTime(4) && bApproach)
    {
        const FString Why = Planet->GetBlocks()->SetIn(CoverCell(), Planet->Progress.Pack);
        UE_LOG(LogWindward, Display, TEXT("APPROACH TEST wind cover: %s"), Why.IsEmpty() ? TEXT("set") : *Why);
        Send(Player, ABlocks::Middle(CoverCell()) + FVector(0, -210, 35), 0);
    }
    if (ReachedTime(10) && bShelteredGust) Send(Player, ApproachCentre + FVector(1500, 0, 95), 0);
    if (ReachedTime(12))
    {
        const bool bPass = !bApproach && Planet->Progress.Gates.Contains(TEXT("wind_approach"));
        UE_LOG(LogWindward, Display, TEXT("APPROACH TEST wind %s"), bPass ? TEXT("PASS") : TEXT("FAIL"));
        ApproachTestClock = -1; FPlatformMisc::RequestExit(!bPass);
    }
}

void AWindward::TickApproach(float DeltaSeconds)
{
    FDeposit& Seam = Planet->DepositsForDungeon()[SeamId];
    Seam.Left = FMath::Min(Seam.Full, Seam.Left + 150 * DeltaSeconds);
    const FVector P = Player->GetActorLocation() - ApproachCentre;
    if (P.Z < -350 || P.X < -1800) { Leave(); return; }
    if (!bShelteredGust)
    {
        const float Was = ApproachGust;
        ApproachGust -= DeltaSeconds;
        if (Was > 2.4f && ApproachGust <= 2.4f) { ApproachWarning = 2.4f; Announce(TEXT("The wind draws breath. Find stone before it blows.")); }
        ApproachWarning = FMath::Max(0.f, ApproachWarning - DeltaSeconds);
        ApproachLamp->SetIntensity(25 + 190 * (1 - ApproachWarning / 2.4f) * (ApproachWarning > 0 ? 1 : 0));
        for (UStaticMeshComponent* Streak : ApproachStreaks)
        {
            Streak->SetVisibility(ApproachWarning > 0);
            Streak->SetWorldScale3D(FVector(200 + 300 * (1 - ApproachWarning / 2.4f), 1, 1));
        }
        if (ApproachGust <= 0)
        {
            ApproachGust = 8;
            const FVector Cover = ABlocks::Middle(CoverCell());
            for (ACharacter* Who : {Player.Get(), Cast<ACharacter>(Carl.Get())})
            {
                if (!Who || !Approach::In(Who->GetActorLocation(), ApproachCentre)) continue;
                const FVector D = Who->GetActorLocation() - ApproachCentre;
                if (D.X < -1050) continue; // The west end is a safe regroup point.
                const bool bFirst = FMath::Abs(D.X + 700) < 240 && D.Y < 100;
                const bool bSecond = Planet->GetBlocks()->Has(CoverCell()) && FVector::Dist2D(Who->GetActorLocation(), Cover + FVector(0, -210, 0)) < 300;
                if (bSecond) bShelteredGust = true;
                if (bFirst || bSecond) continue;
                Send(Who, ApproachCentre + FVector(-1450, Who == Player ? -100 : 100, 95), 0);
                if (Who == Player) Announce(TEXT("The gust carried you back to shelter. The crystal seam will refill."));
            }
            if (bShelteredGust)
            {
                ApproachGate->SetCollisionEnabled(ECollisionEnabled::NoCollision); ApproachVeil->SetVisibility(false);
                for (UStaticMeshComponent* Streak : ApproachStreaks) Streak->SetVisibility(false);
                ApproachLamp->SetIntensity(25);
                Announce(TEXT("The set stone took the gust. The way to the Lee is open."));
            }
        }
    }
    if (P.X > 1450 && bShelteredGust)
    {
        Planet->Progress.Gates.Add(TEXT("wind_approach"));
        Planet->GetBlocks()->ClearIn(*this, Planet->Progress.Pack);
        Reset(); bApproach = false; FirstId = Bowls; EndId = VentId + 1;
        Send(Player, Middle + EntryPlace, 0);
        if (Carl) { Send(Carl, Middle + EntryPlace + FVector(80, -230, 0), 0); Carl->Interrupt(TEXT("We sheltered and crossed the Windbreak. The Drift circles beyond the Lee.")); }
        Announce(TEXT("It has flown so long that it forgot how to land."));
    }
}

void AWindward::TickFlight(float DeltaSeconds)
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    FVector Want;
    float Quick = 1.3f, Face;
    if (bLanded)
    {
        Want = Middle + FVector(0, 0, 60); Quick = 0.8f; Face = 180;
        Fold = FMath::Min(1.f, Fold + DeltaSeconds * 0.25f);
    }
    else if (Perch != INDEX_NONE)
    {
        Want = Middle + Towers[Perch] + FVector(0, 0, TowerTop + 75); Quick = 2.4f;
        Face = (-Towers[Perch]).Rotation().Yaw;
        FDeposit& Bowl = All[Bowls + Perch];
        if (!bArrived && FVector::Dist(At, Want) < 90)
        {
            bArrived = true; Sits = SitSeconds; Bowl.bLocked = false;
            Announce(FString::Printf(TEXT("It sits on the %s tower. A tether hangs in the bowl: weigh it down with Mercuria!"), TowerNames[Perch]));
        }
        if (bArrived)
        {
            Sits -= DeltaSeconds;
            const bool bFull = Bowl.Left >= Bowl.Full, bBroken = Mended(Perch) < 3;
            if (bFull || bBroken || Sits <= 0)
            {
                Bowl.bLocked = true;
                if (bFull) { bHeld[Perch] = true; Announce(Held() == 3 ? FString(TEXT("The last tether holds.")) : FString::Printf(TEXT("The tether holds. %d of 3. Its wind grows stronger."), Held())); }
                else { Bowl.Left = 0; Announce(TEXT("Too light: it lifts off again. The tower still stands.")); }
                Perch = INDEX_NONE; bArrived = false; Tired = RestSeconds;
                if (Held() == 3)
                {
                    bLanded = true; Prey = nullptr; Blowing = 0;
                    Planet->Progress.Beaten.Add(TEXT("drift")); Planet->Progress.Skills.Add(TEXT("lift"));
                    // One last soft breath clears the place where it lies down.
                    for (ACharacter* Who : {Player.Get(), Cast<ACharacter>(Carl.Get())})
                        if (const FVector Off = Who->GetActorLocation() - Middle; Holds(Who->GetActorLocation()) && Off.Size2D() < 900)
                            Who->LaunchCharacter((Off.Size2D() < 20 ? FVector(-1, 0, 0) : Off.GetSafeNormal2D()) * (1000 - 0.6f * Off.Size2D()) + FVector(0, 0, 330), true, true);
                    All[VentId].bLocked = false; Vent->SetVisibility(true); Door->SetVisibility(true);
                    Announce(TEXT("The Drift folds its wings and sleeps. The wind stops. It gives you Lift: hold R to raise a block, or yourself."));
                    if (Carl) Carl->Interrupt(TEXT("The Drift landed at last. A green door stands high above the north end; only Lift reaches it. The Aether vent below gives gas."));
                }
            }
        }
    }
    else
    {
        Angle += DeltaSeconds * (bAwake ? 0.38f : 0.2f);
        Want = Middle + Round(FMath::RadiansToDegrees(Angle), bAwake ? 2150 : 3300, 850 + 120 * FMath::Sin(Angle * 2.3f));
        const FVector To = Prey ? Prey->GetActorLocation() - At : Round(FMath::RadiansToDegrees(Angle) + 100, 1, 0);
        Face = To.Rotation().Yaw;
        Tired -= DeltaSeconds;
        if (bAwake && Tired <= 0 && !Prey)
        {
            float Near = MAX_flt;
            for (int32 I = 0; I < 3; ++I) if (const float D = FVector::Dist2D(At, Middle + Towers[I]); !bHeld[I] && Mended(I) == 3 && D < Near) { Near = D; Perch = I; }
            if (Perch != INDEX_NONE) Announce(FString::Printf(TEXT("It has seen the %s tower, whole again. It comes down."), TowerNames[Perch]));
        }
    }
    At = FMath::VInterpTo(At, Want, DeltaSeconds, Quick);
    Yaw += FRotator::NormalizeAxis(Face - Yaw) * FMath::Min(1.f, DeltaSeconds * 2.5f);
}

int32 AWindward::Shelter(const ACharacter* Who) const
{
    const FVector W = Who->GetActorLocation();
    const FVector To = (At - W).GetSafeNormal2D();
    for (const FVector& T : Towers)
        if (const FVector D = (Middle + T - W) * FVector(1, 1, 0); D.Size() < 330 && (D.GetSafeNormal() | To) > 0.75f) return -2;
    const ABlocks* Blocks = Planet->GetBlocks();
    for (int32 I = 0; I < Blocks->Num(); ++I)
    {
        const FVector D = Blocks->Where(I) - W;
        if (FMath::Abs(D.Z) < 130 && D.Size2D() < 330 && (D.GetSafeNormal2D() | To) > 0.64f) return I;
    }
    return INDEX_NONE;
}

FIntVector AWindward::ShelterCell(const ACharacter* Who) const
{
    const FVector W = Who->GetActorLocation(), To = (At - W).GetSafeNormal2D();
    return CellOf(FVector(W.X, W.Y, Middle.Z + 60) + To * 175);
}

void AWindward::TickWind(float DeltaSeconds)
{
    Blowing = FMath::Max(0.f, Blowing - DeltaSeconds);
    if (!bAwake || bLanded) return;
    const float Was = UntilGust;
    const bool bPlayer = InArena(Player), bCarl = InArena(Carl);
    if (!bPlayer && !bCarl) { Prey = nullptr; UntilGust = FMath::Max(UntilGust, 4.f); return; }
    UntilGust -= DeltaSeconds;
    if (Was > GustWarn && UntilGust <= GustWarn)
    {
        // Carl can draw it. Otherwise it takes turns.
        const bool bDrawn = bCarl && Carl->IsDrawing();
        Prey = bDrawn || !bPlayer || (bCarl && Gusts % 2) ? Cast<ACharacter>(Carl.Get()) : Player.Get();
        Announce(Prey == Player ? TEXT("It breathes in, facing your friend. Get behind stone!") : TEXT("It breathes in, facing Carl."));
    }
    // Thinking is too slow for this, so Carl's body takes shelter by itself.
    if (Prey && Prey == Carl && Was > 1 && UntilGust <= 1 && Shelter(Carl) == INDEX_NONE) Planet->GetBlocks()->SetIn(ShelterCell(Carl), Planet->Progress.Pack);
    if (UntilGust > 0) return;

    ++Gusts;
    UntilGust = GustEvery + 1.5f * Held();
    Blowing = 0.7f; GustFrom = At; GustTo = Prey ? Prey->GetActorLocation() : Middle;
    for (ACharacter* Who : {Player.Get(), Cast<ACharacter>(Carl.Get())})
    {
        if (!Prey || !InArena(Who) || (Who != Prey && FVector::Dist2D(Who->GetActorLocation(), Prey->GetActorLocation()) > 300)) continue;
        const int32 Cover = Shelter(Who);
        if (Cover == INDEX_NONE)
        {
            Who->LaunchCharacter((Who->GetActorLocation() - At).GetSafeNormal2D() * (950 + 250 * Held()) + FVector(0, 0, 360), true, true);
            if (Who == Player) { ++Throws; Announce(TEXT("The gust threw your friend back.")); }
        }
        // Each block stands two gusts.
        else if (Cover >= 0) Planet->GetBlocks()->Take(Cover, ABlocks::Cost / 2);
    }
    Prey = nullptr;
}

void AWindward::Pose(float DeltaSeconds)
{
    const float Time = GetWorld()->GetTimeSeconds();
    const float Draw = Prey ? FMath::Clamp(1 - UntilGust / GustWarn, 0.f, 1.f) : 0;
    const bool bSits = Perch != INDEX_NONE && bArrived;
    const FRotator Turn(bLanded ? 0 : -8 + 16 * Draw, Yaw, bSits || bLanded ? 0 : 7 * FMath::Sin(Time * 0.8f));
    Body->SetWorldLocationAndRotation(At, Turn);
    const float Swell = 1.25f * (1 + 0.12f * Draw - (Blowing > 0 ? 0.08f : 0));
    Body->SetWorldScale3D(FVector(Swell));
    const float Flap = bLanded ? FMath::Lerp(5.f, -28.f, Fold) : bSits ? -20 + 4 * FMath::Sin(Time * 1.5f) : 16 * FMath::Sin(Time * 2.6f) + 24 * Draw;
    Wings[0]->SetRelativeRotation(FRotator(0, 0, Flap)); Wings[1]->SetRelativeRotation(FRotator(0, 0, -Flap));
    for (int32 I = 0; I < 2; ++I) Wings[I]->SetRelativeScale3D(FVector(1, bLanded ? FMath::Lerp(1.f, 0.55f, Fold) : 1, 1));
    Breath->SetWorldLocation(At + Turn.Vector() * 420);
    Breath->SetIntensity(120 * Draw + (Blowing > 0 ? 250 : 0));

    const TArray<FDeposit>& All = Planet->AllDeposits();
    for (int32 I = 0; I < 3; ++I)
    {
        TowerMarks[I]->SetVisibility(Mended(I) < 3);
        Fill(BowlSilver[I], Middle + BowlPlace(I), All[Bowls + I].Left / BowlFull);
        // Five short pieces make a tether that sags to its bowl, or trails behind.
        const FVector From = At + Turn.RotateVector(FVector(-380, (I - 1) * 60.f, -20) * Swell);
        const bool bDown = bHeld[I] || (Perch == I && bArrived);
        const FVector To = bDown ? Middle + BowlPlace(I) + FVector(0, 0, 45) : From - FRotator(0, Yaw, 0).Vector() * 620 + FVector(0, 0, -330) + Round(Time * 70 + I * 120, 110, 40 * FMath::Sin(Time * 1.7f + I));
        FVector Last = From;
        for (int32 K = 1; K <= 5; ++K)
        {
            const float T = K / 5.f, Bow = 4 * T * (1 - T);
            const FVector Next = FMath::Lerp(From, To, T) + FVector(0, 0, -Bow * (bDown ? 90 : 60)) + FVector(FMath::Sin(Time * 2 + K + I), FMath::Cos(Time * 1.6f + K * 1.3f), 0) * Bow * (bLanded ? 0 : 35);
            UStaticMeshComponent* C = Tethers[I * 5 + K - 1];
            C->SetWorldLocationAndRotation(Last, (Next - Last).Rotation());
            C->SetWorldScale3D(FVector((Next - Last).Size() + 4, 1, 1));
            Last = Next;
        }
    }
    // Wind you can see: drawn in before, blown out after.
    const FVector Mouth = At + Turn.Vector() * 400;
    const FVector End = Blowing > 0 ? GustTo + (GustTo - GustFrom).GetSafeNormal() * 700 : Prey ? Prey->GetActorLocation() : At;
    const FVector Along = (End - Mouth).GetSafeNormal(), Side = FVector::CrossProduct(Along, FVector::UpVector).GetSafeNormal(), Up = FVector::CrossProduct(Side, Along);
    for (int32 I = 0; I < Streaks.Num(); ++I)
    {
        const bool bShow = Blowing > 0 || Draw > 0;
        Streaks[I]->SetVisibility(bShow);
        if (!bShow) continue;
        const float Phase = FMath::Frac(I * 0.37f + Time * (Blowing > 0 ? 2.8f : 0.9f)), T = Blowing > 0 ? Phase : 1 - Phase;
        const float Wide = (40 + 150 * T) * (0.4f + 0.6f * FMath::Frac(I * 0.71f));
        Streaks[I]->SetWorldLocationAndRotation(FMath::Lerp(Mouth, End, T) + Side * FMath::Cos(I * 2.4f) * Wide + Up * FMath::Sin(I * 2.4f) * Wide, Along.Rotation());
        Streaks[I]->SetWorldScale3D(FVector(Blowing > 0 ? 320 : 120, 1, 1));
    }
}

TSharedRef<FJsonObject> AWindward::Describe() const
{
    const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
    if (bApproach)
    {
        O->SetStringField(TEXT("place"), TEXT("the Windbreak, before the Windward"));
        O->SetStringField(TEXT("task"), TEXT("The south end is safe. The first stone shelters against gusts from the east. Mine the renewable crystal seam (id 28), set one block on the glowing socket ahead, and let either friend stand west of it through a gust. Then cross north. Either friend can build or shelter."));
        O->SetStringField(TEXT("next_gust"), FString::Printf(TEXT("in %d seconds"), FMath::CeilToInt32(FMath::Max(0.f, ApproachGust))));
        O->SetBoolField(TEXT("cover_set"), Planet->GetBlocks()->Has(CoverCell()));
        O->SetBoolField(TEXT("crossing_open"), bShelteredGust);
        O->SetStringField(TEXT("event"), Event); O->SetNumberField(TEXT("event_id"), EventId);
        return O;
    }
    O->SetStringField(TEXT("place"), TEXT("the Windward"));
    O->SetStringField(TEXT("the_drift"), bLanded ? TEXT("landed and asleep; the wind has stopped") : !bAwake ? TEXT("circling outside; it wakes when your friend steps past the great wall") : Perch != INDEX_NONE && bArrived ? *FString::Printf(TEXT("sitting on the %s tower for %d more seconds: pour Mercuria into its bowl now"), TowerNames[Perch], FMath::CeilToInt32(Sits)) : Perch != INDEX_NONE ? *FString::Printf(TEXT("coming down to the %s tower"), TowerNames[Perch]) : TEXT("circling and blowing gusts"));
    const TSharedRef<FJsonObject> T = MakeShared<FJsonObject>();
    for (int32 I = 0; I < 3; ++I) T->SetStringField(TowerNames[I], bHeld[I] ? FString(TEXT("done: its tether is held")) : Mended(I) == 3 ? FString(TEXT("mended, waiting for the Drift")) : FString::Printf(TEXT("broken: needs %d blocks"), 3 - Mended(I)));
    O->SetObjectField(TEXT("towers"), T);
    O->SetNumberField(TEXT("tethers_held_of_3"), Held());
    O->SetStringField(TEXT("you_are"), InArena(Carl) ? TEXT("in the arena, where gusts reach") : TEXT("in the Lee, safe from the wind"));
    O->SetStringField(TEXT("friend_is"), InArena(Player) ? TEXT("in the arena") : TEXT("in the Lee or by the door"));
    O->SetStringField(TEXT("event"), Event);
    O->SetNumberField(TEXT("event_id"), EventId);
    return O;
}

/** -WindTest plays the player's part with Carl and the tools a player has: steps to the high basin, the towers, the bowls, then Lift to the door. -WindSolo keeps Carl out of it. */
void AWindward::Test(float DeltaSeconds)
{
    AWanderer* Walker = Cast<AWanderer>(Player);
    APlayerController* PC = Walker ? Cast<APlayerController>(Walker->GetController()) : nullptr;
    if (!PC) return;
    static const bool bSolo = FParse::Param(FCommandLine::Get(), TEXT("WindSolo"));
    const float Was = TestClock;
    TestClock += DeltaSeconds;
    static float Entered = -1, Woke = -1, Won = -1, Wait = 0;
    static FVector Top;
    static bool bPlanned = false;
    const FVector Here = Player->GetActorLocation(), Eye = Here + FVector(0, 0, 72), P = Here - Middle;
    const auto At4 = [&](float T) { return Was < T && TestClock >= T; };
    const FVector B = BasinPlace(), Out = FVector(FVector2D(B) - GatePlace(), 0).GetSafeNormal();
    if (At4(5))
    {
        const FVector S = B + Out * 1050;
        Player->TeleportTo(FVector(S.X, S.Y, Planet->HeightAt(S.X, S.Y) + 120), FRotator::ZeroRotator, false, true);
        Planet->Progress.Pack.FindOrAdd(TEXT("Water")) = 200; Planet->Progress.Pack.FindOrAdd(TEXT("Lumenite")) = 500; Planet->Progress.Pack.FindOrAdd(TEXT("Mercuria")) = 700;
        if (Carl) { Planet->Progress.Pack.FindOrAdd(TEXT("Rose Quartz")) = 600; Planet->Progress.Pack.FindOrAdd(TEXT("Mercuria")) += 500; }
        UE_LOG(LogWindward, Display, TEXT("TEST gate stands at height %.0f, basin %.0f, water %.0f"), Planet->HeightAt(GatePlace().X, GatePlace().Y), B.Z, Planet->WaterHeight());
    }
    if (TestClock < 6) return;
    if (bThrough || TestClock > 230)
    {
        UE_LOG(LogWindward, Display, TEXT("TEST %s, landed %.0f s after waking, out %.0f s after that, thrown %d times, held %d, at %.0f %.0f %.0f"), bThrough ? TEXT("WON AND ROSE OUT") : TEXT("FAILED"), Won - Woke, TestClock - Won, Throws, Held(), P.X, P.Y, P.Z);
        FPlatformMisc::RequestExit(false); TestClock = -1;
        return;
    }
    static float UntilSay = 0;
    if ((UntilSay -= DeltaSeconds) <= 0)
    {
        UntilSay = 4;
        const FVector D = bInside ? P : Here - B;
        UE_LOG(LogWindward, Display, TEXT("TEST . at %.0f %.0f %.0f, drift %.0f %.0f %.0f perch %d sits %.0f, mended %d %d %d held %d, blocks %d, top %.0f %.0f %.0f"), D.X, D.Y, D.Z, At.X - Middle.X, At.Y - Middle.Y, At.Z - Middle.Z, Perch, Sits, Mended(0), Mended(1), Mended(2), Held(), Planet->GetBlocks()->Num(), Top.X - B.X, Top.Y - B.Y, Top.Z - B.Z);
    }
    Walker->bAutoMine = false;
    Wait -= DeltaSeconds;
    const bool bGround = Player->GetCharacterMovement()->IsMovingOnGround();
    const auto Leap = [&] { if (bGround) Player->LaunchCharacter(FVector(0, 0, 620), false, true); };
    const auto Go = [&](FVector To) { if (bInside) To = Around(Here, To); PC->SetControlRotation((To - Here).GetSafeNormal2D().Rotation()); Player->AddMovementInput((To - Here).GetSafeNormal2D()); if (Player->GetVelocity().Size2D() < 90 && Wait <= 0) { Leap(); Wait = 0.5f; } };
    const auto Use = [&](int32 Id) { const FDeposit& D = Planet->AllDeposits()[Id]; PC->SetControlRotation((D.Place.GetLocation() + FVector(0, 0, 150 * D.Place.GetScale3D().X) - Eye).Rotation()); Walker->bAutoMine = true; };
    if (!bInside)
    {
        if (Won >= 0) return;
        if (IsOpen()) { Go(FVector(GatePlace(), Here.Z)); return; }
        const FVector Spot = B + Out * 640;
        if (At4(7)) { PC->SetControlRotation((FVector(Spot.X, Spot.Y, Planet->HeightAt(Spot.X, Spot.Y)) - Eye).Rotation()); Use(APlanetWorld::WindBasin); }
        if (At4(8)) UE_LOG(LogWindward, Display, TEXT("TEST poured from the ground for 1 s, the basin holds %.0f"), Planet->AllDeposits()[APlanetWorld::WindBasin].Left);
        if (TestClock < 8) { Use(APlanetWorld::WindBasin); return; }
        if (!bPlanned)
        {
            const FVector G(Spot.X, Spot.Y, Planet->HeightAt(Spot.X, Spot.Y));
            PC->SetControlRotation((G - Eye).Rotation());
            if (At4(9) && Carl && !bSolo) Carl->Tell(TEXT("Carl, that basin is too high for me. Can you build me some steps right here?"));
            if (TestClock < (bSolo ? 9 : 24)) return;
            bPlanned = true;
            // Whatever Carl did not build, the player does.
            TArray<FIntVector> Steps = Planet->GetBlocks()->Plan(TEXT("steps"), Here - FVector(0, 0, 90), G, (G - Eye).Rotation().Yaw);
            UE_LOG(LogWindward, Display, TEXT("TEST %d blocks stand, %d steps left to set"), Planet->GetBlocks()->Num(), Steps.Num());
            for (const FIntVector& C : Steps) if (const FString Why = Planet->GetBlocks()->SetIn(C, Planet->Progress.Pack); !Why.IsEmpty()) UE_LOG(LogWindward, Display, TEXT("TEST step refused: %s"), *Why);
            float High = -MAX_flt;
            for (int32 I = 0; I < Planet->GetBlocks()->Num(); ++I) if (const FVector W = Planet->GetBlocks()->Where(I); W.Z > High) { High = W.Z; Top = W; }
            return;
        }
        if (Here.Z - 90 < Top.Z + 40)
        {
            // The next step up, and the one before it when none is near enough.
            const ABlocks* Blocks = Planet->GetBlocks();
            FVector Next = Top; float Close = MAX_flt;
            for (int32 I = 0; I < Blocks->Num(); ++I)
                if (const FVector W = Blocks->Where(I); W.Z + 60 > Here.Z - 70 && W.Z + 60 < Here.Z + 60 && FVector::Dist2D(W, Here) < Close && !Blocks->Has(Blocks->CellAt(I) + FIntVector(0, 0, 3))) { Close = FVector::Dist2D(W, Here); Next = W; }
            Go(Next);
            return;
        }
        Use(APlanetWorld::WindBasin);
        return;
    }
    if (Entered < 0) { Entered = TestClock; UE_LOG(LogWindward, Display, TEXT("TEST in after %.0f s"), Entered); }
    if (Was < Entered + 2 && TestClock >= Entered + 2 && Carl) Carl->Tell(bSolo ? TEXT("Stay here, Carl. I'll do this alone.") : TEXT("Carl, you draw its wind, and I'll mend the towers. Go!"));
    if (TestClock < Entered + 7) return;
    if (bAwake && Woke < 0) Woke = TestClock;
    if (bLanded)
    {
        if (Won < 0) Won = TestClock;
        if (TestClock < Won + 5) return;
        const FVector Foot = Middle + FVector(ExitX - 190, 0, 0);
        if (Planet->Progress.Pack.FindRef(TEXT("Aether")) < 40 && P.Z < 200) { if (FVector::Dist2D(Here, Middle + VentPlace) > 500) Go(Middle + VentPlace); else Use(VentId); return; }
        if (P.X < ExitX - 230 && P.Z < 200) { Go(FMath::Abs(P.Y) > 60 && P.X > 1000 && P.X < 1420 ? Here + FVector(300, 0, 0) : Foot); return; }
        if (P.X < ExitX - 260) { Go(Foot); return; }
        PC->SetControlRotation(FRotator(0, 0, 0));
        Walker->Puff(DeltaSeconds, true);
        if (P.Z > ExitHigh + 60) Player->AddMovementInput(FVector(1, FMath::Clamp(-P.Y / 200, -1.0, 1.0), 0));
        return;
    }
    // Shelter comes first, when the wind faces this way.
    if (Prey == Player && UntilGust < 1.6f)
    {
        if (Shelter(Player) == INDEX_NONE && Wait <= 0) { Wait = 0.3f; const FIntVector C = ShelterCell(Player); PC->SetControlRotation((ABlocks::Middle(C) - FVector(0, 0, 55) - Eye).Rotation()); Walker->SetBlock(); }
        return;
    }
    // Back to the spring in the Lee when the silver runs low.
    static bool bRefill = false;
    const float Carried = Planet->Progress.Pack.FindRef(TEXT("Mercuria"));
    if (Carried < BowlFull && Perch == INDEX_NONE && !bRefill) { bRefill = true; UE_LOG(LogWindward, Display, TEXT("TEST goes back for Mercuria with %.0f"), Carried); }
    if (Carried > BowlFull + 30) bRefill = false;
    if (bRefill) { if (P.X > WallX - 150) Go(Middle + SilverPlace); else Use(Silver); return; }
    if (Perch != INDEX_NONE)
    {
        const FVector To = Middle + BowlPlace(Perch) - Towers[Perch].GetSafeNormal() * 330;
        if (FVector::Dist2D(Here, To) > 260) Go(To); else Use(Bowls + Perch);
        return;
    }
    int32 Best = INDEX_NONE; float Near = MAX_flt;
    for (int32 I = 0; I < 3; ++I) if (const float D = FVector::Dist2D(Here, Middle + Towers[I]); Mended(I) < 3 && D < Near) { Near = D; Best = I; }
    if (Best == INDEX_NONE) { if (P.X < WallX + 300) Go(Middle); else PC->SetControlRotation((At - Eye).Rotation()); return; }
    if (P.X < WallX + 60 && FMath::Abs(P.Y) > 60) Go(Middle + FVector(P.X, 0, 0));
    else if (P.X < WallX + 200) Go(Middle + FVector(-1400, 0, 0));
    else if (Near > 620) Go(Middle + Towers[Best]);
    else { PC->SetControlRotation((Middle + Towers[Best] + FVector(0, 0, 60) - Eye).Rotation()); if (Wait <= 0) { Wait = 0.5f; Walker->SetBlock(); } }
}
