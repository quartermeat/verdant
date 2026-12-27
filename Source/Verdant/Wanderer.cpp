#include "Wanderer.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "Companion.h"
#include "PlantShapes.h"
#include "VerdantHUD.h"

AWanderer::AWanderer()
{
    PrimaryActorTick.bCanEverTick = true;
    GetCapsuleComponent()->InitCapsuleSize(38, 90);
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(GetCapsuleComponent());
    Camera->SetRelativeLocation(FVector(0, 0, 72));
    Camera->bUsePawnControlRotation = true;
    Camera->SetFieldOfView(95);
    Tool = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Tool"));
    Tool->SetupAttachment(Camera);
    Tool->SetRelativeLocationAndRotation(FVector(46, 21, -17), FRotator(3, -5, 0));
    Tool->SetRelativeScale3D(FVector(0.62f));
    Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Beam"));
    Beam->SetupAttachment(Camera);
    Beam->SetUsingAbsoluteLocation(true); Beam->SetUsingAbsoluteRotation(true); Beam->SetUsingAbsoluteScale(true);
    for (UStaticMeshComponent* C : {Tool.Get(), Beam.Get()}) { C->SetCollisionEnabled(ECollisionEnabled::NoCollision); C->SetCastShadow(false); }
    UCharacterMovementComponent* Move = GetCharacterMovement();
    Move->AirControl = 0.45f;
    Move->BrakingDecelerationWalking = 1400;
    Move->MaxAcceleration = 1800;
    Move->SetWalkableFloorAngle(52);
    Move->MaxStepHeight = 55;
    Tune(480, 620, 0.75f);
}

void AWanderer::Tune(float WalkSpeed, float JumpSpeed, float Gravity)
{
    GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;
    GetCharacterMovement()->JumpZVelocity = JumpSpeed;
    GetCharacterMovement()->GravityScale = Gravity;
}

void AWanderer::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC) return;

    // -InputLog records when W reaches the game and how long frames take, to measure input lag.
    static const bool bInputLog = FParse::Param(FCommandLine::Get(), TEXT("InputLog"));
    if (bInputLog)
    {
        static bool bWasDown = false; static float Slowest = 0; static int32 Frames = 0;
        Slowest = FMath::Max(Slowest, DeltaSeconds); ++Frames;
        static float Second = 0, Worst = 0; static int32 Count = 0;
        Second += DeltaSeconds; Worst = FMath::Max(Worst, DeltaSeconds); ++Count;
        if (Second >= 1)
        {
            UE_LOG(LogTemp, Display, TEXT("FRAMES %d worst %.0f ms, game %.1f render %.1f gpu %.1f ms, z %.0f"), Count, Worst * 1000, FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()), GetActorLocation().Z);
            Second = Worst = 0; Count = 0;
        }
        if (const bool bDown = PC->IsInputKeyDown(EKeys::W); bDown != bWasDown)
        {
            bWasDown = bDown;
            UE_LOG(LogTemp, Display, TEXT("INPUT W %s %.3f frames %d slowest %.0f ms"), bDown ? TEXT("down") : TEXT("up"), FDateTime::UtcNow().ToUnixTimestampDecimal(), Frames, Slowest * 1000);
            Slowest = 0; Frames = 0;
        }
    }

    if (const AVerdantHUD* HUD = PC->GetHUD<AVerdantHUD>(); HUD && HUD->IsTyping()) { bMining = false; Beam->SetVisibility(false); StopJumping(); return; }

    // Middle mouse, C or the gamepad's Y button switches between playing and watching Carl.
    const bool bSwitch = PC->WasInputKeyJustPressed(EKeys::MiddleMouseButton) || PC->WasInputKeyJustPressed(EKeys::C) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Top);
    bool bWatching = PC->GetViewTarget() != this;
    if (bSwitch)
    {
        AActor* Carl = UGameplayStatics::GetActorOfClass(this, ACompanion::StaticClass());
        bWatching = !bWatching && Carl;
        PC->SetViewTarget(bWatching ? Carl : this);
    }
    if (bWatching) { Target = FMineTarget(); bMining = false; Beam->SetVisibility(false); StopJumping(); return; }

    float MouseX = 0, MouseY = 0;
    PC->GetInputMouseDelta(MouseX, MouseY);
    const auto Stick = [PC](const FKey& Key) { const float V = PC->GetInputAnalogKeyState(Key); return FMath::Abs(V) > 0.15f ? V : 0.f; };
    FRotator Look = GetControlRotation();
    Look.Yaw += MouseX * 1.6f + Stick(EKeys::Gamepad_RightX) * 130 * DeltaSeconds;
    Look.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch) + MouseY * 1.6f + Stick(EKeys::Gamepad_RightY) * 100 * DeltaSeconds, -85.f, 85.f);
    PC->SetControlRotation(Look);

    UseTool(PC, DeltaSeconds);

    const auto Down = [PC](const FKey& A, const FKey& B) { return PC->IsInputKeyDown(A) || PC->IsInputKeyDown(B) ? 1.f : 0.f; };
    const float Forward = FMath::Clamp(Down(EKeys::W, EKeys::Up) - Down(EKeys::S, EKeys::Down) + (PC->IsInputKeyDown(EKeys::LeftMouseButton) && !Target.IsValid() ? 1.f : 0.f) + Stick(EKeys::Gamepad_LeftY), -1.f, 1.f);
    const float Right = FMath::Clamp(Down(EKeys::D, EKeys::Right) - Down(EKeys::A, EKeys::Left) + Stick(EKeys::Gamepad_LeftX), -1.f, 1.f);
    const FRotator Heading(0, Look.Yaw, 0);
    AddMovementInput(Heading.Vector(), Forward);
    AddMovementInput(FRotationMatrix(Heading).GetUnitAxis(EAxis::Y), Right);

    const bool bJumpHeld = PC->IsInputKeyDown(EKeys::SpaceBar) || PC->IsInputKeyDown(EKeys::RightMouseButton) || PC->IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom);
    if (bJumpHeld) Jump(); else StopJumping();

    // A slight footfall sway, scaled by actual ground speed.
    const float Speed = GetCharacterMovement()->IsMovingOnGround() ? GetVelocity().Size2D() : 0;
    Stride += Speed * DeltaSeconds * 0.017f;
    const FVector Sway(0, FMath::Sin(Stride * 0.5f) * 1.2f, 72 + FMath::Sin(Stride) * 1.8f * FMath::Min(Speed / 400, 1.f));
    Camera->SetRelativeLocation(FMath::VInterpTo(Camera->GetRelativeLocation(), Sway, DeltaSeconds, 10));
}

APlanetWorld* AWanderer::GetPlanet()
{
    if (!Planet) Planet = Cast<APlanetWorld>(UGameplayStatics::GetActorOfClass(this, APlanetWorld::StaticClass()));
    return Planet;
}

void AWanderer::UseTool(APlayerController* PC, float DeltaSeconds)
{
    if (!GetPlanet()) return;
    if (!Tool->GetStaticMesh())
    {
        Tool->SetStaticMesh(Plants::MiningTool().Build(this));
        Tool->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Verdant/M_Tool.M_Tool")));
        Beam->SetStaticMesh(Plants::Beam().Build(this));
        if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Verdant/M_Beam.M_Beam"))) Beam->SetMaterial(0, BeamMaterial = UMaterialInstanceDynamic::Create(M, this));
    }
    const FVector Eye = Camera->GetComponentLocation(), Aim = GetControlRotation().Vector();
    Target = Planet->FindTarget(Eye, Aim);
    const bool bHeld = bAutoMine || PC->IsInputKeyDown(EKeys::LeftMouseButton) || PC->IsInputKeyDown(EKeys::F) || PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) > 0.3f;
    bMining = bHeld && Target.IsValid();
    Beam->SetVisibility(bMining);
    const float Kick = bMining ? FMath::Sin(GetWorld()->GetTimeSeconds() * 55) * 0.25f : 0;
    Tool->SetRelativeLocation(FVector(46 + Kick, 21, -17 + Kick * 0.5f));
    if (!bMining) return;
    int32 Flowing = Target.Kind;
    if (Target.Deposit != INDEX_NONE && Planet->AllDeposits()[Target.Deposit].bBasin)
    {
        Flowing = Planet->Pour(Pack, Target.Deposit, DeltaSeconds);
        if (Flowing == INDEX_NONE) { bMining = false; Beam->SetVisibility(false); return; }
    }
    const FResourceKind& Kind = Planet->Kind(Flowing);
    if (!Planet->AllDeposits().IsValidIndex(Target.Deposit) || !Planet->AllDeposits()[Target.Deposit].bBasin) Pack.FindOrAdd(Kind.Name) += Planet->Mine(Target, DeltaSeconds);
    const FVector Muzzle = Tool->GetComponentTransform().TransformPosition(FVector(30, 0, 0));
    Beam->SetWorldLocationAndRotation(Muzzle, (Target.Point - Muzzle).Rotation());
    Beam->SetWorldScale3D(FVector((Target.Point - Muzzle).Size(), 1, 1));
    if (BeamMaterial) BeamMaterial->SetVectorParameterValue(TEXT("Color"), Kind.Color);
}
