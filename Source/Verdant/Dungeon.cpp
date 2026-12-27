#include "Dungeon.h"
#include "Camera/PlayerCameraManager.h"
#include "Companion.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "PlanetWorld.h"
#include "PlantShapes.h"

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

