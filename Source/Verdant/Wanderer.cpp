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
#include "Blocks.h"
#include "Companion.h"
#include "PlantShapes.h"
#include "Stonehenge.h"
#include "VerdantHUD.h"

DEFINE_LOG_CATEGORY_STATIC(LogInputs, Log, All);

#if PLATFORM_LINUX
// Unreal's own copy of SDL knows which keys and buttons are really down.
extern "C" const bool* SDL_GetKeyboardState(int* Count);
extern "C" uint32 SDL_GetMouseState(float* X, float* Y);
extern "C" int SDL_GetScancodeFromKey(uint32 Key, uint16* Modifiers);
#include <fcntl.h>
#include <glob.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#endif

namespace
{
    struct FHeld { FKey Key; uint32 Letter; int32 Scancode; uint32 Button; int32 Kernel = 0; };
    const TArray<FHeld>& Watched()
    {
        static const TArray<FHeld> Keys = {
            {EKeys::W, 'w', 0, 0, 17}, {EKeys::A, 'a', 0, 0, 30}, {EKeys::S, 's', 0, 0, 31}, {EKeys::D, 'd', 0, 0, 32}, {EKeys::F, 'f'}, {EKeys::SpaceBar, ' ', 0, 0, 57},
            {EKeys::Right, 0, 79}, {EKeys::Left, 0, 80}, {EKeys::Down, 0, 81}, {EKeys::Up, 0, 82},
            {EKeys::LeftMouseButton, 0, 0, 1}, {EKeys::RightMouseButton, 0, 0, 4}};
        return Keys;
    }

#if PLATFORM_LINUX
    /** Whether the keyboard itself reports this key down. Only ever asked about the movement keys. */
    bool KeyboardSays(int32 Code)
    {
        static const TArray<int> Boards = []
        {
            TArray<int> Open;
            glob_t Found;
            if (glob("/dev/input/by-id/*-event-kbd", 0, nullptr, &Found) == 0)
                for (size_t I = 0; I < Found.gl_pathc; ++I) if (const int F = open(Found.gl_pathv[I], O_RDONLY | O_NONBLOCK | O_CLOEXEC); F >= 0) Open.Add(F);
            globfree(&Found);
            UE_LOG(LogInputs, Display, TEXT("Checking movement keys against %d keyboards"), Open.Num());
            return Open;
        }();
        for (const int F : Boards)
        {
            uint8 Bits[KEY_MAX / 8 + 1] = {};
            if (ioctl(F, EVIOCGKEY(sizeof(Bits)), Bits) >= 0 && (Bits[Code / 8] >> (Code % 8) & 1)) return true;
        }
        return false;
    }
#endif
}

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

    static const bool bSetTest = FParse::Param(FCommandLine::Get(), TEXT("SetTest"));
    if (bSetTest) { TestSet(PC, DeltaSeconds); if (!IsValid(PC)) return; }
    static const bool bLiftTest = FParse::Param(FCommandLine::Get(), TEXT("LiftTest"));
    if (bLiftTest) TestLift(PC, DeltaSeconds);
    DropStuckKeys(PC, DeltaSeconds);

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
    // Of two opposite keys the newest wins, so a key that sticks can always be overruled.
    const auto Newest = [PC](float Plus, float Minus, bool bPlus, bool bMinus, float& Last) { if (bPlus) Last = 1; if (bMinus) Last = -1; return Plus > 0 && Minus > 0 ? Last : Plus - Minus; };
    const auto Hit = [PC](const FKey& A, const FKey& B) { return PC->WasInputKeyJustPressed(A) || PC->WasInputKeyJustPressed(B); };
    const float Ahead = Newest(Down(EKeys::W, EKeys::Up), Down(EKeys::S, EKeys::Down), Hit(EKeys::W, EKeys::Up), Hit(EKeys::S, EKeys::Down), LastAhead);
    const float Aside = Newest(Down(EKeys::D, EKeys::Right), Down(EKeys::A, EKeys::Left), Hit(EKeys::D, EKeys::Right), Hit(EKeys::A, EKeys::Left), LastAside);
    const float Forward = FMath::Clamp(Ahead + (PC->IsInputKeyDown(EKeys::LeftMouseButton) && !Target.IsValid() && !bPressMined ? 1.f : 0.f) + Stick(EKeys::Gamepad_LeftY), -1.f, 1.f);
    const float Right = FMath::Clamp(Aside + Stick(EKeys::Gamepad_LeftX), -1.f, 1.f);
    const FRotator Heading(0, Look.Yaw, 0);
    AddMovementInput(Heading.Vector(), Forward);
    AddMovementInput(FRotationMatrix(Heading).GetUnitAxis(EAxis::Y), Right);

    LogMovement(PC, Forward, Right, DeltaSeconds);

    // One press is one jump, however long it is held. A press just before landing still counts.
    JumpWanted -= DeltaSeconds;
    if (Hit(EKeys::SpaceBar, EKeys::RightMouseButton) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom)) JumpWanted = 0.15f;
    if (JumpWanted > 0 && GetCharacterMovement()->IsMovingOnGround()) { Jump(); JumpWanted = 0; UE_LOG(LogInputs, Display, TEXT("Jump")); } else StopJumping();

    // R lifts. So does holding the jump button on through the air.
    if (Planet && Planet->CanLift())
    {
        const auto Holds = [PC](std::initializer_list<FKey> Keys) { for (const FKey& K : Keys) if (PC->IsInputKeyDown(K)) return true; return false; };
        const bool bPuff = Holds({EKeys::R, EKeys::ThumbMouseButton, EKeys::Gamepad_LeftShoulder}), bJump = Holds({EKeys::SpaceBar, EKeys::RightMouseButton, EKeys::Gamepad_FaceButton_Bottom});
        JumpHeld = bJump ? JumpHeld + DeltaSeconds : 0;
        const bool bGround = GetCharacterMovement()->IsMovingOnGround();
        if (bPuff) Puff(DeltaSeconds);
        else if (JumpHeld > 0.25f && !bGround && LiftLeft > 0) Puff(DeltaSeconds, true);
        else if (bGround && !bJump && !bAutoMine) LiftLeft = LiftSeconds;
    }

    // A slight footfall sway, scaled by actual ground speed.
    const float Speed = GetCharacterMovement()->IsMovingOnGround() ? GetVelocity().Size2D() : 0;
    Stride += Speed * DeltaSeconds * 0.017f;
    const FVector Sway(0, FMath::Sin(Stride * 0.5f) * 1.2f, 72 + FMath::Sin(Stride) * 1.8f * FMath::Min(Speed / 400, 1.f));
    Camera->SetRelativeLocation(FMath::VInterpTo(Camera->GetRelativeLocation(), Sway, DeltaSeconds, 10));
}

void AWanderer::DropStuckKeys(APlayerController* PC, float DeltaSeconds)
{
#if PLATFORM_LINUX
    const bool* Keys = SDL_GetKeyboardState(nullptr);
    const uint32 Buttons = SDL_GetMouseState(nullptr, nullptr);
    FString Stuck;
    TArray<FKey> Loose;
    for (const FHeld& H : Watched())
    {
        if (!PC->IsInputKeyDown(H.Key)) { FromBoard.Remove(H.Key); continue; }
        // Keys that never came from a keyboard, such as a remote desktop's, are left alone.
        if (H.Kernel) { if (KeyboardSays(H.Kernel)) FromBoard.Add(H.Key); else if (FromBoard.Contains(H.Key)) { Stuck += H.Key.ToString() + TEXT("(keyboard says up) "); Loose.Add(H.Key); continue; } }
        const int32 Code = H.Letter ? SDL_GetScancodeFromKey(H.Letter, nullptr) : H.Scancode;
        if (H.Button ? (Buttons & H.Button) == 0 : Code > 0 && !Keys[Code]) { Stuck += H.Key.ToString() + TEXT(" "); Loose.Add(H.Key); }
    }
    // A slow frame alone is no proof: the release may still be on its way.
    StuckFor = Stuck.IsEmpty() ? 0 : StuckFor + DeltaSeconds;
    StuckFrames = Stuck.IsEmpty() ? 0 : StuckFrames + 1;
    if (StuckFor < 0.15f || StuckFrames < 5) return;
    UE_LOG(LogInputs, Warning, TEXT("Let go of stuck keys: %s"), *Stuck);
    // Only these, so keys that are really held go on working.
    for (const FKey& Key : Loose) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0)); FromBoard.Remove(Key); }
    StuckFor = 0; StuckFrames = 0;
#endif
}

void AWanderer::LogMovement(APlayerController* PC, float Forward, float Right, float DeltaSeconds)
{
    FString Now;
    for (const FHeld& H : Watched()) if (PC->IsInputKeyDown(H.Key)) Now += H.Key.ToString() + TEXT(" ");
    for (const FKey& Stick : {EKeys::Gamepad_LeftX, EKeys::Gamepad_LeftY}) if (FMath::Abs(PC->GetInputAnalogKeyState(Stick)) > 0.15f) Now += Stick.ToString() + TEXT(" ");
    const float Speed = GetVelocity().Size2D();
    if (Now != Movers)
    {
        Movers = Now;
        UE_LOG(LogInputs, Display, TEXT("Held: %s| forward %.1f right %.1f, speed %.0f"), Now.IsEmpty() ? TEXT("nothing ") : *Now, Forward, Right, Speed);
    }
    // Sliding on after the keys are up takes well under a second.
    const bool bLoose = Forward == 0 && Right == 0 && Speed > 60 && GetCharacterMovement()->IsMovingOnGround();
    const float Was = LooseFor;
    LooseFor = bLoose ? LooseFor + DeltaSeconds : 0;
    if (Was < 1 && LooseFor >= 1) UE_LOG(LogInputs, Warning, TEXT("Moving at %.0f with nothing held, standing on %s"), Speed, *GetNameSafe(GetMovementBase()));
}

APlanetWorld* AWanderer::GetPlanet()
{
    if (!Planet) Planet = Cast<APlanetWorld>(UGameplayStatics::GetActorOfClass(this, APlanetWorld::StaticClass()));
    return Planet;
}

void AWanderer::Puff(float DeltaSeconds, bool bYourself)
{
    if (!GetPlanet() || !Planet->CanLift()) return;
    if (!bYourself)
        if (AStonehenge* Ring = Cast<AStonehenge>(UGameplayStatics::GetActorOfClass(this, AStonehenge::StaticClass())))
            if (Ring->TryLift(Camera->GetComponentLocation(), GetControlRotation().Vector(), DeltaSeconds)) return;
    const auto Say = [this](const TCHAR* Text) { Hint = Text; HintAt = GetWorld()->GetTimeSeconds(); };
    ABlocks* Blocks = Planet->GetBlocks();
    const int32 Block = bYourself ? INDEX_NONE : Target.Block != INDEX_NONE ? Target.Block : Blocks->Under(this);
    if (Block == INDEX_NONE && LiftLeft <= 0) return;
    const int32 Gas = Planet->SpendGas(Planet->Progress.Pack, DeltaSeconds);
    if (Gas != INDEX_NONE) UsedAt.Add(Planet->Kind(Gas).Name, GetWorld()->GetTimeSeconds());
    if (Gas == INDEX_NONE) { Say(TEXT("No gas to lift with. Mine Aether or Mistral first.")); return; }
    if (Block != INDEX_NONE)
    {
        Blocks->Lift(Block, DeltaSeconds);
        const FVector Muzzle = Tool->GetComponentTransform().TransformPosition(FVector(30, 0, 0)), To = Blocks->Where(Block);
        Beam->SetVisibility(true);
        Beam->SetWorldLocationAndRotation(Muzzle, (To - Muzzle).Rotation());
        Beam->SetWorldScale3D(FVector((To - Muzzle).Size(), 1, 1));
        if (BeamMaterial) BeamMaterial->SetVectorParameterValue(TEXT("Color"), Planet->Kind(Gas).Color);
        return;
    }
    UCharacterMovementComponent* Move = GetCharacterMovement();
    if (Move->IsMovingOnGround()) LaunchCharacter(FVector(0, 0, Move->JumpZVelocity), false, true);
    else Move->Velocity.Z = FMath::Min(Move->Velocity.Z + 2600 * DeltaSeconds, Move->JumpZVelocity);
    LiftLeft -= DeltaSeconds;
    Planet->Progress.Learned.Add(TEXT("lift"));
}

void AWanderer::SetBlock()
{
    if (!GetPlanet() || !Planet->CanSet()) return;
    UntilSet = 0.12f;
    if (AStonehenge* Ring = Cast<AStonehenge>(UGameplayStatics::GetActorOfClass(this, AStonehenge::StaticClass())))
        if (Ring->TrySet(Camera->GetComponentLocation(), GetControlRotation().Vector())) return;
    const TMap<FString, float> Before = Planet->Progress.Pack;
    const FString Why = Planet->GetBlocks()->SetAt(Camera->GetComponentLocation(), GetControlRotation().Vector(), this, Planet->Progress.Pack);
    if (Why.IsEmpty())
    {
        for (const TPair<FString, float>& P : Before) if (Planet->Progress.Pack.FindRef(P.Key) < P.Value) UsedAt.Add(P.Key, GetWorld()->GetTimeSeconds());
        return;
    }
    Hint = Why.Left(1).ToUpper() + Why.Mid(1) + TEXT(".");
    HintAt = GetWorld()->GetTimeSeconds();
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
    const bool bLeft = PC->IsInputKeyDown(EKeys::LeftMouseButton);
    if (!bLeft) bPressWalks = false;
    else if (!Target.IsValid() && !bPressMined) bPressWalks = true;
    if (bPressWalks && Target.Block != INDEX_NONE) Target = FMineTarget();

    // One notch down, or Q, sets one block.
    UntilSet -= DeltaSeconds;
    if (UntilSet <= 0 && (PC->WasInputKeyJustPressed(EKeys::MouseScrollDown) || PC->WasInputKeyJustPressed(EKeys::Q) || PC->WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Left))) SetBlock();
    const bool bHeld = bAutoMine || PC->IsInputKeyDown(EKeys::LeftMouseButton) || PC->IsInputKeyDown(EKeys::F) || PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis) > 0.3f;
    bMining = bHeld && Target.IsValid();
    if (!PC->IsInputKeyDown(EKeys::LeftMouseButton)) bPressMined = false;
    else if (bMining) bPressMined = true;
    Beam->SetVisibility(bMining);
    const float Kick = bMining ? FMath::Sin(GetWorld()->GetTimeSeconds() * 55) * 0.25f : 0;
    Tool->SetRelativeLocation(FVector(46 + Kick, 21, -17 + Kick * 0.5f));
    if (!bMining) return;
    int32 Flowing = Target.Kind;
    if (Target.Deposit != INDEX_NONE && Planet->AllDeposits()[Target.Deposit].bBasin)
    {
        Flowing = Planet->Pour(Planet->Progress.Pack, Target.Deposit, DeltaSeconds);
        if (Flowing == INDEX_NONE) { bMining = false; Beam->SetVisibility(false); return; }
    }
    const FResourceKind& Kind = Planet->Kind(Flowing);
    UsedAt.Add(Kind.Name, GetWorld()->GetTimeSeconds());
    if (!Planet->AllDeposits().IsValidIndex(Target.Deposit) || !Planet->AllDeposits()[Target.Deposit].bBasin)
    {
        const float Taken = Planet->Mine(Target, DeltaSeconds);
        Planet->Progress.Pack.FindOrAdd(Kind.Name) += Taken;
        if (Taken > 0 && Target.Deposit >= 0 && Target.Deposit <= 2)
            if (ACompanion* Carl = Cast<ACompanion>(UGameplayStatics::GetActorOfClass(this, ACompanion::StaticClass())))
                Carl->RecordMining(Target.Deposit, Taken, false);
    }
    const FVector Muzzle = Tool->GetComponentTransform().TransformPosition(FVector(30, 0, 0));
    Beam->SetWorldLocationAndRotation(Muzzle, (Target.Point - Muzzle).Rotation());
    Beam->SetWorldScale3D(FVector((Target.Point - Muzzle).Size(), 1, 1));
    if (BeamMaterial) BeamMaterial->SetVectorParameterValue(TEXT("Color"), Kind.Color);
}

void AWanderer::TestSet(APlayerController* PC, float DeltaSeconds)
{
    if (!GetPlanet() || !Planet->GetBlocks()) return;
    ACompanion* Carl = Cast<ACompanion>(UGameplayStatics::GetActorOfClass(this, ACompanion::StaticClass()));
    const auto Say = [&](const FString& Text) { UE_LOG(LogInputs, Display, TEXT("TEST %s"), *Text); };
    const float Was = TestClock;
    TestClock += DeltaSeconds;
    const auto At = [&](float T) { return Was < T && TestClock >= T; };
    ABlocks* Blocks = Planet->GetBlocks();
    static FVector From; static float Highest = -1e6f;
    if (At(4)) { From = GetActorLocation(); Say(FString::Printf(TEXT("begins with %d blocks"), Blocks->Num())); PC->SetControlRotation(FRotator(-30, 180, 0)); SetBlock(); Say(TEXT("without the skill: ") + FString::FromInt(Blocks->Num())); Planet->Progress.Skills.Add(TEXT("set")); SetBlock(); Say(TEXT("with no solids: ") + Hint); Planet->Progress.Pack.Add(TEXT("Emberglass"), 100); }
    if (At(5)) SetBlock();
    if (At(5.5f)) { SetBlock(); Say(FString::Printf(TEXT("set two at one spot: %d stand, %.0f Emberglass left"), Blocks->Num(), Planet->Progress.Pack.FindRef(TEXT("Emberglass")))); }
    if (At(6)) { PC->SetControlRotation(FRotator(-88, 180, 0)); Hint.Reset(); SetBlock(); Say(TEXT("under own feet: ") + Hint); }
    if (At(7)) { PC->SetControlRotation(FRotator(-30, 180, 0)); bAutoMine = true; }
    if (At(9.5f)) { bAutoMine = false; Say(FString::Printf(TEXT("mined back: %d stand, %.0f Emberglass"), Blocks->Num(), Planet->Progress.Pack.FindRef(TEXT("Emberglass")))); }
    if (At(10) && Carl) { Planet->Progress.Pack.Add(TEXT("Rose Quartz"), 400); PC->SetControlRotation(FRotator(-14, 180, 0)); TestStage = Blocks->Num(); Carl->Tell(TEXT("Carl, can you build me some steps right here?")); }
    if (At(26)) Say(FString::Printf(TEXT("Carl set %d blocks for steps"), Blocks->Num() - TestStage));
    if (TestClock > 26 && TestClock < 38)
    {
        // Runs and jumps up them.
        PC->SetControlRotation(FRotator(-14, 180, 0));
        if (Highest < From.Z + 400) AddMovementInput(FVector(-1, 0, 0));
        if (GetCharacterMovement()->IsMovingOnGround() && FMath::Abs(GetVelocity().X) < 200 && Highest < From.Z + 400) LaunchCharacter(FVector(0, 0, 620), false, true);
        if (GetCharacterMovement()->IsMovingOnGround() && GetActorLocation().Z > Highest + 20)
        {
            Highest = GetActorLocation().Z;
            Say(FString::Printf(TEXT("stands at %.0f, on %s, feet %.0f"), GetActorLocation().X, *GetNameSafe(GetMovementBase()), Highest - 90));
        }
    }
    if (At(38)) Say(FString::Printf(TEXT("climbed %.0f cm"), Highest - From.Z));
    if (At(39) && Carl) { TestStage = Blocks->Num(); Carl->Tell(TEXT("Now build a bridge in front of me.")); }
    if (At(54)) Say(FString::Printf(TEXT("Carl set %d blocks for a bridge"), Blocks->Num() - TestStage));
    if (At(55)) { Say(FString::Printf(TEXT("ends with %d blocks"), Blocks->Num())); FPlatformMisc::RequestExit(false); }
}

void AWanderer::TestLift(APlayerController* PC, float DeltaSeconds)
{
    if (!GetPlanet() || !Planet->GetBlocks()) return;
    ACompanion* Carl = Cast<ACompanion>(UGameplayStatics::GetActorOfClass(this, ACompanion::StaticClass()));
    ABlocks* Blocks = Planet->GetBlocks();
    const auto Say = [&](const FString& Text) { UE_LOG(LogInputs, Display, TEXT("TEST %s"), *Text); };
    const float Was = TestClock;
    TestClock += DeltaSeconds;
    const auto At = [&](float T) { return Was < T && TestClock >= T; };
    static float Ground = 0, High = 0, Slip = 0;
    static FIntVector Cell;
    const float Z = GetActorLocation().Z;
    High = FMath::Max(High, Z);
    const auto Riding = [&] { const int32 I = Blocks->IndexOf(Cell); return I == INDEX_NONE ? 1e6f : Z - 90 - (Blocks->Where(I).Z + 60); };
    if (At(4)) { Planet->Progress.Skills.Append({TEXT("set"), TEXT("lift")}); Planet->Progress.Pack.Add(TEXT("Lumenite"), 200); Ground = High = Z; LiftLeft = LiftSeconds; Puff(DeltaSeconds, true); Say(TEXT("without gas: ") + Hint); Planet->Progress.Pack.Add(TEXT("Aether"), 200); }
    if (At(5)) { High = Z; LaunchCharacter(FVector(0, 0, 620), false, true); }
    if (At(8)) { Say(FString::Printf(TEXT("a plain jump rose %.0f"), High - Ground)); High = Z; LiftLeft = LiftSeconds; }
    if (TestClock > 8 && TestClock < 10) Puff(DeltaSeconds, true);
    if (At(12))
    {
        Say(FString::Printf(TEXT("a lifted jump rose %.0f, %.0f Aether left"), High - Ground, Planet->Progress.Pack.FindRef(TEXT("Aether"))));
        PC->SetControlRotation(FRotator(-40, 180, 0)); SetBlock();
        Cell = Blocks->CellAt(Blocks->Num() - 1);
        SetActorLocation(Blocks->Where(Blocks->Num() - 1) + FVector(0, 0, 155), false, nullptr, ETeleportType::TeleportPhysics);
        PC->SetControlRotation(FRotator(0, 180, 0));
    }
    if (At(14)) { Say(FString::Printf(TEXT("stands on the block, %.0f above it"), Riding())); Slip = 0; }
    if (TestClock > 14 && TestClock < 17.5f) { Target = FMineTarget(); Puff(DeltaSeconds); }
    if (TestClock > 14 && TestClock < 34) Slip = FMath::Max(Slip, FMath::Abs(Riding()));
    if (At(17.5f)) Say(FString::Printf(TEXT("rode it up: raised %.0f, player rose %.0f"), Blocks->Where(Blocks->IndexOf(Cell)).Z - ABlocks::Middle(Cell).Z, Z - Ground));
    if (At(34)) { Say(FString::Printf(TEXT("came down: raised %.0f, never more than %.0f off the block"), Blocks->Where(Blocks->IndexOf(Cell)).Z - ABlocks::Middle(Cell).Z, Slip)); if (Carl) { Planet->Progress.Pack.Add(TEXT("Mistral"), 200); Carl->Tell(TEXT("Carl, I'm standing on a block. Can you lift me up?")); } High = Z; }
    if (At(50)) { Say(FString::Printf(TEXT("Carl lifted the player %.0f"), High - Ground)); FPlatformMisc::RequestExit(false); }
}
