#include "Stonehenge.h"
#include "Blocks.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HallShapes.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PlanetWorld.h"

DEFINE_LOG_CATEGORY_STATIC(LogRing, Log, All);

namespace Ring
{
    const TCHAR* Names[] = {TEXT("Water"), TEXT("Garden"), TEXT("Wind"), TEXT("Stonehenge")};
    const TCHAR* Keys[] = {TEXT("arch_water"), TEXT("arch_garden"), TEXT("arch_wind")};
    const TCHAR* Supply[] = {TEXT("Water"), TEXT("Lumenite"), TEXT("Aether")};
    const FLinearColor Colors[] = {{0.08f, 0.62f, 1, 0.42f}, {0.4f, 0.95f, 0.25f, 0.4f}, {0.78f, 0.39f, 1, 0.55f}};
    const FLinearColor Gold(1, 0.64f, 0.16f, 0.8f);
    constexpr int32 Pieces = 8;
    constexpr float Rise = 1.6f;
}

AStonehenge::AStonehenge()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

UStaticMeshComponent* AStonehenge::Part(const FShape& Shape, FVector Where, float Yaw)
{
    UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
    Mesh->SetupAttachment(RootComponent);
    Mesh->SetStaticMesh(Shape.Build(this));
    Mesh->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Verdant/M_Glow.M_Glow")));
    // No new blocking volumes on top of players, old buildings, or the path to a gate.
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->RegisterComponent();
    Mesh->SetWorldLocationAndRotation(Where, FRotator(0, Yaw, 0));
    return Mesh;
}

void AStonehenge::BeginPlay()
{
    Super::BeginPlay();
    Planet = Cast<APlanetWorld>(UGameplayStatics::GetActorOfClass(this, APlanetWorld::StaticClass()));
    if (!Planet) { SetActorTickEnabled(false); return; }
    while (Current < 3 && Planet->Progress.Beaten.Contains(Ring::Keys[Current])) ++Current;
    if (Current == 3) Planet->Progress.Beaten.Add(TEXT("stonehenge"));
    if (FParse::Param(FCommandLine::Get(), TEXT("RingTest")))
    {
        TestClock = 0;
        Planet->Progress.Skills.Append({TEXT("lift"), TEXT("set"), TEXT("pour")});
    }

    // Frame the planet at spawn where possible. Rotate the whole layout together around existing builds.
    float Start = 28;
    int32 Best = MAX_int32;
    for (int32 K = 0; K < 24 && Best; ++K)
    {
        const float Trial = 28 + K * 5;
        int32 Hits = 0;
        for (const FBlock& B : Planet->Progress.Blocks)
            for (int32 I = 0; I < 3; ++I)
            {
                const float Yaw = Trial + 120 * I;
                const FVector P = FRotator(0, Yaw, 0).UnrotateVector(ABlocks::Middle(B.Cell));
                if ((P.X > 320 && P.X < 870 && FMath::Abs(P.Y) < 410) ||
                    FVector::Dist2D(P, HallShapes::Round(60, 580, 0)) < 210) ++Hits;
            }
        if (Hits < Best) { Start = Trial; Best = Hits; }
    }
    for (int32 I = 0; I < 3; ++I) Build(I, Start + 120 * I);
    FShape Rune, Sky;
    HallShapes::Turned(Rune, FVector::ZeroVector, {{-25, 1}, {7, 17}, {24, 1}}, 5, Ring::Gold);
    Marker = Part(Rune, FVector::ZeroVector);
    for (int32 I = 0; I < 96; ++I)
    {
        const FVector P = HallShapes::Round(I * 137.5f, 280 + (I % 11) * 44, (I % 16) * 50);
        HallShapes::Turned(Sky, P, {{-16, 1}, {0, 6}, {19, 1}}, 4, I % 4 ? Ring::Colors[I % 3] : Ring::Gold);
    }
    Stars = Part(Sky, FVector::ZeroVector);
    FShape Wind;
    for (int32 I = 0; I < 7; ++I)
    {
        const float H = 105 + I * 32;
        Wind.Tube({FVector(10, 360, H), FVector(-42, 210, H + 27), FVector(-5, 90, H - 5), FVector(40, -80, H + 14)}, {1, 5, 3, 1}, 5, Ring::Colors[2], 0);
    }
    Gust = Part(Wind, Arches[2].Foot, Arches[2].Yaw);
    Show(0);
}

void AStonehenge::Build(int32 I, float Angle)
{
    using namespace HallShapes;
    FArch& A = Arches[I];
    A.Yaw = Angle;
    const auto Ground = [&](FVector P) { P.Z = Planet->HeightAt(P.X, P.Y); return P; };
    A.Foot = Ground(Round(Angle, 700, 0));
    const FRotator Facing(0, Angle, 0);
    A.Bowl = Ground(A.Foot + Facing.RotateVector(FVector(-210, -145, 0))) + FVector(0, 0, 18);
    A.Socket = A.Foot + Facing.RotateVector(FVector(0, 215, 0));
    const FLinearColor Tint = Ring::Colors[I];
    FShape Pier, Beam, Brace, Roots, Crown;
    Turned(Pier, FVector(0, -215, 0), {{-90, 88}, {55, 80}, {90, 62}, {415, 51}, {440, 84}, {450, 1}}, 7, PaleStone);
    Turned(Pier, FVector(0, 215, 0), {{-90, 90}, {30, 84}, {31, 1}}, 7, Stone);
    Turned(Brace, FVector::ZeroVector, {{25, 75}, {105, 53}, {405, 62}, {438, 85}, {444, 1}}, 7, PaleStone);
    Slab(Beam, FVector::ZeroVector, FVector(67, 310, 44), Stone);
    Slab(Beam, FVector(0, 0, 50), FVector(53, 249, 10), PaleStone);
    for (float Side : {-1.f, 1.f})
    {
        Slab(Beam, FVector(Side * 68, 0, -7), FVector(3, 290, 4), Tint);
        for (int32 K = -I; K <= I; ++K)
            Slab(Beam, FVector(Side * 70, K * 34, 0), FVector(5, 9, 29), Ring::Gold);
    }
    for (int32 J = 0; J < 5; ++J)
    {
        const float Yaw = J * 72;
        Roots.Tube({Round(Yaw, 150, -8), Round(Yaw, 90, 32), Round(Yaw + 35, 73, 76), Round(Yaw + 60, 66, 125)}, {15, 12, 10, 1}, 5, Ring::Colors[1], 0);
        Turned(Crown, FVector(0, (J - 2) * 68, 0), {{0, 1}, {32, 26}, {100.f - 20 * FMath::Abs(J - 2), 1}}, 5, Tint);
    }
    Part(Pier, A.Foot, Angle);
    A.Beam = Part(Beam, A.Foot, Angle);
    A.Brace = Part(Brace, A.Socket, Angle);
    A.Roots = Part(Roots, A.Socket, Angle);
    A.Crown = Part(Crown, A.Foot + FVector(0, 0, 552), Angle);
    Part(BowlShape(96), A.Bowl);
    A.Pool = Part(Disc(Ring::Colors[0], 83), A.Bowl);
    FDeposit& Basin = Planet->DepositsForDungeon()[APlanetWorld::RingStart + I];
    Basin.Place = FTransform(FQuat::Identity, A.Bowl, FVector(0.86));
    Basin.Label = FString(Ring::Names[I]) + TEXT(" arch spillway");
    Basin.bBasin = true; Basin.Wants = TEXT("Water"); Basin.Full = 30;
    Basin.Left = I < Current ? Basin.Full : 0;
    Basin.bLocked = true;

    FDeposit& Source = Planet->DepositsForDungeon()[APlanetWorld::RingStart + 3 + I];
    const FVector Spring = Ground(Round(Angle + 60, 580, 0));
    Source.Place = FTransform(FQuat::Identity, Spring, FVector(0.78));
    Source.Label = FString(TEXT("Ring ")) + Ring::Supply[I];
    Source.Flow = 3; Source.Left = Source.Full = 100;
    Source.Kind = Planet->KindNamed(Ring::Supply[I]);
    const auto Color = Planet->Kind(Source.Kind).Color;
    A.Spring = Part(I == 0 ? Plants::Pool(13, Color) : I == 1 ? Plants::Crystal(17, Color) : Plants::Vent(21, Color), Spring);
    A.Spring->SetWorldScale3D(FVector(0.78));

    FShape Banks;
    for (int32 J = 0; J < Ring::Pieces; ++J)
    {
        FShape Stream;
        const float Start = Angle + (J * 120.f / Ring::Pieces) - 16;
        TArray<FVector> Spine;
        for (int32 K = 0; K <= 3; ++K) Spine.Add(Ground(Round(Start + K * 5, 510, 0)) + FVector(0, 0, 7));
        Banks.Tube(Spine, {34, 34, 34, 34}, 8, DarkStone, 0);
        for (FVector& P : Spine) P.Z += 15;
        Stream.Tube(Spine, {24, 24, 24, 24}, 8, Ring::Colors[0], 0);
        Channels.Add(Part(Stream, FVector::ZeroVector));
        Flowers.Add(Part(Plants::Flower(43 + J, FLinearColor(0.07f, 0.33f, 0.1f), J % 2 ? Tint : Ring::Gold), Ground(Round(Start + 8, 442, 0))));
    }
    Part(Banks, FVector::ZeroVector);
}

int32 AStonehenge::BasinId() const { return Current < 3 ? APlanetWorld::RingStart + Current : INDEX_NONE; }

FString AStonehenge::Next() const
{
    if (Current == 3) return TEXT("complete");
    if (!Planet || !Planet->CanSet() || !Planet->CanLift() || !Planet->CanPour()) return TEXT("locked");
    const FDeposit& Spill = Planet->AllDeposits()[BasinId()];
    if (Current == 0 && Spill.Left < Spill.Full) return TEXT("pour");
    if (Current == 2 && !bBraced) return TEXT("set");
    if (Raised < 1) return TEXT("lift");
    if (!bBraced) return TEXT("set");
    return TEXT("pour");
}

FVector AStonehenge::Target() const
{
    if (!Planet) return FVector::ZeroVector;
    const FArch& A = Arches[Current % 3];
    const FString Step = Next();
    if (Step == TEXT("set")) return A.Socket + FVector(0, 0, 64);
    if (Step == TEXT("pour")) return A.Bowl + FVector(0, 0, 55);
    return A.Foot + FVector(0, 0, Current == 3 ? 488 : 68 + 420 * Raised);
}

FString AStonehenge::Solid() const
{
    FString Best;
    float Amount = ABlocks::Cost;
    for (const auto& P : Planet->Progress.Pack)
    {
        const FResourceKind& Kind = Planet->Kind(Planet->KindNamed(P.Key));
        if (Kind.Name == P.Key && Kind.State == TEXT("solid") && P.Value >= Amount) { Best = P.Key; Amount = P.Value; }
    }
    return Best;
}

FString AStonehenge::Hint() const
{
    const FString Step = Next();
    if (Step == TEXT("locked")) return TEXT("Three gifts wake the fallen stones. Find Pour, Set and Lift.");
    if (Step == TEXT("complete")) return Reveal >= 0 ? TEXT("Stonehenge stands. The circle runs with water. The path home is open.") : TEXT("Lift the Water arch again to call back the lights.");
    const FString Lead = FString(Ring::Names[Current]) + TEXT(" arch. ");
    if (Step == TEXT("set"))
    {
        if (Solid().IsEmpty()) return Lead + TEXT("Mine 20 solid from the blue crystal between Garden and Wind.");
        return Lead + (Current == 2 ? TEXT("Set a windbreak on the roots before lifting.") : TEXT("Set a support on the glowing roots. The beam will wait."));
    }
    if (Step == TEXT("lift"))
    {
        for (const auto& P : Planet->Progress.Pack)
        {
            const FResourceKind& Kind = Planet->Kind(Planet->KindNamed(P.Key));
            if (P.Value >= 0.5f && Kind.Name == P.Key && Kind.State == TEXT("gas")) return Lead + TEXT("Hold Lift on the fallen beam until it catches.");
        }
        return Lead + TEXT("Mine Aether from the violet vent between Wind and Water.");
    }
    if (Planet->Progress.Pack.FindRef(TEXT("Water")) < 0.5f) return Lead + TEXT("Mine water between the blue and green arches.");
    return Lead + (Current == 0 ? TEXT("Pour water into the bowl to align the spillway.") : TEXT("Pour water into the bowl to seat the stone."));
}

TSharedRef<FJsonObject> AStonehenge::Describe() const
{
    const auto O = MakeShared<FJsonObject>();
    O->SetStringField(TEXT("arch"), Ring::Names[Current]);
    O->SetStringField(TEXT("next"), Next());
    O->SetStringField(TEXT("hint"), Hint());
    O->SetNumberField(TEXT("basin_id"), BasinId());
    O->SetNumberField(TEXT("raised_fraction"), Current == 3 ? 1 : Raised);
    O->SetBoolField(TEXT("revealing"), Reveal >= 0);
    O->SetNumberField(TEXT("restored"), Current);
    return O;
}

bool AStonehenge::Aimed(const FVector& Eye, const FVector& Aim, const FVector& At, float Radius) const
{
    const float Along = (At - Eye) | Aim;
    return Along >= 0 && Along <= Planet->ToolReach() && FVector::Dist(Eye + Aim * Along, At) <= Radius;
}

bool AStonehenge::TrySet(const FVector& Eye, const FVector& Aim)
{
    if (Next() != TEXT("set") || !Aimed(Eye, Aim, Target(), 154)) return false;
    const FString Kind = Solid();
    if (!Kind.IsEmpty())
    {
        Planet->Progress.Pack[Kind] -= ABlocks::Cost;
        Planet->Progress.Learned.Add(TEXT("set"));
        bBraced = true;
    }
    else { Notice = Hint(); NoticeAt = GetWorld()->GetTimeSeconds(); }
    return true;
}

bool AStonehenge::TryLift(const FVector& Eye, const FVector& Aim, float DeltaSeconds)
{
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bHeld = Now - LastLift < 0.25;
    if (Current == 3 && Aimed(Eye, Aim, Target(), 125))
    {
        LastLift = Now;
        if (!bHeld) Replay();
        return true;
    }
    if (Current >= 3 || (Next() != TEXT("lift") && !(Raised >= 1 && bHeld))) return false;
    // Accept a steady aim at the starting point throughout the lift, or track the beam as it rises.
    const FArch& A = Arches[Current];
    bool bHit = false;
    for (float Y : {-195.f, 0.f, 195.f})
    {
        const FVector End = FRotator(0, A.Yaw, 0).RotateVector(FVector(0, Y, 0));
        bHit |= Aimed(Eye, Aim, A.Foot + End + FVector(0, 0, 68 + Raised * 420), 126) || Aimed(Eye, Aim, A.Foot + End + FVector(0, 0, 68), 126);
    }
    if (!bHit) return false;
    LastLift = Now;
    if (Raised >= 1) return true;
    const float Step = FMath::Min(DeltaSeconds, (1 - Raised) * Ring::Rise);
    if (Planet->SpendGas(Planet->Progress.Pack, Step) == INDEX_NONE) { Notice = Hint(); NoticeAt = Now; return true; }
    Raised = FMath::Min(1.f, Raised + Step / Ring::Rise);
    if (Raised >= 1) Planet->Progress.Learned.Add(TEXT("lift"));
    return true;
}

bool AStonehenge::Replay()
{
    if (Current != 3) return false;
    Reveal = Reveal < 0 ? 0 : -1;
    return true;
}

void AStonehenge::Show(float Time)
{
    const FString Step = Next();
    for (int32 I = 0; I < 3; ++I)
    {
        FArch& A = Arches[I];
        FDeposit& Basin = Planet->DepositsForDungeon()[APlanetWorld::RingStart + I];
        Basin.Kind = Planet->KindNamed(TEXT("Water"));
        Basin.bLocked = I != Current || Step != TEXT("pour") || Basin.Left >= Basin.Full;
        HallShapes::Fill(A.Pool, A.Bowl, Basin.Left / Basin.Full);
        FDeposit& Source = Planet->DepositsForDungeon()[APlanetWorld::RingStart + 3 + I];
        Source.Kind = Planet->KindNamed(Ring::Supply[I]);
        Source.bLocked = Step == TEXT("locked") || Planet->Kind(Source.Kind).Name != Ring::Supply[I];
        Source.Left = Source.bLocked ? 0 : Source.Full;
        A.Spring->SetVisibility(!Source.bLocked);
        const float Height = I < Current ? 1 : I == Current ? Raised : 0;
        const float Bob = Planet->CanLift() && Height < 1 ? 8 * FMath::Sin(2 * Time + I) : 0;
        A.Beam->SetWorldLocation(A.Foot + FVector(0, 0, 68 + 420 * Height + Bob));
        A.Brace->SetVisibility(I < Current || (I == Current && bBraced));
        A.Roots->SetVisibility(Planet->CanSet() || I < Current);
        A.Crown->SetVisibility(I < Current);
        if (I == 2 && I < Current) A.Crown->SetWorldLocation(A.Foot + FVector(0, 0, 590 + 24 * FMath::Sin(Time * 2)));
    }
    Gust->SetVisibility(Current == 2 && !bBraced);
    if (Current == 2 && !bBraced)
        Gust->SetWorldLocation(Arches[2].Foot + FRotator(0, Arches[2].Yaw, 0).RotateVector(FVector(0, 80 * FMath::Sin(4 * Time), 20 * FMath::Cos(3 * Time))));
    Marker->SetVisibility(Current < 3 && Step != TEXT("locked"));
    Marker->SetWorldLocation(Target() + FVector(0, 0, 98 + 16 * FMath::Sin(Time * 3)));
    const float Wave = Reveal < 0 ? 1 : FMath::Min(1.f, Reveal / 5);
    const FDeposit& Spillway = Planet->AllDeposits()[APlanetWorld::RingStart];
    const float Spill = Spillway.Left / Spillway.Full;
    for (int32 K = 0; K < Channels.Num(); ++K)
    {
        const bool bWet = K < Current * Ring::Pieces || (Planet->CanPour() && K <= Spill * (Ring::Pieces - 1));
        Channels[K]->SetVisibility(bWet);
        const float Bloom = FMath::Clamp(Wave * (Channels.Num() + 3) - K, 0.f, 1.f);
        Flowers[K]->SetVisibility(bWet && Current >= 2 && Bloom > 0);
        if (Current >= 2) Flowers[K]->SetWorldScale3D(FVector(0.8, 0.8, 0.1 + Bloom * 1.25));
    }
    Stars->SetVisibility(Reveal >= 0);
    if (Reveal >= 0)
        Stars->SetWorldLocationAndRotation(FVector(0, 0, Planet->HeightAt(0, 0) - 760 + Reveal * 235), FRotator(0, 42 * Reveal, 0));
}

void AStonehenge::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Reveal >= 0 && (Reveal += DeltaSeconds) >= 8) Reveal = -1;
    if (Current < 3)
    {
        const FDeposit& Basin = Planet->AllDeposits()[BasinId()];
        if (Basin.Left >= Basin.Full && bBraced && Raised >= 1)
        {
            Planet->Progress.Learned.Add(TEXT("pour"));
            Planet->Progress.Beaten.Add(Ring::Keys[Current]);
            UE_LOG(LogRing, Display, TEXT("%s arch restored"), Ring::Names[Current]);
            ++Current;
            bBraced = false;
            Raised = 0;
            if (Current == 3) { Planet->Progress.Beaten.Add(TEXT("stonehenge")); Replay(); }
            Planet->Progress.Save();
        }
    }
    const double Now = GetWorld()->GetTimeSeconds();
    Show(Now);
    if (const ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0))
    {
        const FVector P = Player->GetActorLocation();
        const bool bNear = FVector::Dist(P, Target()) < 980 || (Current == 3 && Reveal >= 0 && FVector::Dist(P, Target()) < 2200);
        const FString Message = bNear ? Hint() : FString();
        if (!Message.IsEmpty() && Previous != Message) { Notice = Message; NoticeAt = Now; }
        Previous = Message;
    }
    if (TestClock >= 0) Test(DeltaSeconds);
}

void AStonehenge::Test(float DeltaSeconds)
{
    TestClock += DeltaSeconds;
    if (TestClock < 1) return;
    // Give Carl time to observe the final arch before the test world goes away.
    if (Current == 3 && (TestCompletedFor += DeltaSeconds) < 1.25f) return;
    if (Current == 3 || TestClock > 35)
    {
        const bool bDone = Current == 3 && Planet->Progress.Beaten.Contains(TEXT("stonehenge")) && Replay() && Replay();
        UE_LOG(LogRing, Display, TEXT("TEST %s after %.2f s, restored %d, next %s"), bDone ? TEXT("RING RESTORED") : TEXT("FAILED"), TestClock, Current, *Next());
        TestClock = -1;
        FPlatformMisc::RequestExit(false);
        return;
    }
    const FString Step = Next();
    const int32 Supply = Step == TEXT("lift") ? 2 : Step == TEXT("set") ? 1 : 0;
    if (Planet->Progress.Pack.FindRef(Ring::Supply[Supply]) < (Supply == 1 ? ABlocks::Cost : 0.5f))
    {
        FMineTarget T;
        T.Deposit = APlanetWorld::RingStart + 3 + Supply;
        T.Kind = Planet->AllDeposits()[T.Deposit].Kind;
        Planet->Progress.Pack.FindOrAdd(Ring::Supply[Supply]) += Planet->Mine(T, DeltaSeconds);
        return;
    }
    const FVector Eye(0, 0, Planet->HeightAt(0, 0) + 160);
    const FVector Aim = (Target() - Eye).GetSafeNormal();
    if (Step == TEXT("lift")) TryLift(Eye, Aim, DeltaSeconds);
    else if (Step == TEXT("set")) TrySet(Eye, Aim);
    else if (Planet->FindTarget(Eye, Aim).Deposit == BasinId()) Planet->Pour(Planet->Progress.Pack, BasinId(), DeltaSeconds);
}
