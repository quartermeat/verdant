#include "Blocks.h"
#include "BellYard.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Dungeon.h"
#include "GameFramework/Character.h"
#include "HallShapes.h"
#include "PlanetWorld.h"

DEFINE_LOG_CATEGORY_STATIC(LogBlocks, Log, All);

namespace
{
    FShape BlockShape(FLinearColor Color)
    {
        // A cut stone with bevelled edges and a faintly glowing face of its own colour.
        FShape S;
        constexpr float H = ABlocks::Side / 2 - 1, In = H - 9;
        const FLinearColor Edge(Color.R * 0.45f, Color.G * 0.45f, Color.B * 0.45f, 0.02f), Face(Color.R * 0.7f, Color.G * 0.7f, Color.B * 0.7f, 0.1f);
        HallShapes::Slab(S, FVector::ZeroVector, FVector(H, In, In), Edge);
        HallShapes::Slab(S, FVector::ZeroVector, FVector(In, H, In), Edge);
        HallShapes::Slab(S, FVector::ZeroVector, FVector(In, In, H), Edge);
        for (int32 Axis = 0; Axis < 3; ++Axis) { FVector Half(In - 8); Half[Axis] = H + 0.6f; HallShapes::Slab(S, FVector::ZeroVector, Half, Face); }
        return S;
    }
    FIntVector Quarter(float Yaw)
    {
        const int32 Turn = FMath::RoundToInt32(FRotator::ClampAxis(Yaw) / 90) % 4;
        return Turn == 0 ? FIntVector(1, 0, 0) : Turn == 1 ? FIntVector(0, 1, 0) : Turn == 2 ? FIntVector(-1, 0, 0) : FIntVector(0, -1, 0);
    }
    constexpr int32 Storey = int32(ABlocks::Side / ABlocks::Up);
}

ABlocks::ABlocks() { PrimaryActorTick.bCanEverTick = true; RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root")); }

void ABlocks::Restore(APlanetWorld* World)
{
    Planet = World;
    for (const FBlock& B : Planet->Progress.Blocks) if (Placed.Num() < Most) { Placed.Add({B, Cost}); Show(B); }
}

void ABlocks::Show(const FBlock& Block)
{
    TObjectPtr<UStaticMesh>& Mesh = Meshes.FindOrAdd(Block.Kind);
    if (!Mesh) Mesh = BlockShape(Planet->Kind(Planet->KindNamed(Block.Kind)).Color).Build(this);
    UBoxComponent* Body = NewObject<UBoxComponent>(this);
    Body->SetupAttachment(RootComponent);
    Body->SetBoxExtent(FVector(Side / 2));
    Body->SetCollisionProfileName(TEXT("BlockAll"));
    Body->RegisterComponent();
    Body->SetWorldLocation(Middle(Block.Cell));
    UStaticMeshComponent* Shape = NewObject<UStaticMeshComponent>(this);
    Shape->SetupAttachment(Body);
    Shape->SetStaticMesh(Mesh);
    Shape->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Verdant/M_Glow.M_Glow")));
    Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Shape->RegisterComponent();
    Bodies.Add(Body); Shapes.Add(Shape);
}

void ABlocks::Remember()
{
    Planet->Progress.Blocks.Reset();
    for (const FPlaced& P : Placed) if (!P.bFixture) Planet->Progress.Blocks.Add(P.Block);
}

void ABlocks::Fixture(const FBlock& Block, float MaxRise, bool bCatch, float HalfWidth)
{
    if (Has(Block.Cell)) return;
    Placed.Add({Block, Cost, 0, 0, MaxRise, HalfWidth, true, bCatch});
    Show(Block);
    Bodies.Last()->SetBoxExtent(FVector(Side / 2, HalfWidth, Side / 2));
    Shapes.Last()->SetRelativeScale3D(FVector(1, HalfWidth * 2 / Side, 1));
}

void ABlocks::Move(int32 Index) { Bodies[Index]->SetWorldLocation(Where(Index)); }

int32 ABlocks::Under(const ACharacter* Who) const
{
    const FVector Feet = Who->GetActorLocation() - FVector(0, 0, Who->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    FHitResult Hit;
    return Trace(Feet + FVector(0, 0, 30), Feet - FVector(0, 0, 60), Hit) && Hit.GetActor() == this ? Bodies.IndexOfByKey(Hit.GetComponent()) : INDEX_NONE;
}

bool ABlocks::Lift(int32 Index, float DeltaSeconds)
{
    if (!Placed.IsValidIndex(Index)) return false;
    // The whole stack above comes along.
    TArray<int32> Stack = {Index};
    for (FIntVector Next = Placed[Index].Block.Cell + FIntVector(0, 0, Storey); ; Next.Z += Storey)
    {
        const int32 I = IndexOf(Next);
        if (I == INDEX_NONE || FMath::Abs(Placed[I].Raised - Placed[Index].Raised) > 5) break;
        Stack.Add(I);
    }
    const FVector Top = Where(Stack.Last()) + FVector(0, 0, Side / 2);
    FHitResult Hit;
    const float Step = FMath::Min(RiseSpeed * DeltaSeconds, Placed[Index].Limit - Placed[Index].Raised);
    const bool bRoom = Step > 0 && !Trace(Top + FVector(0, 0, 2), Top + FVector(0, 0, 12 + Step), Hit);
    for (const int32 I : Stack) { Placed[I].Hangs = HangSeconds; if (bRoom) { Placed[I].Raised += Step; Move(I); } }
    Planet->Progress.Learned.Add(TEXT("lift"));
    return bRoom;
}

void ABlocks::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    for (int32 I = 0; I < Placed.Num(); ++I)
    {
        FPlaced& P = Placed[I];
        if (P.Raised <= 0 || (P.bCatch && P.Raised >= P.Limit) || (P.Hangs -= DeltaSeconds) > 0) continue;
        // Never down onto someone.
        bool bBelow = false;
        for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
        {
            const FVector D = It->GetActorLocation() - Where(I);
            bBelow |= FMath::Abs(D.X) < Side / 2 + 40 && FMath::Abs(D.Y) < P.HalfWidth + 40 && D.Z < 0 && D.Z > -Side / 2 - 105;
        }
        if (bBelow) continue;
        P.Raised = FMath::Max(0.f, P.Raised - SinkSpeed * DeltaSeconds);
        Move(I);
    }
}

int32 ABlocks::KindOf(int32 Index) const { return Placed.IsValidIndex(Index) ? Planet->KindNamed(Placed[Index].Block.Kind) : INDEX_NONE; }

bool ABlocks::Snap(const FVector& P, FIntVector& Cell) const
{
    for (TActorIterator<ADungeon> It(GetWorld()); It; ++It) if (It->SnapBlock(P, Cell) && !Has(Cell)) return true;
    return false;
}

void ABlocks::ClearIn(const ADungeon& Room, TMap<FString, float>& Pack)
{
    for (int32 I = Placed.Num() - 1; I >= 0; --I)
        if (Room.Holds(Middle(Placed[I].Block.Cell)))
        {
            if (!Placed[I].bFixture) Pack.FindOrAdd(Placed[I].Block.Kind) += Placed[I].Left;
            Remove(I);
        }
    Remember();
}

bool ABlocks::Taken(const FIntVector& Cell) const
{
    return Placed.ContainsByPredicate([&](const FPlaced& P) { const FIntVector D = P.Block.Cell - Cell; return D.X == 0 && D.Y == 0 && FMath::Abs(D.Z) < Storey; });
}

FIntVector ABlocks::OnGround(float X, float Y) const
{
    const int32 CX = FMath::RoundToInt32(X / Side), CY = FMath::RoundToInt32(Y / Side);
    // Rests on the highest corner's side of a slope, sunk by less than a step.
    return FIntVector(CX, CY, FMath::RoundToInt32((Planet->HeightAt(CX * Side, CY * Side) + Side / 2 - 8) / Up));
}

bool ABlocks::Trace(const FVector& From, const FVector& To, FHitResult& Hit) const
{
    FCollisionQueryParams Skip;
    for (TActorIterator<ACharacter> It(GetWorld()); It; ++It) Skip.AddIgnoredActor(*It);
    return GetWorld()->LineTraceSingleByChannel(Hit, From, To, ECC_Visibility, Skip);
}

FVector ABlocks::Pointed(const FVector& Eye, const FVector& Aim, float Far) const
{
    FHitResult Hit;
    FVector P = Trace(Eye, Eye + Aim * Far, Hit) ? Hit.ImpactPoint : Eye + Aim.GetSafeNormal2D() * FMath::Min(Far, 500.f);
    if (!Hit.bBlockingHit) P.Z = Planet->HeightAt(P.X, P.Y);
    return P;
}

FString ABlocks::SolidIn(const TMap<FString, float>& Pack) const
{
    FString Best;
    float Amount = Cost - 0.5f;
    for (const TPair<FString, float>& P : Pack)
        if (P.Value > Amount && Planet->Kind(Planet->KindNamed(P.Key)).State == TEXT("solid")) { Amount = P.Value; Best = P.Key; }
    return Best;
}

FString ABlocks::SetIn(const FIntVector& Cell, TMap<FString, float>& Pack)
{
    const FVector At = Middle(Cell);
    if (!Planet->CanSet()) return TEXT("the Husk holds that ability");
    bool bMeant = false;
    for (TActorIterator<ADungeon> It(GetWorld()); It; ++It) bMeant |= It->AllowsBlock(Cell);
    if (!bMeant && ADungeon::At(GetWorld(), At)) return TEXT("blocks only hold on marked stone in here");
    if (Taken(Cell)) return TEXT("there is a block already");
    const bool bPractice = Cast<ABellYard>(ADungeon::At(GetWorld(), At)) != nullptr;
    if (!bPractice && Planet->Progress.Blocks.Num() >= Most) return TEXT("the world holds no more blocks. Mine some back first");
    for (const FVector2D& G : ADungeon::AllGates())
        if (!bMeant && FVector2D::Distance(G, FVector2D(At)) < 400) return TEXT("too close to a gate");
    for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
    {
        const UCapsuleComponent* C = It->GetCapsuleComponent();
        const FVector D = (It->GetActorLocation() - At).GetAbs();
        if (D.X < Side / 2 + C->GetScaledCapsuleRadius() && D.Y < Side / 2 + C->GetScaledCapsuleRadius() && D.Z < Side / 2 + C->GetScaledCapsuleHalfHeight() - 4) return TEXT("someone stands there");
    }
    const FString Solid = SolidIn(Pack);
    if (Solid.IsEmpty()) return TEXT("no solids to set. Mine a crystal first");
    // The Yard lends the same material back at once. The pinned support never enters the save or yields a second refund.
    if (bPractice)
    {
        Fixture({Solid, Cell}, 0, true);
        Planet->Progress.Learned.Add(TEXT("set"));
        return FString();
    }
    Pack[Solid] -= Cost;
    Placed.Add({{Solid, Cell}, Cost});
    Show(Placed.Last().Block);
    Remember();
    Planet->Progress.Learned.Add(TEXT("set"));
    return FString();
}

FString ABlocks::SetAt(const FVector& Eye, const FVector& Aim, const ACharacter* Who, TMap<FString, float>& Pack)
{
    FHitResult Hit;
    if (Trace(Eye, Eye + Aim * Planet->ToolReach(), Hit))
    {
        FIntVector Meant;
        if (Snap(Hit.ImpactPoint, Meant)) return SetIn(Meant, Pack);
        if (Hit.GetActor() != this) return ADungeon::At(GetWorld(), Hit.ImpactPoint) ? FString(TEXT("blocks only hold on marked stone in here")) : SetIn(OnGround(Hit.ImpactPoint.X, Hit.ImpactPoint.Y), Pack);
        // Against the face that was hit.
        const int32 On = Bodies.IndexOfByKey(Hit.GetComponent());
        if (On == INDEX_NONE) return TEXT("nothing to set it on");
        if (Placed[On].Raised > 0) return TEXT("that block is floating");
        const FVector N = Hit.ImpactNormal;
        FIntVector Cell = Placed[On].Block.Cell;
        if (FMath::Abs(N.Z) > 0.7f) Cell.Z += N.Z > 0 ? Storey : -Storey;
        else if (FMath::Abs(N.X) > FMath::Abs(N.Y)) Cell.X += N.X > 0 ? 1 : -1;
        else Cell.Y += N.Y > 0 ? 1 : -1;
        return SetIn(Cell, Pack);
    }
    // Over a drop: onward from the block underfoot, so a bridge grows as you walk.
    if (const int32 On = Under(Who); On != INDEX_NONE)
        return Placed[On].Raised > 0 ? FString(TEXT("that block is floating")) : SetIn(Placed[On].Block.Cell + Quarter(Aim.Rotation().Yaw), Pack);
    return TEXT("nothing to set it on");
}

TArray<FIntVector> ABlocks::Plan(const FString& Shape, const FVector& Feet, const FVector& Spot, float Yaw) const
{
    if (const ADungeon* Room = ADungeon::At(GetWorld(), Feet)) return Room->PlanBlocks(Shape, Spot);
    TArray<FIntVector> Cells;
    if (FIntVector Meant; Shape == TEXT("block") && Snap(Spot, Meant)) return {Meant};
    const FIntVector On = Quarter(Yaw), Across(-On.Y, On.X, 0);
    const FIntVector Start = OnGround(Spot.X, Spot.Y);
    if (Shape == TEXT("steps"))
    {
        // Each is one block higher, filled in below, climbing away from the person who asked.
        for (int32 I = 0; I < 4; ++I)
            for (int32 H = 0; H <= I; ++H) Cells.Add(FIntVector(Start.X + On.X * I, Start.Y + On.Y * I, Start.Z + H * Storey));
    }
    else if (Shape == TEXT("wall"))
    {
        for (int32 H = 0; H < 2; ++H)
            for (int32 I = -2; I < 2; ++I)
            {
                const FIntVector Foot = OnGround((Start.X + Across.X * I) * Side, (Start.Y + Across.Y * I) * Side);
                Cells.Add(FIntVector(Foot.X, Foot.Y, Foot.Z + H * Storey));
            }
    }
    else if (Shape == TEXT("bridge"))
    {
        // Level with the feet of the person who asked, starting in front of them.
        const FIntVector From(FMath::RoundToInt32(Feet.X / Side), FMath::RoundToInt32(Feet.Y / Side), FMath::FloorToInt32((Feet.Z - Side / 2 + 10) / Up));
        for (int32 I = 1; I <= 8; ++I) Cells.Add(FIntVector(From.X + On.X * I, From.Y + On.Y * I, From.Z));
    }
    else Cells.Add(Start);
    // What lies wholly underground is ground already.
    Cells.RemoveAll([&](const FIntVector& C) { const FVector M = Middle(C); return M.Z + Side / 2 < Planet->HeightAt(M.X, M.Y) || Taken(C); });
    return Cells;
}

int32 ABlocks::Find(const FVector& Eye, const FVector& Aim, float Reach, float& Along) const
{
    int32 Best = INDEX_NONE;
    Along = Reach;
    for (int32 I = 0; I < Placed.Num(); ++I)
    {
        const FVector M = Where(I);
        const FVector Half(Side / 2, Placed[I].HalfWidth, Side / 2);
        if (FVector::DistSquared(M, Eye) > FMath::Square(Reach + Side + Placed[I].HalfWidth)) continue;
        FVector At, Normal; float When;
        if (FMath::LineExtentBoxIntersection(FBox(M - Half, M + Half), Eye, Eye + Aim * Reach, FVector::ZeroVector, At, Normal, When) && When * Reach < Along) { Along = When * Reach; Best = I; }
    }
    return Best;
}

float ABlocks::Take(int32 Index, float Bite)
{
    if (!Placed.IsValidIndex(Index) || Placed[Index].bFixture) return 0;
    FPlaced& P = Placed[Index];
    const float Got = FMath::Min(Bite, P.Left);
    P.Left -= Got;
    Shapes[Index]->SetWorldScale3D(FVector(0.45f + 0.55f * P.Left / Cost));
    if (P.Left <= 0)
    {
        Remove(Index);
        Remember();
    }
    return Got;
}

void ABlocks::Remove(int32 Index)
{
    Shapes[Index]->DestroyComponent(); Bodies[Index]->DestroyComponent();
    Shapes.RemoveAt(Index); Bodies.RemoveAt(Index); Placed.RemoveAt(Index);
}
