#include "Cistern.h"
#include "Companion.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HallShapes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PlanetWorld.h"
#include "Wanderer.h"

DEFINE_LOG_CATEGORY_STATIC(LogCistern, Log, All);
using namespace HallShapes;

namespace
{
    // The room, in centimetres around the middle of the pit, at the height of both ledges.
    const FVector Middle(12000, 0, 80000);
    constexpr float HalfLong = 1500, HalfWide = 700, Tall = 900, PitHalf = 550, PitDeep = 450;

    // Two people pouring raise the stones in about 7 s, one alone in 17. One can hold them up; nobody pouring, they sink again in 45.
    constexpr float GateFull = 120, PitFull = 360, Leak = 8, SpringFull = 300, SpringRate = 60;
    const FVector SpringPlace(-1150, 430, 0), BowlPlace(-760, -330, 0), Entry(-1180, 60, 95);
    constexpr float StoneX[] = {-330, 0, 330}, StoneHalf = 95;
    const FLinearColor WaterBlue(0.1f, 0.5f, 1, 0.16f);

    FShape BowlShape(float R)
    {
        FShape S;
        Turned(S, FVector::ZeroVector, {{-60, R * 0.75f}, {20, R * 0.8f}, {55, R}, {62, R * 0.95f}, {58, R * 0.82f}, {12, R * 0.6f}, {10, 1}}, 16, PaleStone);
        return S;
    }
    /** Sets the water in a bowl; it widens as it rises, as the bowl does. */
    void Fill(UStaticMeshComponent* Water, const FVector& Bowl, float Full)
    {
        const float Wide = 0.72f + 0.24f * Full;
        Water->SetVisibility(Full > 0);
        Water->SetWorldLocation(Bowl + FVector(0, 0, 14 + 40 * Full));
        Water->SetWorldScale3D(FVector(Wide, Wide, 1));
    }
    FShape StoneShape()
    {
        FShape S;
        Slab(S, FVector(0, 0, -25), FVector(StoneHalf, StoneHalf, 25), PaleStone);
        Slab(S, FVector(0, 0, 1), FVector(StoneHalf * 0.6f, StoneHalf * 0.6f, 2), FLinearColor(0.3f, 0.8f, 1, 0.5f));
        return S;
    }
    FShape Sheet()
    {
        FShape S;
        Quad(S, FVector(-PitHalf, -HalfWide, 0), FVector(PitHalf, -HalfWide, 0), FVector(PitHalf, HalfWide, 0), FVector(-PitHalf, HalfWide, 0), FVector::UpVector, WaterBlue);
        return S;
    }
}

ACistern::ACistern() { FirstId = APlanetWorld::Spring; EndId = APlanetWorld::Bowl + 1; }

bool ACistern::Holds(const FVector& P) const { return P.Z > Middle.Z - 3000 && FMath::Abs(P.X - Middle.X) < HalfLong + 500 && FMath::Abs(P.Y - Middle.Y) < HalfWide + 500; }
FVector ACistern::Clamp(const FVector& P) const { return Reachable(P); }

FVector ACistern::Reachable(const FVector& P) const
{
    // Carl stays on the first ledge: someone has to keep the water up.
    const FVector D = P - Middle;
    return Middle + FVector(FMath::Clamp(D.X, 120.0 - HalfLong, -PitHalf - 110.0), FMath::Clamp(D.Y, 120.0 - HalfWide, HalfWide - 120.0), D.Z);
}

float ACistern::Level() const { return Planet->AllDeposits()[APlanetWorld::Bowl].Left / PitFull; }

void ACistern::BeginPlay()
{
    Super::BeginPlay();
    // Two ledges, the pit floor, walls and a roof, each drawn and solid.
    FShape Room;
    const auto Solid = [&](const FVector& At, const FVector& Half, FLinearColor Color) { Slab(Room, At, Half, Color); Block(Middle + At, Half); };
    for (const float Side : {-1.f, 1.f})
    {
        Solid(FVector(Side * (HalfLong + PitHalf) / 2, 0, -300), FVector((HalfLong - PitHalf) / 2, HalfWide, 300), Stone);
        Solid(FVector(0, Side * (HalfWide + 50), 0), FVector(HalfLong + 100, 50, Tall), DarkStone);
        Solid(FVector(Side * (HalfLong + 50), 0, 0), FVector(50, HalfWide, Tall), DarkStone);
        for (const float X : {-1050.f, -PitHalf - 60, PitHalf + 60, 1050.f}) Turned(Room, FVector(X, Side * (HalfWide - 30), 0), {{0, 105}, {50, 105}, {90, 65}, {Tall - 160, 55}, {Tall, 120}}, 6, PaleStone);
        // A pale kerb marks each edge.
        Slab(Room, FVector(Side * (PitHalf + 20), 0, 1), FVector(20, HalfWide, 3), PaleStone);
    }
    Solid(FVector(0, 0, -PitDeep - 50), FVector(PitHalf, HalfWide, 50), DarkStone);
    Solid(FVector(0, 0, Tall + 50), FVector(HalfLong + 100, HalfWide + 100, 50), DarkStone);
    Part(Room, TEXT("M_Ground"), RootComponent)->SetWorldLocation(Middle);

    Part(Doorway(FLinearColor(0.75f, 0.85f, 1, 0.8f)), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Middle + FVector(-HalfLong + 90, 60, 0));
    Part(Doorway(FLinearColor(0.3f, 1, 0.55f, 1)), TEXT("M_Glow"), RootComponent)->SetWorldLocationAndRotation(Middle + FVector(HalfLong - 90, 0, 0), FRotator(0, 180, 0));
    Lamp(Middle + FVector(-1000, 0, 650), FLinearColor(0.75f, 0.85f, 1), 60, 3000);
    Lamp(Middle + FVector(1150, 0, 420), FLinearColor(0.35f, 1, 0.6f), 45, 2600);
    PitLamp = Lamp(Middle, FLinearColor(0.2f, 0.6f, 1), 20, 2400);

    Part(BowlShape(150), TEXT("M_Ground"), RootComponent)->SetWorldLocation(Middle + BowlPlace);
    BowlWater = Part(Disc(WaterBlue, 125), TEXT("M_Glow"), RootComponent);
    FShape Rim;
    Turned(Rim, FVector::ZeroVector, {{0, 235}, {26, 225}, {30, 195}, {2, 185}}, 20, PaleStone);
    Part(Rim, TEXT("M_Ground"), RootComponent)->SetWorldLocation(Middle + SpringPlace);
    SpringWater = Part(Disc(WaterBlue, 192), TEXT("M_Glow"), RootComponent);
    PitWater = Part(Sheet(), TEXT("M_Glow"), RootComponent);
    for (int32 I = 0; I < 3; ++I)
    {
        Stones.Add(Part(StoneShape(), TEXT("M_Glow"), RootComponent));
        StoneBlocks.Add(Block(Middle + FVector(StoneX[I], 0, -PitDeep), FVector(StoneHalf, StoneHalf, 25)));
    }

    // Outside: the gate, its basin, and the light that wakes in it.
    const FVector2D G = GatePlace();
    const FVector GateAt(G.X, G.Y, Planet->HeightAt(G.X, G.Y));
    const FRotator Facing(0, (-GateAt).Rotation().Yaw, 0);
    DarkVeil = Part(Doorway(FLinearColor(0.03f, 0.04f, 0.06f, 0)), TEXT("M_Glow"), RootComponent);
    LitVeil = Part(Doorway(FLinearColor(0.2f, 0.6f, 1, 1)), TEXT("M_Glow"), RootComponent);
    for (UStaticMeshComponent* Veil : {DarkVeil.Get(), LitVeil.Get()}) Veil->SetWorldLocationAndRotation(GateAt, Facing);
    BasinAt = GateAt + Facing.RotateVector(FVector(240, 330, 0));
    BasinAt.Z = Planet->HeightAt(BasinAt.X, BasinAt.Y) + 20;
    Part(BowlShape(150), TEXT("M_Ground"), RootComponent)->SetWorldLocation(BasinAt);
    GateWater = Part(Disc(WaterBlue, 125), TEXT("M_Glow"), RootComponent);

    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    FDeposit& Basin = All[APlanetWorld::GateBasin];
    Basin.Label = TEXT("gate basin"); Basin.bBasin = true; Basin.Full = GateFull; Basin.Left = 0;
    if ((bOpen = Planet->Progress.Gates.Contains(TEXT("cistern")))) Basin.Left = Basin.Full;
    Basin.Place = FTransform(FQuat::Identity, BasinAt, FVector(1.1f));
    Reset();
    if (FParse::Param(FCommandLine::Get(), TEXT("CisternTest"))) { TestClock = 0; Planet->Progress.Skills.Add(TEXT("pour")); }
}

void ACistern::Reset()
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    FDeposit& Spring = All[APlanetWorld::Spring];
    Spring.Label = TEXT("spring"); Spring.Full = Spring.Left = SpringFull;
    Spring.Place = FTransform(FQuat::Identity, Middle + SpringPlace - FVector(0, 0, 70), FVector(1.3f));
    FDeposit& Bowl = All[APlanetWorld::Bowl];
    Bowl.Label = TEXT("stone bowl"); Bowl.bBasin = true; Bowl.Full = PitFull; Bowl.Left = 0;
    Bowl.Place = FTransform(FQuat::Identity, Middle + BowlPlace, FVector(1.1f));
    bRaised = bCrossed = false;
}

void ACistern::Enter()
{
    Reset();
    bInside = true;
    Planet->SetIndoors(true);
    Send(Player, Middle + Entry, 0);
    if (Carl) { Send(Carl, Middle + Entry + FVector(60, -260, 0), 0); Carl->Interrupt(TEXT("You and your friend entered the Cistern and stand on its first ledge.")); }
    Announce(TEXT("What you take, you can give back."));
}

void ACistern::Leave()
{
    bInside = false;
    Planet->SetIndoors(false);
    const FVector2D G = GatePlace() - GatePlace().GetSafeNormal() * 520;
    const float Yaw = FVector(bCrossed ? -G : G, 0).Rotation().Yaw;
    Send(Player, FVector(G, Planet->HeightAt(G.X, G.Y) + 120), Yaw);
    if (Carl) { Send(Carl, FVector(G.X + 40, G.Y + 230, Planet->HeightAt(G.X + 40, G.Y + 230) + 120), Yaw); Carl->Interrupt(TEXT("You and your friend are back outside.")); }
}

void ACistern::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!FindPeople()) return;
    if (TestClock >= 0) Test(DeltaSeconds);
    if (!bInside) { TickGate(); return; }
    TickPit(DeltaSeconds);

    const FVector P = Player->GetActorLocation() - Middle;
    if (P.X > HalfLong - 210 && FMath::Abs(P.Y) < 170 && P.Z > 0)
    {
        bCrossed = true;
        Announce(TEXT("You crossed the Cistern together. Pour is yours."));
        Leave();
    }
    else if (P.X < -HalfLong + 210 && FMath::Abs(P.Y - 60) < 170) Leave();
}

void ACistern::TickGate()
{
    FDeposit& Basin = Planet->DepositsForDungeon()[APlanetWorld::GateBasin];
    Basin.bLocked = !Planet->CanPour();
    Basin.Kind = Planet->KindNamed(TEXT("Water"));
    const float Full = Basin.Left / Basin.Full;
    Fill(GateWater, BasinAt, Full);
    if (!bOpen && Full >= 1) { bOpen = true; Planet->Progress.Gates.Add(TEXT("cistern")); Announce(TEXT("The basin is full. The gate wakes!")); }
    DarkVeil->SetVisibility(!bOpen); LitVeil->SetVisibility(bOpen);

    const FVector P = Player->GetActorLocation();
    const float Away = FVector2D::Distance(FVector2D(P), GatePlace());
    if (P.Z > Middle.Z - 5000) return;
    if (bOpen && Away < 170) { Enter(); return; }
    // Said once each time the player walks up, not while they stand there.
    if (!bNear && Away < 800 && !bOpen) Announce(Planet->CanPour() ? TEXT("A dry basin. Aim at it and hold the mining button to pour.") : TEXT("A sealed gate and a dry basin. You have no way to fill it yet."));
    bNear = Away < (bNear ? 1000 : 800);
}

void ACistern::TickPit(float DeltaSeconds)
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    const double Now = GetWorld()->GetTimeSeconds();
    FDeposit& Spring = All[APlanetWorld::Spring];
    FDeposit& Bowl = All[APlanetWorld::Bowl];
    Spring.Kind = Bowl.Kind = Planet->KindNamed(TEXT("Water"));
    // It refills faster than two people can take, so nobody is ever left without water.
    Spring.Left = FMath::Min(SpringFull, Spring.Left + SpringRate * DeltaSeconds);
    SpringWater->SetVisibility(Spring.Left > 0);
    SpringWater->SetWorldLocation(Middle + SpringPlace + FVector(0, 0, 3 + 22 * Spring.Left / SpringFull));

    Bowl.Left = FMath::Max(0.f, Bowl.Left - Leak * DeltaSeconds);
    const float Full = Level(), Top = -PitDeep + 12 + (PitDeep - 45) * Full;
    Fill(BowlWater, Middle + BowlPlace, Full);
    PitWater->SetVisibility(Full > 0);
    PitWater->SetWorldLocation(Middle + FVector(0, 0, Top));
    PitLamp->SetWorldLocation(Middle + FVector(0, 0, Top + 200));
    PitLamp->SetIntensity(8 + 60 * Full);
    for (int32 I = 0; I < 3; ++I)
    {
        const FVector At = Middle + FVector(StoneX[I], 0, Top + 28 + (Full > 0 ? FMath::Sin(Now * 1.6 + I * 2) * 4 : 0));
        Stones[I]->SetWorldLocation(At);
        StoneBlocks[I]->SetWorldLocation(At - FVector(0, 0, 25));
    }
    if (!bRaised && Full > 0.9f) { bRaised = true; Announce(TEXT("The stones are up. Cross before they sink!")); }

    for (ACharacter* Who : {Player.Get(), Cast<ACharacter>(Carl.Get())})
    {
        if (!Who) continue;
        const FVector P = Who->GetActorLocation() - Middle;
        const float Feet = P.Z - Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        // In the water, or down in the pit where nobody can climb out.
        if (FMath::Abs(P.X) > PitHalf - 10 || Feet > FMath::Max(Top - 15.f, -330.f)) continue;
        const bool bPlayer = Who == Player;
        Send(Who, Middle + Entry + (bPlayer ? FVector::ZeroVector : FVector(60, -260, 0)), 0);
        if (bPlayer) Announce(TEXT("The water carried your friend back to the ledge."));
    }
}

TSharedRef<FJsonObject> ACistern::Describe() const
{
    const FVector P = Player ? Player->GetActorLocation() - Middle : FVector::ZeroVector;
    const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
    O->SetStringField(TEXT("place"), TEXT("the Cistern"));
    O->SetStringField(TEXT("inscription"), TEXT("What you take, you can give back."));
    O->SetNumberField(TEXT("water_in_the_pit_percent"), FMath::RoundToInt(100 * Level()));
    O->SetStringField(TEXT("stones"), Level() > 0.8f ? TEXT("up: your friend can cross") : TEXT("too low to cross"));
    O->SetStringField(TEXT("you_are"), TEXT("on the first ledge, with the spring and the stone bowl"));
    O->SetStringField(TEXT("friend_is"), P.X > PitHalf ? TEXT("across, on the far ledge by the green door") : P.X > -PitHalf ? TEXT("crossing on the stones") : TEXT("on the first ledge with you"));
    O->SetStringField(TEXT("event"), Event);
    O->SetNumberField(TEXT("event_id"), EventId);
    return O;
}

/** -CisternTest plays the player's part: fills the gate's basin, falls in once, asks Carl for help inside, pours, and hops across. Logs the outcome and quits. */
void ACistern::Test(float DeltaSeconds)
{
    AWanderer* Walker = Cast<AWanderer>(Player);
    APlayerController* PC = Walker ? Cast<APlayerController>(Walker->GetController()) : nullptr;
    if (!PC) return;
    const float Was = TestClock;
    TestClock += DeltaSeconds;
    const auto At = [&](float T) { return Was < T && TestClock >= T; };
    if (At(5))
    {
        const FVector2D G = GatePlace() - GatePlace().GetSafeNormal() * 650;
        Player->TeleportTo(FVector(G, Planet->HeightAt(G.X, G.Y) + 120), FRotator::ZeroRotator, false, true);
        Walker->Pack.FindOrAdd(TEXT("Water")) = 200;
    }
    if (TestClock < 6) return;
    if (bCrossed || TestClock > 160)
    {
        UE_LOG(LogCistern, Display, TEXT("TEST %s after %.0f s, water left %.0f"), bCrossed ? TEXT("CROSSED") : TEXT("FAILED"), TestClock - 6, Walker->Pack.FindRef(TEXT("Water")));
        FPlatformMisc::RequestExit(false);
        TestClock = -1;
        return;
    }
    const FVector Here = Player->GetActorLocation();
    const auto Use = [&](int32 Id)
    {
        const FDeposit& D = Planet->AllDeposits()[Id];
        const FVector Aim = D.Place.GetLocation() + FVector(0, 0, 70 * D.Place.GetScale3D().X);
        PC->SetControlRotation((Aim - Here - FVector(0, 0, 72)).Rotation());
        Walker->bAutoMine = true;
    };
    const auto Go = [&](const FVector& To) { Walker->bAutoMine = false; PC->SetControlRotation((To - Here).GetSafeNormal2D().Rotation()); Player->AddMovementInput((To - Here).GetSafeNormal2D()); };
    if (!bInside) { if (bOpen) Go(FVector(GatePlace(), Here.Z)); else Use(APlanetWorld::GateBasin); return; }

    static float Entered = -1;
    if (Entered < 0) Entered = TestClock;
    if (Was < Entered + 4 && TestClock >= Entered + 4 && Carl) Carl->Tell(TEXT("Carl, can you pour water in the bowl and keep it full while I cross?"));
    const FVector P = Here - Middle;
    // Walks into the empty pit first, to see that it always gives people back.
    static bool bFell = false;
    if (!bFell)
    {
        if (Event.Contains(TEXT("carried"))) { bFell = true; UE_LOG(LogCistern, Display, TEXT("TEST washed back to the ledge")); }
        else { Go(Middle + FVector(0, 300, 0)); return; }
    }
    static bool bGoing = false;
    if (P.X < -PitHalf) bGoing = bGoing && Level() > 0.6f;
    if (!bGoing && P.X < -PitHalf)
    {
        // Leaves once Carl alone is holding it up.
        if (Level() > 0.93f) bGoing = true;
        else if (Walker->Pack.FindRef(TEXT("Water")) < 2) { Use(APlanetWorld::Spring); return; }
        else { Use(APlanetWorld::Bowl); return; }
    }
    // Lines up with the stones first, then hops from edge to edge.
    if (P.X < -PitHalf - 60 && FMath::Abs(P.Y) > 25) { Go(Middle + FVector(-PitHalf - 90, 0, 0)); return; }
    Go(Middle + FVector(HalfLong, 0, 0));
    float Edge = -PitHalf;
    for (const float X : StoneX) if (P.X > X - StoneHalf) Edge = X + StoneHalf;
    if (P.X < PitHalf && P.X > Edge - 45 && Player->GetCharacterMovement()->IsMovingOnGround()) Player->LaunchCharacter(FVector(0, 0, 330), false, true);
}
