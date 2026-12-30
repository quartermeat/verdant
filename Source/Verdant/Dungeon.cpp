#include "Dungeon.h"
#include "Camera/PlayerCameraManager.h"
#include "BellYard.h"
#include "Cistern.h"
#include "Companion.h"
#include "Garden.h"
#include "Sluice.h"
#include "WardenHall.h"
#include "Windward.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Dom/JsonObject.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HallShapes.h"
#include "Kismet/GameplayStatics.h"
#include "PlanetWorld.h"
#include "PlantShapes.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogDungeon, Log, All);

namespace
{
    // One count for all dungeons, so Carl's mind can tell a new event from an old one.
    int32 Events = 0;
}

ADungeon::ADungeon()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ADungeon::BeginPlay()
{
    Super::BeginPlay();
    Planet = Cast<APlanetWorld>(UGameplayStatics::GetActorOfClass(this, APlanetWorld::StaticClass()));
}

ADungeon* ADungeon::At(const UWorld* World, const FVector& P)
{
    for (TActorIterator<ADungeon> It(World); It; ++It) if (It->Holds(P)) return *It;
    return nullptr;
}

TArray<FVector2D> ADungeon::AllGates() { return {AWardenHall::GatePlace(), ACistern::GatePlace(), AGarden::GatePlace(), ASluice::GatePlace(), AWindward::GatePlace(), ABellYard::GatePlace()}; }

bool ADungeon::FindPeople()
{
    if (!Player) Player = UGameplayStatics::GetPlayerCharacter(this, 0);
    if (!Carl) Carl = Cast<ACompanion>(UGameplayStatics::GetActorOfClass(this, ACompanion::StaticClass()));
    return Player && Planet;
}

UStaticMeshComponent* ADungeon::Part(const FShape& Shape, const TCHAR* Material, USceneComponent* Parent)
{
    UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
    C->SetupAttachment(Parent);
    C->SetStaticMesh(Shape.Build(this));
    C->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/Verdant/%s.%s"), Material, Material)));
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->RegisterComponent();
    return C;
}

UPointLightComponent* ADungeon::Lamp(const FVector& At, FLinearColor Color, float Candelas, float Reach)
{
    UPointLightComponent* L = NewObject<UPointLightComponent>(this);
    L->SetupAttachment(RootComponent);
    L->SetMobility(EComponentMobility::Movable);
    L->IntensityUnits = ELightUnits::Candelas;
    L->SetIntensity(Candelas); L->SetLightColor(Color); L->SetAttenuationRadius(Reach); L->SetCastShadows(false);
    L->RegisterComponent();
    L->SetWorldLocation(At);
    return L;
}

UBoxComponent* ADungeon::Block(const FVector& At, const FVector& Half, float Yaw)
{
    UBoxComponent* B = NewObject<UBoxComponent>(this);
    B->SetupAttachment(RootComponent);
    B->SetBoxExtent(Half);
    B->SetCollisionProfileName(TEXT("BlockAll"));
    B->RegisterComponent();
    B->SetWorldLocationAndRotation(At, FRotator(0, Yaw, 0));
    return B;
}

bool ADungeon::Retune(const TCHAR* Section, TArrayView<const FKnob> Knobs)
{
    const double Now = FPlatformTime::Seconds();
    if (Now < NextLook) return false;
    NextLook = Now + 0.25;
    const FString Path = FPaths::ProjectDir() / TEXT("World/bosses.json");
    const FDateTime Stamp = IFileManager::Get().GetTimeStamp(*Path);
    if (Stamp == TunedAt) return false;
    TunedAt = Stamp;
    FString Text;
    TSharedPtr<FJsonObject> Root;
    if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root)
    {
        UE_LOG(LogDungeon, Warning, TEXT("bosses.json is unreadable; %s keeps its numbers"), Section);
        return false;
    }
    const TSharedPtr<FJsonObject>* Found = nullptr;
    const TSharedPtr<FJsonObject> Mine = Root->TryGetObjectField(Section, Found) ? *Found : MakeShared<FJsonObject>();
    for (const auto& Pair : Mine->Values)
        if (!Knobs.ContainsByPredicate([&](const FKnob& K) { return FString(*Pair.Key) == K.Key; })) UE_LOG(LogDungeon, Warning, TEXT("bosses.json: %s has no \"%s\""), Section, *FString(*Pair.Key));
    bool bChanged = false;
    for (const FKnob& K : Knobs)
    {
        double Asked = K.Usual;
        if (Mine->HasField(K.Key) && !Mine->TryGetNumberField(K.Key, Asked)) { UE_LOG(LogDungeon, Warning, TEXT("bosses.json: %s.%s is not a number"), Section, K.Key); continue; }
        const float Next = FMath::Clamp(float(Asked), K.Least, K.Most);
        if (Next != float(Asked)) UE_LOG(LogDungeon, Warning, TEXT("bosses.json: %s.%s must be from %g to %g"), Section, K.Key, K.Least, K.Most);
        if (Next == *K.Value) continue;
        UE_LOG(LogDungeon, Display, TEXT("%s.%s: %g, was %g"), Section, K.Key, Next, *K.Value);
        *K.Value = Next;
        bChanged = true;
    }
    return bChanged;
}

void ADungeon::Resize(int32 Id, float Full)
{
    FDeposit& D = Planet->DepositsForDungeon()[Id];
    D.Left = D.Full > 0 ? D.Left / D.Full * Full : 0;
    D.Full = Full;
}

void ADungeon::Announce(const FString& Text)
{
    UE_LOG(LogDungeon, Display, TEXT("%s"), *Text);
    Event = Text; EventAt = GetWorld()->GetTimeSeconds(); EventId = ++Events;
}

void ADungeon::Send(ACharacter* Who, const FVector& To, float Yaw)
{
    Who->GetCharacterMovement()->StopMovementImmediately();
    Who->TeleportTo(To, FRotator(0, Yaw, 0), false, true);
    if (APlayerController* PC = Cast<APlayerController>(Who->GetController()))
    {
        PC->SetControlRotation(FRotator(-8, Yaw, 0));
        PC->PlayerCameraManager->StartCameraFade(1, 0, 0.9f, FLinearColor::Black);
    }
}

void ADungeon::BuildGate(const FVector2D& Place, int32 Id, const TCHAR* Key, const TCHAR* Wants, float Full, FLinearColor Glow, float High)
{
    GateAt = Place; GateKey = Key; GateId = Id;
    const FVector Foot(Place.X, Place.Y, Planet->HeightAt(Place.X, Place.Y));
    const FRotator Facing(0, (-Foot).Rotation().Yaw, 0);
    DarkVeil = Part(HallShapes::Doorway(FLinearColor(0.03f, 0.04f, 0.06f, 0)), TEXT("M_Glow"), RootComponent);
    LitVeil = Part(HallShapes::Doorway(Glow), TEXT("M_Glow"), RootComponent);
    for (UStaticMeshComponent* Veil : {DarkVeil.Get(), LitVeil.Get()}) Veil->SetWorldLocationAndRotation(Foot, Facing);
    BasinAt = Foot + Facing.RotateVector(FVector(240, 330, 0));
    BasinAt.Z = Planet->HeightAt(BasinAt.X, BasinAt.Y) + 20;
    if (High > 0)
    {
        FShape Pillar;
        HallShapes::Turned(Pillar, FVector(0, 0, -160), {{0, 130}, {160, 130}, {200, 95}, {High + 60, 85}, {High + 110, 120}}, 8, HallShapes::PaleStone);
        Part(Pillar, TEXT("M_Ground"), RootComponent)->SetWorldLocation(BasinAt);
        Block(BasinAt + FVector(0, 0, High / 2 - 40), FVector(85, 85, High / 2 + 40));
        BasinAt.Z += High;
        Block(BasinAt, FVector(110, 110, 55));
    }
    Part(HallShapes::BowlShape(150), TEXT("M_Ground"), RootComponent)->SetWorldLocation(BasinAt);
    FLinearColor Liquid = Glow; Liquid.A = 0.16f;
    GateWater = Part(HallShapes::Disc(Liquid, 125), TEXT("M_Glow"), RootComponent);
    if (*Wants)
    {
        // The rim shows which liquid it wants.
        FShape Ring;
        HallShapes::Turned(Ring, FVector::ZeroVector, {{58, 158}, {70, 156}, {71, 138}, {60, 136}}, 24, FLinearColor(Glow.R, Glow.G, Glow.B, 0.6f));
        Part(Ring, TEXT("M_Glow"), RootComponent)->SetWorldLocation(BasinAt);
    }
    bOpen = Planet->Progress.Gates.Contains(GateKey);
    FDeposit& Basin = Planet->DepositsForDungeon()[Id];
    Basin.Label = TEXT("gate basin"); Basin.bBasin = true; Basin.Wants = Wants; Basin.Full = Full; Basin.Left = bOpen ? Full : 0; Basin.bHigh = High > 0;
    Basin.Place = FTransform(FQuat::Identity, BasinAt, FVector(1.1f));
}

bool ADungeon::TickGate(const TCHAR* Hint)
{
    FDeposit& Basin = Planet->DepositsForDungeon()[GateId];
    Basin.bLocked = !Planet->CanPour();
    Basin.Kind = Planet->KindNamed(Basin.Wants.IsEmpty() ? TEXT("Water") : *Basin.Wants);
    Basin.bLeaks = !bOpen && GateLeak() > 0;
    if (!bOpen) Basin.Left = FMath::Max(0.f, Basin.Left - GateLeak() * GetWorld()->GetDeltaSeconds());
    const float Full = Basin.Left / Basin.Full;
    HallShapes::Fill(GateWater, BasinAt, Full);
    if (!bOpen && Full >= 1) { bOpen = true; Planet->Progress.Gates.Add(GateKey); Announce(TEXT("The basin is full. The gate wakes!")); }
    DarkVeil->SetVisibility(!bOpen); LitVeil->SetVisibility(bOpen);

    const FVector P = Player->GetActorLocation();
    if (At(GetWorld(), P)) return false;
    const float Away = FVector2D::Distance(FVector2D(P), GateAt);
    if (bOpen && Away < 170) return true;
    // Said once each time the player walks up, not while they stand there.
    if (!bNear && Away < 800 && !bOpen) Announce(FString(Hint) + (Basin.bLeaks ? TEXT("") : Planet->CanPour() ? TEXT(" Aim at it and hold the mining button to pour.") : TEXT(" You have no way to fill it yet.")));
    bNear = Away < (bNear ? 1000 : 800);
    return false;
}
