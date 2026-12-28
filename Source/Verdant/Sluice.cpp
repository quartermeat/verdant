#include "Sluice.h"
#include "Blocks.h"
#include "Companion.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HallShapes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PlanetWorld.h"
#include "Wanderer.h"

DEFINE_LOG_CATEGORY_STATIC(LogSluice, Log, All);
using namespace HallShapes;

namespace
{
    // The room, around the middle of the pit at the height of the first ledge. It sits on the block grid, so blocks lie flush.
    const FVector Middle(-26040, 0, 80060);
    constexpr float HalfLong = 1700, HalfWide = 700, Tall = 1250, PitHalf = 700, PitDeep = 480, Tier = 1180, TierHigh = 480;

    // Two people pouring fill it in 8 s. An open drain takes more than two can pour; with every hole plugged it keeps what it has.
    constexpr float GateFull = 120, GateDrip = 80, PitFull = 480, DrainRate = 80, SpillAt = 0.5f, SpringFull = 300, SpringRate = 150, SeamFull = 100;
    constexpr int32 Inlet = APlanetWorld::SluiceIn, Spring = Inlet + 1, SeamId = Inlet + 2;

    // Middles of the blocks that plug the holes: three in the floor, one high in the side wall.
    const FVector Plugs[] = {FVector(-360, -360, -500), FVector(-120, 480, -500), FVector(480, -360, -500), FVector(0, 720, -220)};
    constexpr int32 Holes = 4, SideHole = 3;
    const FVector SpringPlace(-1300, 430, 0), InletPlace(-860, -360, 0), Entry(-1380, 0, 95), SeamPlace(620, -640, 60);
    constexpr float RaftX = 100, RaftHalf = 180;
    const FLinearColor WaterBlue(0.1f, 0.5f, 1, 0.16f), Violet(0.45f, 0.25f, 1, 0.22f);

    FIntVector CellOf(const FVector& P) { return FIntVector(FMath::RoundToInt32(P.X / ABlocks::Side), FMath::RoundToInt32(P.Y / ABlocks::Side), FMath::RoundToInt32(P.Z / ABlocks::Up)); }

    FShape Rim(float Size)
    {
        // A square kerb that a block fits, dark inside.
        FShape S;
        for (const float Side : {-1.f, 1.f})
        {
            Slab(S, FVector(Side * Size, 0, 2), FVector(9, Size + 9, 5), Violet);
            Slab(S, FVector(0, Side * Size, 2), FVector(Size + 9, 9, 5), Violet);
        }
        Slab(S, FVector(0, 0, 0), FVector(Size, Size, 1.5f), FLinearColor(0.01f, 0.01f, 0.02f, 0));
        return S;
    }
    FShape Sheet()
    {
        FShape S;
        Quad(S, FVector(-PitHalf, -HalfWide, 0), FVector(PitHalf, -HalfWide, 0), FVector(PitHalf, HalfWide, 0), FVector(-PitHalf, HalfWide, 0), FVector::UpVector, WaterBlue);
        return S;
    }
    FShape RaftShape()
    {
        FShape S;
        const FLinearColor Wood(0.3f, 0.17f, 0.08f, 0), Rope(0.6f, 0.5f, 0.3f, 0);
        for (int32 I = 0; I < 6; ++I) Slab(S, FVector(-150 + I * 60, 0, -20), FVector(27, RaftHalf, 18), Wood * (I % 2 ? 1.f : 0.8f));
        for (const float Y : {-120.f, 120.f}) Slab(S, FVector(0, Y, 1), FVector(RaftHalf, 10, 5), Rope);
        return S;
    }
}

ASluice::ASluice() { FirstId = Inlet; EndId = SeamId + 1; }

bool ASluice::Holds(const FVector& P) const { return P.Z > Middle.Z - 3000 && FMath::Abs(P.X - Middle.X) < HalfLong + 500 && FMath::Abs(P.Y - Middle.Y) < HalfWide + 500; }

FVector ASluice::Reachable(const FVector& P) const
{
    // Carl keeps to the first ledge, by the spring and the inlet.
    const FVector D = P - Middle;
    return Middle + FVector(FMath::Clamp(D.X, 120.0 - HalfLong, -PitHalf - 110.0), FMath::Clamp(D.Y, 120.0 - HalfWide, HalfWide - 120.0), D.Z);
}

int32 ASluice::SpringFor(int32 Basin) const { return Spring; }
int32 ASluice::NextPour(int32 Current) const { return Level() >= 1 ? INDEX_NONE : Current; }
float ASluice::Level() const { return Planet->AllDeposits()[Inlet].Left / PitFull; }
bool ASluice::Plugged(int32 Hole) const { return Planet->GetBlocks() && Planet->GetBlocks()->Has(CellOf(Middle + Plugs[Hole])); }
int32 ASluice::OpenDrains() const { int32 N = 0; for (int32 I = 0; I < SideHole; ++I) N += !Plugged(I); return N; }
float ASluice::GateLeak() const { return Planet->GetBlocks() && Planet->GetBlocks()->Has(GatePlug) ? 0 : GateDrip; }

bool ASluice::SnapBlock(const FVector& P, FIntVector& Cell) const
{
    if (!Holds(P))
    {
        Cell = GatePlug;
        // The basin counts too: it is the thing that needs mending.
        return FVector::Dist2D(P, ABlocks::Middle(GatePlug)) < 130 || FVector::Dist2D(P, BasinPlace()) < 150;
    }
    for (int32 I = 0; I < Holes; ++I) if (FVector::Dist(P, Middle + Plugs[I]) < 175) { Cell = CellOf(Middle + Plugs[I]); return true; }
    // The marked floor below the door.
    const FVector D = P - Middle;
    if (D.X < PitHalf || D.X > Tier + 5 || D.Z < -20 || D.Z > 30) return false;
    Cell = CellOf(Middle + FVector(FMath::Clamp(FMath::RoundToInt32(D.X / 120) * 120, 840, 1080), D.Y, 60));
    return true;
}

bool ASluice::AllowsBlock(const FIntVector& Cell) const
{
    if (Cell == GatePlug) return true;
    for (const FVector& P : Plugs) if (Cell == CellOf(Middle + P)) return true;
    const FVector D = ABlocks::Middle(Cell) - Middle;
    return D.X > 780 && D.X < 1140 && FMath::Abs(D.Y) < 610 && D.Z > 50 && D.Z < 430;
}

TArray<FIntVector> ASluice::PlanBlocks(const FString& Shape, const FVector& Spot) const
{
    TArray<FIntVector> Cells;
    if (Shape == TEXT("steps"))
    {
        const float Y = FMath::Clamp(Spot.Y - Middle.Y, -480.0, 480.0);
        for (int32 I = 0; I < 3; ++I) for (int32 H = 0; H <= I; ++H) Cells.Add(CellOf(Middle + FVector(840 + I * 120, Y, 60 + H * 120)));
        return Cells;
    }
    // Otherwise the open hole nearest to where the player points.
    float Near = MAX_flt;
    for (int32 I = 0; I < Holes; ++I)
        if (const float D = FVector::Dist(Spot, Middle + Plugs[I]); !Plugged(I) && D < Near) { Near = D; Cells = {CellOf(Middle + Plugs[I])}; }
    return Cells;
}

void ASluice::BeginPlay()
{
    Super::BeginPlay();
    FShape Room;
    const auto Solid = [&](const FVector& At, const FVector& Half, FLinearColor Color) { Slab(Room, At, Half, Color); Block(Middle + At, Half); };
    Solid(FVector(-(HalfLong + PitHalf) / 2, 0, -300), FVector((HalfLong - PitHalf) / 2, HalfWide, 300), Stone);
    Solid(FVector((Tier + PitHalf) / 2, 0, -300), FVector((Tier - PitHalf) / 2, HalfWide, 300), PaleStone);
    Solid(FVector((HalfLong + Tier) / 2, 0, TierHigh - 540), FVector((HalfLong - Tier) / 2, HalfWide, 540), Stone);
    Solid(FVector(0, 0, -PitDeep - 60), FVector(PitHalf, HalfWide, 60), DarkStone);
    for (const float Side : {-1.f, 1.f})
    {
        Solid(FVector(0, Side * (HalfWide + 50), 300), FVector(HalfLong + 100, 50, Tall), DarkStone);
        Solid(FVector(Side * (HalfLong + 50), 0, 300), FVector(50, HalfWide, Tall), DarkStone);
        for (const float X : {-1150.f, -760.f}) Turned(Room, FVector(X, Side * (HalfWide - 30), 0), {{0, 95}, {50, 95}, {90, 60}, {Tall - 200, 50}, {Tall, 120}}, 6, PaleStone);
        Turned(Room, FVector(1420, Side * (HalfWide - 30), TierHigh), {{0, 95}, {50, 95}, {90, 60}, {Tall - 600, 50}, {Tall - 400, 120}}, 6, PaleStone);
    }
    Solid(FVector(0, 0, Tall + 50), FVector(HalfLong + 100, HalfWide + 100, 50), DarkStone);
    // One stone to climb back out of the pit.
    Solid(FVector(-630, 560, -PitDeep + 120), FVector(70, 120, 120), PaleStone);
    // A lip where the inlet runs over into the pit.
    Slab(Room, FVector(-740, -360, 14), FVector(60, 34, 10), PaleStone);
    Part(Room, TEXT("M_Ground"), RootComponent)->SetWorldLocation(Middle);

    // The marked floor that holds blocks, below the door.
    FShape Pad;
    for (int32 X = 0; X < 3; ++X) for (int32 Y = -4; Y <= 4; ++Y)
        for (const float Side : {-1.f, 1.f}) { Slab(Pad, FVector(840 + X * 120 + Side * 50, Y * 120, 1), FVector(3, 53, 2), Violet); Slab(Pad, FVector(840 + X * 120, Y * 120 + Side * 50, 1), FVector(53, 3, 2), Violet); }
    Part(Pad, TEXT("M_Glow"), RootComponent)->SetWorldLocation(Middle);

    Part(Doorway(FLinearColor(0.8f, 0.75f, 1, 0.8f)), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Middle + FVector(-HalfLong + 90, 0, 0));
    Part(Doorway(FLinearColor(0.3f, 1, 0.55f, 1)), TEXT("M_Glow"), RootComponent)->SetWorldLocationAndRotation(Middle + FVector(HalfLong - 90, 0, TierHigh), FRotator(0, 180, 0));
    Lamp(Middle + FVector(-1150, 0, 700), FLinearColor(0.82f, 0.8f, 1), 65, 3200);
    Lamp(Middle + FVector(500, 0, 850), FLinearColor(0.75f, 0.7f, 1), 60, 3200);
    Lamp(Middle + FVector(1380, 0, TierHigh + 380), FLinearColor(0.35f, 1, 0.6f), 40, 2200);
    PitLamp = Lamp(Middle, FLinearColor(0.2f, 0.6f, 1), 20, 2200);

    FShape Kerb;
    Turned(Kerb, FVector::ZeroVector, {{0, 235}, {26, 225}, {30, 195}, {2, 185}}, 20, PaleStone);
    Part(Kerb, TEXT("M_Ground"), RootComponent)->SetWorldLocation(Middle + SpringPlace);
    Part(Disc(WaterBlue, 192), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Middle + SpringPlace + FVector(0, 0, 24));
    Part(BowlShape(130), TEXT("M_Ground"), RootComponent)->SetWorldLocation(Middle + InletPlace);
    InletWater = Part(Disc(WaterBlue, 108), TEXT("M_Glow"), RootComponent);
    Seam = Part(Plants::Crystal(410, FLinearColor(1, 0.35f, 0.08f)), TEXT("M_Glow"), RootComponent);
    Seam->SetWorldLocationAndRotation(Middle + FVector(SeamPlace.X, -HalfWide + 5, SeamPlace.Z), FRotator(0, 0, 75));

    const auto Stream = [this] { UStaticMeshComponent* C = Part(Plants::Beam(), TEXT("M_Beam"), RootComponent); if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(0)) M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.1f, 0.5f, 1)); C->SetVisibility(false); return C; };
    for (int32 I = 0; I < Holes; ++I)
    {
        Rims.Add(Part(Rim(68), TEXT("M_Glow"), RootComponent));
        const bool bSide = I == SideHole;
        Rims.Last()->SetWorldLocationAndRotation(Middle + (bSide ? FVector(Plugs[I].X, HalfWide - 1, Plugs[I].Z) : FVector(Plugs[I].X, Plugs[I].Y, -PitDeep + 1)), bSide ? FRotator(0, 0, 90) : FRotator::ZeroRotator);
        Streams.Add(Stream());
        Streams.Last()->SetWorldLocationAndRotation(Middle + (bSide ? FVector(0, HalfWide - 230, Plugs[I].Z - 30) : FVector(Plugs[I].X, Plugs[I].Y, -PitDeep + 90)), bSide ? FRotator(0, 90, 0) : FRotator(-90, 0, 0));
        Streams.Last()->SetWorldScale3D(bSide ? FVector(240, 22, 14) : FVector(95, 16, 16));
    }
    PitWater = Part(Sheet(), TEXT("M_Glow"), RootComponent);
    Raft = Part(RaftShape(), TEXT("M_Ground"), RootComponent);
    RaftBody = Block(Middle + FVector(RaftX, 0, -PitDeep), FVector(RaftHalf, RaftHalf, 20));

    BuildGate(GatePlace(), APlanetWorld::SluiceBasin, TEXT("sluice"), TEXT(""), GateFull, FLinearColor(0.62f, 0.45f, 1, 1));
    // The basin's lip is broken on the side away from its gate, over a square that one block fits.
    const FVector2D Out = (FVector2D(BasinPlace()) - GatePlace()).GetSafeNormal();
    const FVector Below = BasinPlace() + FVector(Out.X, Out.Y, 0) * 215;
    GatePlug = CellOf(FVector(Below.X, Below.Y, 0));
    const FVector G = ABlocks::Middle(GatePlug);
    GatePlug.Z = FMath::RoundToInt32((Planet->HeightAt(G.X, G.Y) + 52) / ABlocks::Up);
    const FVector Foot(G.X, G.Y, ABlocks::Middle(GatePlug).Z - 48), Lip = BasinPlace() + (Foot - BasinPlace()).GetSafeNormal2D() * 120 + FVector(0, 0, 52);
    GateRim = Part(Rim(68), TEXT("M_Glow"), RootComponent);
    GateRim->SetWorldLocation(Foot + FVector(0, 0, 8));
    GateStream = Stream();
    GateStream->SetWorldLocationAndRotation(Lip, (Foot - Lip).Rotation());
    GateStream->SetWorldScale3D(FVector((Foot - Lip).Size(), 11, 11));

    Reset();
    TickWater(0);
    if (FParse::Param(FCommandLine::Get(), TEXT("SluiceTest"))) { TestClock = 0; Planet->Progress.Skills.Append({TEXT("pour"), TEXT("set")}); }
}

void ASluice::Reset()
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    FDeposit& In = All[Inlet];
    In.Label = TEXT("inlet"); In.bBasin = true; In.Wants = TEXT("Water"); In.Full = PitFull; In.Left = 0; In.Kind = Planet->KindNamed(TEXT("Water"));
    In.Place = FTransform(FQuat::Identity, Middle + InletPlace, FVector(1));
    FDeposit& Well = All[Spring];
    Well.Label = TEXT("spring"); Well.Kind = In.Kind; Well.Full = Well.Left = SpringFull; Well.Flow = 3;
    Well.Place = FTransform(FQuat::Identity, Middle + SpringPlace - FVector(0, 0, 70), FVector(1.3f));
    FDeposit& Rock = All[SeamId];
    Rock.Label = TEXT("Emberglass seam"); Rock.Kind = Planet->KindNamed(TEXT("Emberglass")); Rock.Full = Rock.Left = SeamFull; Rock.Flow = 3;
    Rock.Place = FTransform(FQuat::Identity, Middle + SeamPlace - FVector(0, 0, 70), FVector(1));
    bSpilled = bRaised = bThrough = false; WasOpen = SideHole;
}

void ASluice::Enter()
{
    // Blocks left in here last time go back into the pack.
    if (AWanderer* W = Cast<AWanderer>(Player)) Planet->GetBlocks()->ClearIn(*this, Planet->Progress.Pack);
    Reset();
    bInside = true;
    Planet->SetIndoors(true);
    Send(Player, Middle + Entry, 0);
    if (Carl) { Send(Carl, Middle + Entry + FVector(60, -260, 0), 0); Carl->Interrupt(TEXT("You and your friend entered the Sluice and stand on its first ledge.")); }
    Announce(TEXT("Stone holds the water. Water lifts what stone cannot."));
}

void ASluice::Leave()
{
    bInside = false;
    Planet->SetIndoors(false);
    const FVector2D G = GatePlace() - GatePlace().GetSafeNormal() * 560;
    const float Yaw = FVector(-G, 0).Rotation().Yaw;
    Send(Player, FVector(G, Planet->HeightAt(G.X, G.Y) + 120), Yaw);
    if (Carl) { Send(Carl, FVector(G.X + 220, G.Y + 40, Planet->HeightAt(G.X + 220, G.Y + 40) + 120), Yaw); Carl->Interrupt(TEXT("You and your friend are back outside.")); }
}

void ASluice::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!FindPeople()) return;
    if (TestClock >= 0) Test(DeltaSeconds);
    if (!bInside)
    {
        const bool bLeaks = !IsOpen() && GateLeak() > 0;
        Dripping = Planet->AllDeposits()[APlanetWorld::SluiceBasin].Left > 0 ? 0.4f : Dripping - DeltaSeconds;
        if (bLeaks && !bLeakSaid && Dripping > 0 && FVector2D::Distance(FVector2D(Player->GetActorLocation()), GatePlace()) < 1100) { bLeakSaid = true; Announce(TEXT("It all runs out onto the glowing square. A block there would hold it in.")); }
        if (TickGate(bLeaks ? TEXT("This basin is broken: it leaks onto the glowing square.") : TEXT("The leak is stopped."))) { Enter(); return; }
        GateRim->SetVisibility(!IsOpen());
        GateStream->SetVisibility(bLeaks && Dripping > 0);
        return;
    }
    TickWater(DeltaSeconds);
    const FVector P = Player->GetActorLocation() - Middle;
    if (P.X > HalfLong - 210 && FMath::Abs(P.Y) < 170 && P.Z > TierHigh)
    {
        bThrough = true;
        Planet->Progress.Beaten.Add(TEXT("sluice"));
        Announce(TEXT("You came through the Sluice. Stone and water both answer you."));
        Leave();
    }
    else if (P.X < -HalfLong + 210 && FMath::Abs(P.Y) < 170) Leave();
}

void ASluice::TickWater(float DeltaSeconds)
{
    TArray<FDeposit>& All = Planet->DepositsForDungeon();
    All[Spring].Left = FMath::Min(SpringFull, All[Spring].Left + SpringRate * DeltaSeconds);
    All[SeamId].Left = FMath::Min(SeamFull, All[SeamId].Left + SeamFull * DeltaSeconds);
    FDeposit& In = All[Inlet];
    const int32 Open = OpenDrains();
    const bool bWet = In.Left > 0, bSideOpen = !Plugged(SideHole);
    if (Open) In.Left = FMath::Max(0.f, In.Left - DrainRate * DeltaSeconds);
    const bool bSpills = bSideOpen && In.Left >= PitFull * SpillAt;
    if (bSpills)
    {
        In.Left = PitFull * SpillAt;
        if (!bSpilled) { bSpilled = true; Announce(TEXT("The water stops rising. Look where it runs out!")); }
    }
    if (bInside && Open != WasOpen) Announce(Open == 0 ? TEXT("The floor is sealed. Now the pit will hold water.") : Open < WasOpen ? FString::Printf(TEXT("A drain is plugged. %d still open."), Open) : FString(TEXT("A drain is open again.")));
    WasOpen = Open;

    const float Full = Level(), Top = -PitDeep + 8 + (PitDeep - 48) * Full, Time = GetWorld()->GetTimeSeconds();
    for (int32 I = 0; I < Holes; ++I)
    {
        Rims[I]->SetVisibility(!Plugged(I));
        Streams[I]->SetVisibility(I == SideHole ? bSpills : bWet && Open && !Plugged(I));
    }
    Fill(InletWater, Middle + InletPlace, bWet ? 0.8f : 0);
    PitWater->SetVisibility(Full > 0);
    PitWater->SetWorldLocation(Middle + FVector(0, 0, Top));
    PitLamp->SetWorldLocation(Middle + FVector(0, 0, Top + 200));
    PitLamp->SetIntensity(10 + 55 * Full);
    const FVector At = Middle + FVector(RaftX, 0, FMath::Max(Top + 24, -PitDeep + 38.f) + (Full > 0.1f ? FMath::Sin(Time * 1.5f) * 4 : 0));
    Raft->SetWorldLocation(At);
    RaftBody->SetWorldLocation(At - FVector(0, 0, 20));
    Seam->SetWorldScale3D(FVector(0.6f + 0.4f * All[SeamId].Left / SeamFull));
    if (!bRaised && Full >= 1) { bRaised = true; Announce(TEXT("The raft is up.")); }

    if (!bInside) return;
    for (ACharacter* Who : {Player.Get(), Cast<ACharacter>(Carl.Get())})
    {
        if (!Who) continue;
        const FVector P = Who->GetActorLocation() - Middle;
        const float Feet = P.Z - Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        // Wading is fine; once it is knee deep it carries people off.
        if (FMath::Abs(P.X) > PitHalf - 10 || Top < -PitDeep + 60 || Feet > Top - 25) continue;
        Send(Who, Middle + Entry + (Who == Player ? FVector::ZeroVector : FVector(60, -260, 0)), 0);
        if (Who == Player) Announce(TEXT("The water carried your friend back to the ledge."));
    }
}

TSharedRef<FJsonObject> ASluice::Describe() const
{
    const FVector P = Player ? Player->GetActorLocation() - Middle : FVector::ZeroVector;
    const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
    O->SetStringField(TEXT("place"), TEXT("the Sluice"));
    O->SetStringField(TEXT("inscription"), TEXT("Stone holds the water. Water lifts what stone cannot."));
    O->SetNumberField(TEXT("open_drains_in_the_pit_floor"), OpenDrains());
    O->SetStringField(TEXT("hole_in_the_side_wall"), Plugged(SideHole) ? TEXT("plugged") : bSpilled ? TEXT("open: the pit can only fill halfway") : TEXT("not noticed yet"));
    O->SetNumberField(TEXT("water_in_the_pit_percent"), FMath::RoundToInt32(100 * Level()));
    O->SetStringField(TEXT("raft"), Level() > 0.9f ? TEXT("up: your friend can jump across on it") : TEXT("too low"));
    O->SetStringField(TEXT("you_are"), TEXT("on the first ledge, with the spring and the inlet"));
    O->SetStringField(TEXT("friend_is"), P.X > Tier ? TEXT("up by the green door") : P.X > PitHalf ? TEXT("across, on the marked floor below the door, which is 4 blocks up") : P.X < -PitHalf ? TEXT("on the first ledge with you") : P.Z < -200 && Level() < 0.3f ? TEXT("down in the pit") : TEXT("crossing"));
    O->SetStringField(TEXT("event"), Event);
    O->SetNumberField(TEXT("event_id"), EventId);
    return O;
}

/** -SluiceTest plays the player's part with Carl, with the same tools a player has: plugs the leak, fills the gate, plugs the drains, rides the raft, builds up to the door. Logs the outcome and quits. */
void ASluice::Test(float DeltaSeconds)
{
    AWanderer* Walker = Cast<AWanderer>(Player);
    APlayerController* PC = Walker ? Cast<APlayerController>(Walker->GetController()) : nullptr;
    if (!PC) return;
    const float Was = TestClock;
    TestClock += DeltaSeconds;
    static float Entered = -1, Wait = 0;
    static bool bLeakSeen = false, bAsked = false;
    const FVector Here = Player->GetActorLocation(), Eye = Here + FVector(0, 0, 72), P = Here - Middle;
    if (Was < 5 && TestClock >= 5)
    {
        const FVector2D G = GatePlace() - GatePlace().GetSafeNormal() * 650;
        Player->TeleportTo(FVector(G, Planet->HeightAt(G.X, G.Y) + 120), FRotator::ZeroRotator, false, true);
        Planet->Progress.Pack.FindOrAdd(TEXT("Water")) = 400; Planet->Progress.Pack.FindOrAdd(TEXT("Lumenite")) = 60;
        if (Carl) Planet->Progress.Pack.FindOrAdd(TEXT("Rose Quartz")) = 300;
    }
    if (TestClock < 6) return;
    if (bThrough || TestClock > 130)
    {
        UE_LOG(LogSluice, Display, TEXT("TEST %s after %.0f s inside, at %.0f %.0f %.0f, water %.0f%%, drains open %d"), bThrough ? TEXT("CAME THROUGH") : TEXT("FAILED"), TestClock - Entered, P.X, P.Y, P.Z, 100 * Level(), OpenDrains());
        FPlatformMisc::RequestExit(false);
        TestClock = -1;
        return;
    }
    Walker->bAutoMine = false;
    Wait -= DeltaSeconds;
    const auto Go = [&](const FVector& To) { PC->SetControlRotation((To - Here).GetSafeNormal2D().Rotation()); Player->AddMovementInput((To - Here).GetSafeNormal2D()); };
    const auto SetOn = [&](const FVector& Spot) { PC->SetControlRotation((Spot - Eye).Rotation()); if (Wait <= 0) { Wait = 0.8f; Walker->SetBlock(); } };
    const auto Use = [&](int32 Id)
    {
        const FDeposit& D = Planet->AllDeposits()[Id];
        const FVector Aim = D.Place.GetLocation() + FVector(0, 0, 70 * D.Place.GetScale3D().X);
        PC->SetControlRotation((Aim - Eye).Rotation());
        Walker->bAutoMine = true;
    };
    // -SluiceAsk: the player has nothing and only asks, as the owner did.
    static const bool bAsk = FParse::Param(FCommandLine::Get(), TEXT("SluiceAsk"));
    if (bAsk)
    {
        Planet->Progress.Pack.Reset();
        PC->SetControlRotation(FRotator(-10, (FVector(GatePlace(), Here.Z) - Here).Rotation().Yaw, 0));
        if (Was < 7 && TestClock >= 7 && Carl) { Planet->Progress.Pack.FindOrAdd(TEXT("Water")) = 400; Carl->Tell(TEXT("Carl, I really need help getting to this next gate. Can you come look at this for me?")); }
        if (Was < 35 && TestClock >= 35 && !IsOpen() && Carl) Carl->Tell(TEXT("Filling up the basin doesn't work. It never fills."));
        if (!IsOpen() && TestClock < 75) return;
        UE_LOG(LogSluice, Display, TEXT("TEST ASKED: gate %s %.0f s after asking"), IsOpen() ? TEXT("OPEN") : TEXT("STILL SHUT"), TestClock - 7);
        FPlatformMisc::RequestExit(false); TestClock = -1;
        return;
    }
    if (!bInside)
    {
        if (IsOpen()) { Go(FVector(GatePlace(), Here.Z)); return; }
        if (TestClock < 11) { Use(APlanetWorld::SluiceBasin); return; }
        if (!bLeakSeen) { bLeakSeen = true; UE_LOG(LogSluice, Display, TEXT("TEST poured 5 s into the broken basin, it holds %.0f"), Planet->AllDeposits()[APlanetWorld::SluiceBasin].Left); }
        if (GateLeak() > 0) SetOn(ABlocks::Middle(GatePlug) - FVector(0, 0, 45)); else Use(APlanetWorld::SluiceBasin);
        return;
    }
    if (Entered < 0) Entered = TestClock;
    if (Was < Entered + 3 && TestClock >= Entered + 3 && Carl) Carl->Tell(TEXT("Carl, I'll go down and plug the drains. Can you plug the one closest to where I'm looking, and then pour water in?"));
    if (TestClock < Entered + 6) { PC->SetControlRotation(FRotator(-35, 0, 0)); return; }
    const bool bGround = Player->GetCharacterMovement()->IsMovingOnGround();
    const auto Leap = [&] { if (bGround) Player->LaunchCharacter(FVector(0, 0, 620), false, true); };
    const float Blocks = Planet->Progress.Pack.FindRef(TEXT("Lumenite")) + Planet->Progress.Pack.FindRef(TEXT("Emberglass"));
    if (P.X > Tier) { Go(Middle + FVector(HalfLong, 0, 0)); return; }
    if (P.X > PitHalf)
    {
        // Two blocks at the wall, then up and over.
        const FVector Near = Middle + FVector(1080, 0, 0);
        const bool bOne = Planet->GetBlocks()->Has(CellOf(Near + FVector(0, 0, 60))), bTwo = Planet->GetBlocks()->Has(CellOf(Near + FVector(0, 0, 180)));
        if (!bTwo && Blocks < 20) Use(SeamId);
        else if (!bTwo && P.X > 860) Go(Middle + FVector(760, P.Y, 0));
        else if (!bOne) SetOn(Near);
        else if (!bTwo) SetOn(Near + FVector(0, 0, 119));
        else { Go(Middle + FVector(1500, 0, 0)); if (P.X > 880 || FMath::Abs(Player->GetVelocity().X) < 100) Leap(); }
        return;
    }
    if (bRaised && Level() > 0.9f)
    {
        if (P.X < -PitHalf && FMath::Abs(P.Y) > 40 && P.X > -900) Go(Middle + FVector(-1000, 0, 0));
        else if (P.X < -PitHalf && FMath::Abs(P.Y) > 40) Go(Middle + FVector(P.X, 0, 0));
        else { Go(Middle + FVector(HalfLong, 0, 0)); if ((P.X > -PitHalf - 60 && P.X < -PitHalf + 20) || P.X > RaftX + 110) Leap(); }
        return;
    }
    if (OpenDrains() && !(P.X < -PitHalf && Level() > 0.1f))
    {
        int32 Best = 0; float Close = MAX_flt;
        for (int32 I = 0; I < SideHole; ++I) if (const float D = FVector::Dist(Here, Middle + Plugs[I]); !Plugged(I) && D < Close) { Close = D; Best = I; }
        const FVector Hole = Middle + FVector(Plugs[Best].X, Plugs[Best].Y, -PitDeep);
        if (P.Z > -200) Go(Middle + FVector(-300, 200, 0));
        else if (Blocks < 20) { if (FVector::Dist(Here, Middle + SeamPlace) > 900) Go(Middle + SeamPlace); else Use(SeamId); }
        else if (FVector::Dist2D(Here, Hole) > 450) Go(Hole); else if (FVector::Dist2D(Here, Hole) < 170) Go(Here * 2 - Hole); else SetOn(Hole);
        return;
    }
    if (P.X > -PitHalf)
    {
        // Out by the stone in the corner, unless the water is quicker.
        if (FMath::Abs(P.Y - 560) > 60) Go(Middle + FVector(P.X, 560, 0)); else { Go(Middle + FVector(-1000, 560, 0)); if (P.X < -480) Leap(); }
        return;
    }
    if (bSpilled && !Plugged(SideHole))
    {
        if (Blocks < 20) { Planet->Progress.Pack.FindOrAdd(TEXT("Lumenite")) += 20; UE_LOG(LogSluice, Display, TEXT("TEST had to be given a block")); }
        const FVector From = Middle + FVector(-770, 500, 0);
        if (FVector::Dist2D(Here, From) > 60) Go(From); else SetOn(Middle + FVector(0, HalfWide - 2, Plugs[SideHole].Z));
        return;
    }
    if (!bAsked && !OpenDrains() && Level() < 0.05f && TestClock > Entered + 25) { bAsked = true; if (Carl) Carl->Tell(TEXT("The drains are plugged. Pour the water, Carl!")); }
    // Helps with the pouring.
    static bool bFilling = false;
    const float Has = Planet->Progress.Pack.FindRef(TEXT("Water"));
    if (Has < 1) bFilling = true; else if (Has > 200) bFilling = false;
    const int32 Id = bFilling ? Spring : Inlet;
    if (const FVector To = Planet->AllDeposits()[Id].Place.GetLocation(); FVector::Dist2D(Here, To) > 600) Go(To); else Use(Id);
}
