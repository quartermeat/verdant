#include "BellYard.h"
#include "Blocks.h"
#include "Companion.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "HallShapes.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PlanetWorld.h"
#include "Sound/SoundWaveProcedural.h"

DEFINE_LOG_CATEGORY_STATIC(LogBellYard, Log, All);

namespace BellYard
{
    using namespace HallShapes;
    // Floor is 60 cm below the first grid layer. The low shelf meets the riding stone at full height.
    const FVector Floor(48000, 0, 200060);
    const FIntVector Ride(397, 0, 5003), Beam(406, 0, 5006), Brace(406, 1, 5006);
    const FVector YardEntry(-1050, 0, 100), Basin(360, 420, 0), Vent(-650, -410, 0), Well(360, -420, 0), Seam(870, 440, 0);
    constexpr int32 Gas = APlanetWorld::BellStart, WaterId = Gas + 1, StoneId = Gas + 2, Lock = Gas + 3;
    constexpr float Rise = 240;
    const FLinearColor YardGold(1, 0.55f, 0.15f, 0.5f), Blue(0.08f, 0.6f, 1, 0.45f), Lilac(0.65f, 0.3f, 1, 0.5f);

    FShape Bronze()
    {
        FShape S;
        Turned(S, FVector::ZeroVector, {{0, 84}, {8, 90}, {20, 77}, {47, 60}, {115, 50}, {138, 32}, {142, 9}, {220, 8}}, 24, FLinearColor(0.65f, 0.28f, 0.06f, 0.12f));
        Turned(S, FVector::ZeroVector, {{-36, 1}, {-26, 15}, {-10, 12}, {0, 5}, {90, 5}}, 12, YardGold);
        Turned(S, FVector::ZeroVector, {{22, 77}, {28, 73}}, 24, YardGold);
        return S;
    }
}

ABellYard::ABellYard()
{
    FirstId = BellYard::Gas;
    EndId = BellYard::Lock + 1;
}

bool ABellYard::Holds(const FVector& P) const
{
    const FVector D = (P - BellYard::Floor).GetAbs();
    return D.X < 1800 && D.Y < 1200 && D.Z < 3000;
}

FVector ABellYard::Clamp(const FVector& P) const
{
    const FVector D = P - BellYard::Floor;
    return BellYard::Floor + FVector(FMath::Clamp(D.X, -1250., 1250.), FMath::Clamp(D.Y, -590., 590.), 95);
}

int32 ABellYard::SpringFor(int32 BasinId) const { return BasinId == BellYard::Lock ? BellYard::WaterId : INDEX_NONE; }
int32 ABellYard::NextPour(int32 Current) const { return bDone ? INDEX_NONE : Current; }
FString ABellYard::WaitToPour() const { return bDone || bSupported ? FString() : TEXT("Raise the bronze lintel, then set a support on the gold square."); }

bool ABellYard::AllowsBlock(const FIntVector& Cell) const { return bInside && bBeamUp && !bSupported && Cell == BellYard::Brace; }

bool ABellYard::SnapBlock(const FVector& P, FIntVector& Cell) const
{
    if (!AllowsBlock(BellYard::Brace) || FVector::Dist(P, ABlocks::Middle(BellYard::Brace)) > 260) return false;
    Cell = BellYard::Brace;
    return true;
}

TArray<FIntVector> ABellYard::PlanBlocks(const FString&, const FVector&) const
{
    return AllowsBlock(BellYard::Brace) ? TArray<FIntVector>{BellYard::Brace} : TArray<FIntVector>{};
}

void ABellYard::BeginPlay()
{
    Super::BeginPlay();
    using namespace BellYard;
    using namespace HallShapes;
    BuildGate(GatePlace(), APlanetWorld::BellBasin, TEXT("bell"), TEXT("Water"), 30, YardGold);
    const FVector2D G = GatePlace();
    const FVector Outside(G, Planet->HeightAt(G.X, G.Y));
    Part(Bronze(), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Outside + FVector(G.GetSafeNormal() * 220, 305));

    FShape Room;
    const auto Solid = [&](FVector P, FVector Half, FLinearColor Color)
    {
        Slab(Room, P, Half, Color);
        Block(Floor + P, Half);
    };
    Solid(FVector(0, 0, -60), FVector(1400, 720, 60), Stone);
    Solid(FVector(0, 0, 1310), FVector(1500, 820, 60), DarkStone);
    for (const float Side : {-1.f, 1.f})
    {
        Solid(FVector(0, Side * 770, 625), FVector(1500, 50, 625), DarkStone);
        Solid(FVector(Side * 1450, 0, 625), FVector(50, 720, 625), DarkStone);
        for (int32 I = -2; I <= 2; ++I)
            Turned(Room, FVector(I * 570, Side * 710, 0), {{0, 80}, {50, 75}, {85, 52}, {1100, 39}, {1250, 100}}, 10, PaleStone);
    }
    Solid(FVector(-360, 262, 180), FVector(175, 195, 180), PaleStone);
    Solid(FVector(720, -120, 60), FVector(60), PaleStone);
    Solid(FVector(720, 120, 60), FVector(60), PaleStone);
    Slab(Room, FVector(-360, -120, 615), FVector(18, 125, 20), PaleStone);
    Slab(Room, FVector(-360, -225, 300), FVector(18, 18, 300), Stone);
    Part(Room, TEXT("M_Ground"), RootComponent)->SetWorldLocation(Floor);
    Bell = Part(Bronze(), TEXT("M_Glow"), RootComponent);
    Bell->SetWorldLocation(Floor + FVector(-360, -70, 396));
    Part(Doorway(Lilac), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Floor + FVector(-1320, 0, 0));
    ExitDoor = Part(Doorway(FLinearColor(0.2f, 1, 0.5f, 1)), TEXT("M_Glow"), RootComponent);
    ExitDoor->SetWorldLocationAndRotation(Floor + FVector(1320, 0, 0), FRotator(0, 180, 0));
    Lamp(Floor + FVector(-630, 0, 760), FLinearColor(0.82f, 0.72f, 1), 78, 2650);
    Lamp(Floor + FVector(710, 0, 660), FLinearColor(1, 0.77f, 0.54f), 82, 2650);

    FShape Mark;
    for (const float Side : {-1.f, 1.f})
    {
        Slab(Mark, FVector(Side * 65, 0, 2), FVector(5, 70, 3), YardGold);
        Slab(Mark, FVector(0, Side * 65, 2), FVector(70, 5, 3), YardGold);
    }
    Part(Mark, TEXT("M_Glow"), RootComponent)->SetWorldLocation(Floor + FVector(-360, 0, 0));
    Socket = Part(Mark, TEXT("M_Glow"), RootComponent);
    Socket->SetWorldLocation(Floor + FVector(720, 120, 120));
    Part(BowlShape(115), TEXT("M_Ground"), RootComponent)->SetWorldLocation(Floor + Basin);
    Water = Part(Disc(Blue, 100), TEXT("M_Glow"), RootComponent);
    Part(Disc(Lilac, 95), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Floor + Vent + FVector(0, 0, 4));
    Part(Disc(Blue, 115), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Floor + Well + FVector(0, 0, 4));
    Part(Plants::Crystal(77, YardGold), TEXT("M_Glow"), RootComponent)->SetWorldLocation(Floor + Seam);

    auto& All = Planet->DepositsForDungeon();
    const auto Source = [&](int32 Id, const TCHAR* Label, const TCHAR* Kind, FVector P)
    {
        FDeposit& D = All[Id];
        D.Label = Label; D.Kind = Planet->KindNamed(Kind); D.Full = D.Left = 300; D.Flow = 3;
        D.Place = FTransform(FQuat::Identity, Floor + P - FVector(0, 0, 45));
    };
    Source(Gas, TEXT("violet Aether vent"), TEXT("Aether"), Vent);
    Source(WaterId, TEXT("blue spring"), TEXT("Water"), Well);
    Source(StoneId, TEXT("Emberglass seam"), TEXT("Emberglass"), Seam);
    FDeposit& Bowl = All[Lock];
    Bowl.Label = TEXT("arch basin"); Bowl.Kind = Planet->KindNamed(TEXT("Water")); Bowl.Wants = TEXT("Water");
    Bowl.Full = 45; Bowl.bLocked = Bowl.bBasin = true;
    Bowl.Place = FTransform(FQuat::Identity, Floor + Basin);
    if (FParse::Param(FCommandLine::Get(), TEXT("BellTest")))
    {
        TestClock = 0;
        Planet->Progress.Skills.Append({TEXT("pour"), TEXT("set"), TEXT("lift")});
    }
}

void ABellYard::Chime(float Volume)
{
    Echo = 2;
    if (Chiming) Chiming->Stop();
    // One struck bell, with inharmonic partials and a short bright attack.
    constexpr int32 Rate = 24000;
    TArray<int16> Samples;
    Samples.Reserve(Rate * 2);
    for (int32 I = 0; I < Rate * 2; ++I)
    {
        const float T = float(I) / Rate;
        const float Tone = FMath::Sin(T * 1540) + 0.55f * FMath::Sin(T * 3100) + 0.4f * FMath::Exp(-6 * T) * FMath::Sin(T * 4070);
        Samples.Add(int16(12500 * Tone * FMath::Exp(-3 * T)));
    }
    USoundWaveProcedural* Sound = NewObject<USoundWaveProcedural>(this);
    Sound->NumChannels = 1; Sound->SetSampleRate(Rate); Sound->Duration = 2;
    Sound->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()), Samples.Num() * sizeof(int16));
    Chiming = UGameplayStatics::CreateSound2D(this, Sound, Volume);
    if (Chiming) Chiming->Play();
}

void ABellYard::Enter()
{
    using namespace BellYard;
    ABlocks* Blocks = Planet->GetBlocks();
    Blocks->ClearIn(*this, Planet->Progress.Pack);
    Blocks->Fixture({TEXT("Lumenite"), Ride}, Rise, false);
    bInside = true;
    bRung = bHigh = bPlayerRode = bCarlRode = bBeamUp = bSupported = bDone = false;
    FDeposit& Bowl = Planet->DepositsForDungeon()[Lock];
    Bowl.Left = 0; Bowl.bLocked = true;
    ExitDoor->SetVisibility(false);
    Socket->SetVisibility(false);
    Planet->SetIndoors(true);
    Send(Player, Floor + YardEntry, 0);
    if (Carl)
    {
        Send(Carl, Floor + YardEntry + FVector(60, 230, 0), 0);
        Carl->Interrupt(TEXT("The Bell Yard. Lift the blue block, trade rides, then raise a little arch."));
    }
    Announce(Hint());
}

void ABellYard::Leave()
{
    bInside = false;
    Planet->SetIndoors(false);
    const FVector2D G = GatePlace() - GatePlace().GetSafeNormal() * 540;
    const float Yaw = FVector(-G, 0).Rotation().Yaw;
    Send(Player, FVector(G, Planet->HeightAt(G.X, G.Y) + 120), Yaw);
    if (Carl)
    {
        Send(Carl, FVector(G.X + 220, G.Y, Planet->HeightAt(G.X + 220, G.Y) + 120), Yaw);
        Carl->Interrupt(bDone ? TEXT("You both rode the stone and seated the arch in the Bell Yard.") : TEXT("Back in the ring. You can try the Bell Yard again."));
    }
    Planet->GetBlocks()->ClearIn(*this, Planet->Progress.Pack);
}

bool ABellYard::BoardCarl() const
{
    if (!bInside || !Carl) return false;
    const ABlocks* Blocks = Planet->GetBlocks();
    const int32 I = Blocks->IndexOf(BellYard::Ride);
    if (I == INDEX_NONE) return false;
    const FVector Top = Blocks->Where(I) + FVector(0, 0, 63 + Carl->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    Carl->GetCharacterMovement()->StopMovementImmediately();
    return Carl->TeleportTo(Top, FRotator(0, 90, 0), false, true);
}

bool ABellYard::Riding(const ACharacter* Who) const
{
    if (!bInside || !Who) return false;
    const ABlocks* Blocks = Planet->GetBlocks();
    const int32 I = Blocks->IndexOf(BellYard::Ride);
    return I != INDEX_NONE && Blocks->Under(Who) == I;
}

int32 ABellYard::LessonBlock() const
{
    if (!bInside || bBeamUp) return INDEX_NONE;
    return Planet->GetBlocks()->IndexOf(bPlayerRode && bCarlRode ? BellYard::Beam : BellYard::Ride);
}

FString ABellYard::Hint() const
{
    if (bDone) return TEXT("The arch stands! Walk through the green door to the ring.");
    if (!bRung) return TEXT("Lift the blue stone to ring the bell. The violet vent gives gas. The purple door leads back.");
    if (!bPlayerRode) return TEXT("Jump on the blue block when it settles. Say 'Carl, lift me' and step onto the shelf.");
    if (!bCarlRode) return TEXT("Trade places. Ask Carl to ride the block, then lift it with him aboard.");
    if (!bBeamUp) return TEXT("Lift the long amber beam. It catches at the top.");
    if (!bSupported) return TEXT("Set a support on the gold square beneath the beam. The orange seam gives stone.");
    return TEXT("Pour water from the blue spring into the arch basin.");
}

void ABellYard::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!FindPeople() || !Planet->GetBlocks()) return;
    using namespace BellYard;
    if (TestClock >= 0) Test(DeltaSeconds);
    ABlocks* Blocks = Planet->GetBlocks();
    if (Echo > 0)
    {
        Echo = FMath::Max(0.f, Echo - DeltaSeconds);
        Bell->SetWorldRotation(FRotator(0, 0, 6 * Echo * FMath::Sin(Echo * 11)));
        if (Echo <= 0 && Chiming) { Chiming->Stop(); Chiming = nullptr; }
    }
    if (!bInside)
    {
        const bool bNear = FVector::Dist2D(Player->GetActorLocation(), FVector(GatePlace(), 0)) < 1000 && !At(GetWorld(), Player->GetActorLocation());
        bool bRaised = false;
        if (bNear)
        {
            for (int32 I = 0; I < Blocks->Num(); ++I)
                if (FVector::Dist2D(Blocks->Where(I), FVector(GatePlace(), 0)) < 1200 && Blocks->Where(I).Z > ABlocks::Middle(Blocks->CellAt(I)).Z + 20) { bRaised = true; break; }
            if (bRaised && !bOutsideLift) Chime(0.18f);
        }
        bOutsideLift = bRaised;
        const bool bReady = Planet->CanLift() && Planet->CanSet() && Planet->CanPour();
        const bool bEnter = TickGate(TEXT("The Bell Yard takes water."));
        if (!bReady && bNear && !bNearGate) Announce(TEXT("The Bell Yard needs Pour, Set and Lift. The Drift gives Lift."));
        bNearGate = bNear;
        if (bEnter && bReady) Enter();
        return;
    }

    const FVector D = Player->GetActorLocation() - Floor;
    if ((D.X < -1210 || (bDone && D.X > 1210)) && FMath::Abs(D.Y) < 165) { Leave(); return; }
    for (ACharacter* Who : {Player.Get(), Cast<ACharacter>(Carl.Get())})
        if (Who && Who->GetActorLocation().Z < Floor.Z - 80) Send(Who, Floor + YardEntry, 0);

    auto& All = Planet->DepositsForDungeon();
    for (const int32 Id : {Gas, WaterId, StoneId}) All[Id].Left = FMath::Min(All[Id].Full, All[Id].Left + 150 * DeltaSeconds);
    const FString Was = Hint();
    const int32 I = Blocks->IndexOf(Ride);
    if (I == INDEX_NONE) { Leave(); return; }
    const bool bUp = Blocks->Where(I).Z >= ABlocks::Middle(Ride).Z + Rise - 1;
    if (bUp && !bHigh)
    {
        bRung = true;
        Chime(0.6f);
        bPlayerRode |= Riding(Player);
        bCarlRode |= Riding(Carl);
    }
    bHigh = bUp;
    if (bPlayerRode && bCarlRode && !Blocks->Has(Beam))
    {
        Blocks->Fixture({TEXT("Emberglass"), Beam}, 120, true, 180);
    }
    if (const int32 J = Blocks->IndexOf(Beam); J != INDEX_NONE)
        bBeamUp = Blocks->Where(J).Z >= ABlocks::Middle(Beam).Z + 120;
    if (bBeamUp && !bSupported) Blocks->Fixture({TEXT("Lumenite"), FIntVector(406, -1, 5006)}, 0, true);
    bSupported = Blocks->Has(Brace);
    Socket->SetVisibility(bBeamUp && !bSupported);
    FDeposit& Bowl = All[Lock];
    Bowl.bLocked = !bSupported || bDone;
    HallShapes::Fill(Water, Floor + Basin, Bowl.Left / Bowl.Full);
    if (!bDone && bSupported && Bowl.Left >= Bowl.Full)
    {
        bDone = true;
        Planet->Progress.Beaten.Add(TEXT("bell"));
        ExitDoor->SetVisibility(true);
        Chime(0.8f);
    }
    if (Was != Hint()) Announce(Hint());
}

TSharedRef<FJsonObject> ABellYard::Describe() const
{
    auto O = MakeShared<FJsonObject>();
    O->SetStringField(TEXT("name"), TEXT("bell"));
    O->SetStringField(TEXT("place"), TEXT("Bell Yard"));
    O->SetStringField(TEXT("hint"), Hint());
    O->SetBoolField(TEXT("rung"), bRung);
    O->SetBoolField(TEXT("player_rode"), bPlayerRode);
    O->SetBoolField(TEXT("carl_rode"), bCarlRode);
    O->SetBoolField(TEXT("player_aboard"), Riding(Player));
    O->SetBoolField(TEXT("carl_aboard"), Riding(Carl));
    O->SetBoolField(TEXT("beam_up"), bBeamUp);
    O->SetBoolField(TEXT("supported"), bSupported);
    O->SetBoolField(TEXT("complete"), bDone);
    O->SetStringField(TEXT("event"), Event);
    O->SetNumberField(TEXT("event_id"), EventId);
    return O;
}

// -BellTest uses real character bases and tool operations, without depending on model timing.
void ABellYard::Test(float DeltaSeconds)
{
    using namespace BellYard;
    TestClock += DeltaSeconds;
    if (TestClock < 2 || !Carl) return;
    StepTime += DeltaSeconds;
    auto& Pack = Planet->Progress.Pack;
    ABlocks* Blocks = Planet->GetBlocks();
    const auto Next = [&] { ++TestStep; StepTime = 0; };
    const auto Gather = [&](int32 Id)
    {
        const FDeposit& D = Planet->AllDeposits()[Id];
        FMineTarget Target;
        Target.Deposit = Id; Target.Kind = D.Kind;
        Pack.FindOrAdd(Planet->Kind(D.Kind).Name) += Planet->Mine(Target, DeltaSeconds);
    };
    const auto Raise = [&](const FIntVector& Cell)
    {
        const int32 I = Blocks->IndexOf(Cell);
        if (I != INDEX_NONE && Planet->SpendGas(Pack, DeltaSeconds) != INDEX_NONE) Blocks->Lift(I, DeltaSeconds);
    };
    const FVector2D G = GatePlace();
    const auto WalkIn = [&] { Send(Player, FVector(G, Planet->HeightAt(G.X, G.Y) + 110), 0); };
    if (TestClock > 65)
    {
        UE_LOG(LogBellYard, Error, TEXT("TEST BELL FAIL step %d: %s"), TestStep, *Hint());
        TestClock = -1;
        FPlatformMisc::RequestExit(false);
        return;
    }
    switch (TestStep)
    {
        case 0:
            Pack.Reset();
            Pack.Add(TEXT("Water"), 30);
            Planet->Pour(Pack, APlanetWorld::BellBasin, 1);
            WalkIn();
            Next();
            break;
        case 1:
            if (!bInside) break;
            if (Planet->SpendGas(Pack, DeltaSeconds) != INDEX_NONE || AllowsBlock(Brace)) break;
            Next();
            break;
        case 2:
            Gather(Gas);
            if (Pack.FindRef(TEXT("Aether")) >= 80) Next();
            break;
        case 3:
            if (!bRung) Raise(Ride);
            else Next();
            break;
        case 4:
            if (Blocks->Where(Blocks->IndexOf(Ride)).Z > ABlocks::Middle(Ride).Z + 1) break;
            Send(Player, ABlocks::Middle(Ride) + FVector(0, 0, 65 + Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), 90);
            Next();
            break;
        case 5:
            if (StepTime < 0.6f) break;
            if (!bPlayerRode) Raise(Ride);
            else { Send(Player, Floor + FVector(-360, 250, 460), 0); Next(); }
            break;
        case 6:
            if (Blocks->Where(Blocks->IndexOf(Ride)).Z <= ABlocks::Middle(Ride).Z + 1 && BoardCarl()) Next();
            break;
        case 7:
            if (StepTime < 0.6f) break;
            if (!bCarlRode) Raise(Ride);
            else { Send(Carl, Floor + YardEntry, 0); Next(); }
            break;
        case 8:
            if (!bBeamUp) Raise(Beam);
            else Next();
            break;
        case 9:
            if (Pack.FindRef(TEXT("Emberglass")) < 20) Gather(StoneId);
            else if (StepTime > ABlocks::HangSeconds + 1 && bBeamUp)
            {
                const FVector Eye = Floor + FVector(350, 120, 190);
                if (Blocks->SetAt(Eye, (ABlocks::Middle(Brace) - FVector(0, 0, 60) - Eye).GetSafeNormal(), Player, Pack).IsEmpty()) Next();
            }
            break;
        case 10:
            if (bDone) { Send(Player, Floor + FVector(1300, 0, 95), 0); Next(); }
            else if (Pack.FindRef(TEXT("Water")) < 1) Gather(WaterId);
            else Planet->Pour(Pack, Lock, DeltaSeconds);
            break;
        case 11:
            if (!bInside && !Blocks->Has(Beam) && !Blocks->Has(Brace) && Planet->Progress.Beaten.Contains(TEXT("bell"))) { WalkIn(); Next(); }
            break;
        case 12:
            if (bInside && !bRung && !bDone && !Blocks->Has(Beam)) { Send(Player, Floor + FVector(-1300, 0, 95), 0); Next(); }
            break;
        case 13:
            if (bInside || Blocks->Has(Ride) || !Planet->Progress.Beaten.Contains(TEXT("bell"))) break;
            UE_LOG(LogBellYard, Display, TEXT("TEST BELL PASS COMPLETE: gate, depleted gas, ring, settle, rides, catch, support, water, exit, replay"));
            TestClock = -1;
            FPlatformMisc::RequestExit(false);
            break;
    }
}
