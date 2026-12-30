#include "HospitalFlow.h"
#include "HospitalAudio.h"
#include "HospitalPeople.h"
#include "HospitalRoom.h"
#include "Camera/CameraComponent.h"
#include "Companion.h"
#include "CoreGlobals.h"
#include "Components/CapsuleComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "HAL/PlatformMisc.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "PlanetWorld.h"
#include "VerdantGameMode.h"
#include "VerdantHUD.h"
#include "Wanderer.h"
#if PLATFORM_LINUX
#include <sys/stat.h>
#include <cerrno>
#endif

DEFINE_LOG_CATEGORY_STATIC(LogBedside, Log, All);

namespace BedsideFlow
{
    const FVector Entry(-236, -118, 86);
    const FVector Chair(100, -113, 86);

    bool ReadObject(const FString& Path, TSharedPtr<FJsonObject>& Result)
    {
        FString Source;
        return FFileHelper::LoadFileToString(Source, *Path, FFileHelper::EHashOptions::None, FILEREAD_Silent)
            && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source), Result) && Result.IsValid();
    }

    bool PrivateFile(const FString& Path)
    {
#if PLATFORM_LINUX
        // Do not follow links into an established profile, including temporary save files.
        struct stat Info{};
        if (lstat(TCHAR_TO_UTF8(*Path), &Info) == 0) return S_ISREG(Info.st_mode) && Info.st_nlink == 1;
        return errno == ENOENT;
#else
        return false;
#endif
    }

    bool Profile(FString& Path)
    {
        const TCHAR* Args = FCommandLine::Get();
        const FString Memory = FPlatformMisc::GetEnvironmentVariable(TEXT("VERDANT_MEMORY"));
        uint32 Port = 0;
        return FParse::Value(Args, TEXT("-CarlPort="), Port) && Port >= 1024 && Port <= 65535 && Port != 8777
            && FParse::Value(Args, TEXT("-SaveFile="), Path)
            && !FPaths::IsRelative(Path) && FPaths::GetCleanFilename(Path) == TEXT("hospital-progress.json")
            && FPaths::DirectoryExists(FPaths::GetPath(Path))
            && Memory == (FPaths::GetPath(Path) / TEXT("hospital-memory.json"))
            && PrivateFile(Path) && PrivateFile(Path + TEXT(".new")) && PrivateFile(Memory);
    }

    /** A test's finger on a real key. */
    void Press(APlayerController& PC, const FKey& Key)
    {
        PC.InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1));
        PC.InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0));
    }

    void Stop(const TCHAR* Why)
    {
        UE_LOG(LogBedside, Error, TEXT("Hospital preview stopped: %s"), Why);
        FPlatformMisc::RequestExitWithStatus(false, 2);
    }
}

bool AHospitalFlowHUD::NeedsOpening()
{
    FString Path;
    if (!BedsideFlow::Profile(Path))
    {
        BedsideFlow::Stop(TEXT("Use a dedicated absolute hospital-progress.json, adjacent VERDANT_MEMORY=hospital-memory.json and -CarlPort= other than 8777."));
        return true;
    }
    if (!FPaths::FileExists(Path)) return true;
    TSharedPtr<FJsonObject> Data;
    bool bCrossed = false;
    FString Test;
    if (FParse::Value(FCommandLine::Get(), TEXT("-BedsideProbe="), Test) || !BedsideFlow::ReadObject(Path, Data)
        || !Data->TryGetBoolField(TEXT("hospital_awake"), bCrossed) || !bCrossed)
    {
        BedsideFlow::Stop(TEXT("Refusing an unknown profile or a probe on an existing save."));
        return true;
    }
    UE_LOG(LogBedside, Display, TEXT("RESUME Verdant without opening"));
    return false;
}

AHospitalVisitor::AHospitalVisitor()
{
    UCapsuleComponent* Body = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Visitor"));
    Body->InitCapsuleSize(24, 83);
    Body->SetCollisionProfileName(TEXT("Pawn"));
    RootComponent = Body;
    Eyes = CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
    Eyes->SetupAttachment(Body);
    Eyes->SetRelativeLocation(FVector(0, 0, 77));
    Eyes->bUsePawnControlRotation = true;
    Eyes->SetFieldOfView(85);
    bUseControllerRotationYaw = false;
}

void AHospitalVisitor::Sit(APlayerController& PC)
{
    SetActorLocation(BedsideFlow::Chair);
    Eyes->SetRelativeLocation(FVector(0, 0, 35));
    PC.SetControlRotation((FVector(128, 25, 100) - FVector(100, -113, 121)).Rotation());
    bSeated = true;
}

void AHospitalVisitor::Arrive(APlayerController& PC)
{
    SetActorLocation(BedsideFlow::Entry);
    Eyes->SetRelativeLocation(FVector(0, 0, 77));
    PC.SetControlRotation((FVector(108, 30, 108) - FVector(-236, -118, 163)).Rotation());
    bSeated = false;
}

void AHospitalVisitor::Walk(APlayerController& PC, float Seconds)
{
    const auto Stick = [&PC](const FKey& Key)
    {
        const float Value = PC.GetInputAnalogKeyState(Key);
        return FMath::Abs(Value) > .15f ? Value : 0.f;
    };
    float DX = 0, DY = 0;
    PC.GetInputMouseDelta(DX, DY);
    FRotator Look = PC.GetControlRotation();
    Look.Yaw += DX * 1.4f + Stick(EKeys::Gamepad_RightX) * 110 * Seconds;
    Look.Pitch = FMath::Clamp(FRotator::NormalizeAxis(Look.Pitch) + DY * 1.4f + Stick(EKeys::Gamepad_RightY) * 85 * Seconds, -85., 85.);
    PC.SetControlRotation(Look);

    const auto Down = [&PC](const FKey& A, const FKey& B) { return PC.IsInputKeyDown(A) || PC.IsInputKeyDown(B) ? 1.f : 0.f; };
    const float Ahead = Down(EKeys::W, EKeys::Up) - Down(EKeys::S, EKeys::Down) + Stick(EKeys::Gamepad_LeftY);
    const float Side = Down(EKeys::D, EKeys::Right) - Down(EKeys::A, EKeys::Left) + Stick(EKeys::Gamepad_LeftX);
    const bool bAction = PC.WasInputKeyJustPressed(EKeys::E) || PC.WasInputKeyJustPressed(EKeys::LeftMouseButton)
        || PC.WasInputKeyJustPressed(EKeys::Gamepad_FaceButton_Bottom);
    if (bAction && !bSeated && FVector::Dist2D(GetActorLocation(), BedsideFlow::Chair) < 85) { Sit(PC); return; }
    if (Ahead == 0 && Side == 0 && !bAction) return;
    bSeated = false;
    Eyes->SetRelativeLocation(FVector(0, 0, 77));
    const FVector Travel = FRotator(0, Look.Yaw, 0).RotateVector(FVector(Ahead, Side, 0).GetClampedToMaxSize(1)) * 165 * Seconds;
    FHitResult Impact;
    AddActorWorldOffset(Travel, true, &Impact);
    if (Impact.IsValidBlockingHit())
    {
        FVector Slide = FVector::VectorPlaneProject(Travel * (1 - Impact.Time), Impact.Normal);
        Slide.Z = 0;
        AddActorWorldOffset(Slide, true);
    }
}

AHospitalFlowHUD::AHospitalFlowHUD()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void AHospitalFlowHUD::Enter(AVerdantGameMode& Mode)
{
    if (Phase != EVisit::Waiting || IsEngineExitRequested()) return;
    FParse::Value(FCommandLine::Get(), TEXT("-BedsideProbe="), Probe);
    if (!Probe.IsEmpty() && Probe != TEXT("stay") && Probe != TEXT("leave") && Probe != TEXT("early") && Probe != TEXT("escape") && Probe != TEXT("answer"))
    {
        BedsideFlow::Stop(TEXT("Unknown probe"));
        return;
    }
    Room = GetWorld()->SpawnActor<AHospitalRoom>();
    People = GetWorld()->SpawnActor<AHospitalPeople>();
    const FRotator Look = (FVector(108, 30, 108) - FVector(-236, -118, 163)).Rotation();
    Mode.RestartPlayerAtTransform(PlayerOwner, FTransform(FRotator(0, Look.Yaw, 0), BedsideFlow::Entry));
    Visitor = Cast<AHospitalVisitor>(PlayerOwner->GetPawn());
    if (!Visitor || !Room || !People) { BedsideFlow::Stop(TEXT("Scene spawn failed")); return; }
    PlayerOwner->SetControlRotation(Look);
    ReadTuning();
    // Nobody is there to press Start in a test.
    if (!Probe.IsEmpty() || FApp::IsUnattended()) Phase = EVisit::Bedside;
    else ShowTitle();
    UE_LOG(LogBedside, Display, TEXT("ENTER visitor active, Carl and game HUD withheld"));
}

void AHospitalFlowHUD::EndPlay(const EEndPlayReason::Type Reason)
{
    Speech.Cancel();
    Super::EndPlay(Reason);
}

void AHospitalFlowHUD::Next()
{
    if (!Heard.IsEmpty() && Tuning.Questions.IsValidIndex(Question))
    {
        Described.Add(Tuning.Questions[Question] + TEXT(" ") + Heard);
        UE_LOG(LogBedside, Display, TEXT("ANSWER %d, %d letters"), Question + 1, Heard.Len());
        Unanswered = 0;
    }
    // Whoever stays silent twice does not want to talk about it.
    else if (++Unanswered >= 2) Question = Tuning.Questions.Num();
    ++Question;
    Heard.Reset();
    HeardFor = -1;
    AskedFor = 0;
    if (Question >= Tuning.Questions.Num()) UE_LOG(LogBedside, Display, TEXT("QUESTIONS over, %d answered"), Described.Num());
}

bool AHospitalFlowHUD::Ask(float Seconds)
{
    // The thanks stay up for a moment after the last answer.
    if (Question >= Tuning.Questions.Num()) return !Described.IsEmpty() && !Tuning.Thanks.IsEmpty() && (AskedFor += Seconds) < 3;
    FString Words = Speech.Tick(*PlayerOwner);
    const bool bProbe = Probe == TEXT("answer");
    if (bProbe && AskedFor > .2f && HeardFor < 0 && Question < 2) Words = Question == 0 ? TEXT("Stubborn, \"kind\" and very dry.") : TEXT("He called me Captain.");
    // Without a microphone there is nothing to ask for.
    if (!bProbe && !Speech.IsReady()) { Question = Tuning.Questions.Num(); return false; }
    if (Speech.IsBusy())
    {
        // Speaking again replaces an answer that was misheard.
        Heard.Reset();
        HeardFor = -1;
        AskedFor = 0;
        return true;
    }
    if (!Words.IsEmpty()) { Heard = Words.Left(240); HeardFor = 0; }
    if (HeardFor >= 0) { if ((HeardFor += Seconds) > (bProbe ? .2f : 3.f)) Next(); }
    else if ((AskedFor += Seconds) > (bProbe ? .5 : Tuning.Silence)) Next();
    return true;
}

void AHospitalFlowHUD::ReadTuning()
{
    const FString Path = FPaths::ProjectDir() / TEXT("World/hospital.json");
    const FDateTime Modified = IFileManager::Get().GetTimeStamp(*Path);
    if (Modified == ConfigStamp) return;
    ConfigStamp = Modified;
    FTuning Proposed;
    const auto Read = [&]
    {
        TSharedPtr<FJsonObject> Data;
        const TArray<TSharedPtr<FJsonValue>>* Lines = nullptr;
        if (!BedsideFlow::ReadObject(Path, Data)
            || !Data->TryGetNumberField(TEXT("seconds"), Proposed.Duration) || !(Proposed.Duration >= 5 && Proposed.Duration <= 7200)
            || !Data->TryGetNumberField(TEXT("bar_width"), Proposed.Width) || !(Proposed.Width >= 100 && Proposed.Width <= 600)
            || !Data->TryGetNumberField(TEXT("dark_seconds"), Proposed.Darkness) || !(Proposed.Darkness >= 0.5 && Proposed.Darkness <= 30)
            || !Data->TryGetNumberField(TEXT("credits_seconds"), Proposed.Credits) || !(Proposed.Credits >= 2 && Proposed.Credits <= 120)
            || (Data->HasField(TEXT("title")) && (!Data->TryGetStringField(TEXT("title"), Proposed.Title) || Proposed.Title.Len() > 80))
            || (Data->HasField(TEXT("button")) && (!Data->TryGetStringField(TEXT("button"), Proposed.Button) || Proposed.Button.IsEmpty() || Proposed.Button.Len() > 30))
            || !Data->TryGetArrayField(TEXT("captions"), Lines) || Lines->IsEmpty() || Lines->Num() > 100) return false;
        Data->TryGetStringField(TEXT("thanks"), Proposed.Thanks);
        if (Proposed.Thanks.Len() > 180) return false;
        if (Data->HasField(TEXT("questions")) && (!Data->TryGetStringArrayField(TEXT("questions"), Proposed.Questions) || Proposed.Questions.Num() > 12)) return false;
        for (const FString& Q : Proposed.Questions) if (Q.IsEmpty() || Q.Len() > 160) return false;
        if (Data->HasField(TEXT("ask_at")) && (!Data->TryGetNumberField(TEXT("ask_at"), Proposed.AskAt) || !(Proposed.AskAt > 0 && Proposed.AskAt < 1))) return false;
        if (Data->HasField(TEXT("silence_seconds")) && (!Data->TryGetNumberField(TEXT("silence_seconds"), Proposed.Silence) || !(Proposed.Silence >= 2 && Proposed.Silence <= 120))) return false;
        double Previous = 0;
        for (const auto& Line : *Lines)
        {
            const TSharedPtr<FJsonObject>* Cue = nullptr;
            FCaption C;
            if (!Line || !Line->TryGetObject(Cue) || !Cue->IsValid() || !(*Cue)->TryGetNumberField(TEXT("from"), C.Start)
                || !(*Cue)->TryGetNumberField(TEXT("to"), C.End) || !(C.Start >= Previous && C.End > C.Start && C.End <= 1)
                || !(*Cue)->TryGetStringField(TEXT("text"), C.Text) || C.Text.IsEmpty() || C.Text.Len() > 180) return false;
            Proposed.Lines.Add(C);
            Previous = C.End;
        }
        return true;
    };
    if (!Read())
    {
        UE_LOG(LogBedside, Warning, TEXT("Invalid hospital.json, retaining last valid timing and captions"));
        return;
    }
    Tuning = MoveTemp(Proposed);
    UE_LOG(LogBedside, Display, TEXT("TUNING %.2f seconds, %.0f width, %d captions"), Tuning.Duration, Tuning.Width, Tuning.Lines.Num());
}

void AHospitalFlowHUD::ShowTitle()
{
    Phase = EVisit::Title;
    PhaseTime = Fraction = AskedFor = 0;
    Speech.Cancel();
    Question = Unanswered = 0;
    HeardFor = -1;
    Heard.Reset();
    Described.Reset();
    Visitor->Arrive(*PlayerOwner);
    PlayerOwner->FlushPressedKeys();
    PlayerOwner->SetShowMouseCursor(true);
    PlayerOwner->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
    UE_LOG(LogBedside, Display, TEXT("TITLE waits for Start"));
}

void AHospitalFlowHUD::Title(float Seconds)
{
    if (!Room->HasActorBegunPlay() || !People->HasActorBegunPlay()) return;
    if ((PollIn -= Seconds) <= 0) { PollIn = .25f; ReadTuning(); }
    Room->Present(0);
    Room->CloseDoor(0);
    Room->Seated(false);
    People->Present(0);
    if (Probe == TEXT("escape") && PhaseTime > .5f) BedsideFlow::Press(*PlayerOwner, EKeys::Enter);
    float X = 0, Y = 0;
    bOverButton = Button.bIsValid && PlayerOwner->GetMousePosition(X, Y) && Button.IsInside(FVector2D(X, Y));
    if (bOverButton && PlayerOwner->WasInputKeyJustPressed(EKeys::LeftMouseButton)) { Begin(); return; }
    for (const FKey& Key : {EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_Special_Right})
        if (PlayerOwner->WasInputKeyJustPressed(Key)) { Begin(); return; }
}

void AHospitalFlowHUD::Begin()
{
    PlayerOwner->SetShowMouseCursor(false);
    PlayerOwner->SetInputMode(FInputModeGameOnly());
    PlayerOwner->FlushPressedKeys();
    Phase = EVisit::Bedside;
    PhaseTime = 0;
    UE_LOG(LogBedside, Display, TEXT("START pressed"));
}

void AHospitalFlowHUD::Bedside(float Seconds)
{
    if (!Room->HasActorBegunPlay() || !People->HasActorBegunPlay()) return;
    if ((PollIn -= Seconds) <= 0) { PollIn = .25f; ReadTuning(); }
    Visitor->Walk(*PlayerOwner, Seconds);
    const float Old = Fraction;
    // Other tests keep their own pace, and nobody can answer in them.
    const bool bAsks = Probe == TEXT("answer") || (Probe.IsEmpty() && !FApp::IsUnattended());
    bAsking = bAsks && Old >= Tuning.AskAt && Ask(Seconds);
    if (bAsking) Seconds = 0;
    // Apply edits to the remaining pace without rewinding any performed cues.
    Fraction = FMath::Min(1.f, Old + Seconds / (Probe.IsEmpty() ? float(Tuning.Duration) : 6.f));
    const auto Crossed = [Old, this](float At) { return Old < At && Fraction >= At; };
    if (Probe == TEXT("escape") && Rewinds == 0 && Crossed(.5f)) BedsideFlow::Press(*PlayerOwner, EKeys::Escape);
    if (((Probe == TEXT("leave") || (Probe == TEXT("escape") && Rewinds == 1)) && Crossed(.63f)) || (Probe == TEXT("early") && Crossed(.1f)))
    {
        for (int32 Step = 0; Step < 18; ++Step)
        {
            FHitResult Hit;
            Visitor->AddActorWorldOffset(FVector(-10, 0, 0), true, &Hit);
            if (Hit.bBlockingHit) { BedsideFlow::Stop(TEXT("Blocked while passing doorway")); return; }
        }
        if (Visitor->GetActorLocation().X >= -405) { BedsideFlow::Stop(TEXT("Doorway probe missed threshold")); return; }
        UE_LOG(LogBedside, Display, TEXT("DOOR swept to %s"), *Visitor->GetActorLocation().ToString());
    }
    const FVector Here = Visitor->GetActorLocation();
    if (Here.X < -405 && FMath::Abs(Here.Y + 135) < 70)
    {
        Phase = EVisit::Leaving;
        PhaseTime = 0;
        Speech.Cancel();
        UE_LOG(LogBedside, Display, TEXT("LEAVE crossed doorway at %.3f"), Old);
        return;
    }
    if (Crossed(.16f)) { HospitalAudio::Cue(GetWorld(), 0); UE_LOG(LogBedside, Display, TEXT("KNOCK")); }
    if (Crossed(.72f)) { HospitalAudio::Cue(GetWorld(), 1); UE_LOG(LogBedside, Display, TEXT("POWER")); }
    if (Crossed(.88f)) { Visitor->Sit(*PlayerOwner); UE_LOG(LogBedside, Display, TEXT("CHAIR")); }
    Room->Present(Fraction);
    Room->Seated(Visitor->bSeated);
    // She shifts her weight a little while she waits.
    People->Present(bAsking ? Fraction - .002f * (1 - FMath::Cos(float(GetWorld()->GetTimeSeconds() - AskingSince) * .9f)) : Fraction);
    if (!bAsking) AskingSince = GetWorld()->GetTimeSeconds();
    for (const FCaption& C : Tuning.Lines)
        if (Crossed(float(C.Start))) UE_LOG(LogBedside, Display, TEXT("CAPTION %s"), *C.Text);
    if (Fraction >= 1)
    {
        Phase = EVisit::Sleep;
        PhaseTime = 0;
        UE_LOG(LogBedside, Display, TEXT("SLEEP bar empty"));
    }
}

void AVerdantGameMode::WakeFromHospital(APlayerController* PC, const TArray<FString>& Described)
{
    DefaultPawnClass = AWanderer::StaticClass();
    HUDClass = AVerdantHUD::StaticClass();
    Planet = GetWorld()->SpawnActor<APlanetWorld>();
    RestartPlayer(PC);
    Planet->Progress.Described = Described;
    Planet->Progress.Save();
}

void AHospitalFlowHUD::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!PlayerOwner || IsEngineExitRequested()) return;
    if (!bSized) bSized = AVerdantHUD::KeepWide();
    PhaseTime += DeltaSeconds;
    if (Probe == TEXT("escape") && Rewinds == 1 && Phase == EVisit::Leaving && PhaseTime > 1) BedsideFlow::Press(*PlayerOwner, EKeys::Escape);
    if ((Phase == EVisit::Bedside || Phase == EVisit::Leaving || Phase == EVisit::Sleep) && PlayerOwner->WasInputKeyJustPressed(EKeys::Escape))
    {
        ++Rewinds;
        ShowTitle();
        return;
    }
    switch (Phase)
    {
    case EVisit::Waiting: return;
    case EVisit::Title: Title(DeltaSeconds); return;
    case EVisit::Bedside:
        Bedside(DeltaSeconds);
        return;
    case EVisit::Leaving:
        Room->CloseDoor(FMath::Clamp(PhaseTime / .85f, 0.f, 1.f));
        if (PhaseTime >= (Probe.IsEmpty() ? Tuning.Credits : 2.))
        {
            UE_LOG(LogBedside, Display, TEXT("CREDITS complete, no crossing"));
            FPlatformMisc::RequestExit(false);
        }
        return;
    case EVisit::Sleep:
        if (PhaseTime >= (Probe.IsEmpty() ? Tuning.Darkness : .75))
        {
            FString Path;
            if (!BedsideFlow::Profile(Path) || FPaths::FileExists(Path))
            {
                BedsideFlow::Stop(TEXT("Profile changed during opening"));
                return;
            }
            PlayerOwner->FlushPressedKeys();
            PlayerOwner->UnPossess();
            Visitor->Destroy();
            Room->Destroy();
            People->Destroy();
            AVerdantGameMode* Mode = GetWorld()->GetAuthGameMode<AVerdantGameMode>();
            Mode->WakeFromHospital(PlayerOwner, Described);
            if (!Probe.IsEmpty())
            {
                int32 Companions = 0, Walkers = 0;
                for (TActorIterator<ACompanion> It(GetWorld()); It; ++It) ++Companions;
                for (TActorIterator<AWanderer> It(GetWorld()); It; ++It) ++Walkers;
                if (IsValid(Visitor) || IsValid(Room) || IsValid(People) || Companions != 1 || Walkers != 1)
                {
                    BedsideFlow::Stop(TEXT("Unexpected actor set after crossing"));
                    return;
                }
                UE_LOG(LogBedside, Display, TEXT("ACTORS hospital removed, one Carl and one wanderer"));
            }
            if (!Cast<AWanderer>(PlayerOwner->GetPawn()) || !Mode->Carl || !FPaths::FileExists(Path))
            {
                BedsideFlow::Stop(TEXT("Could not enter or persist Verdant"));
                return;
            }
            Phase = EVisit::Dawn;
            PhaseTime = 0;
            UE_LOG(LogBedside, Display, TEXT("WAKE Verdant, visitor and sleep bar removed"));
        }
        return;
    case EVisit::Dawn:
        if (!bSpoken && PhaseTime >= 2)
        {
            bSpoken = true;
            HospitalAudio::Wake(GetWorld());
            UE_LOG(LogBedside, Display, TEXT("CARL You stayed."));
        }
        if (PhaseTime >= 5)
        {
            APlayerController* PC = PlayerOwner;
            const bool bDone = Probe == TEXT("stay") || Probe == TEXT("escape") || Probe == TEXT("answer");
            PC->FlushPressedKeys();
            PC->ClientSetHUD(AVerdantHUD::StaticClass());
            if (!PC->GetHUD<AVerdantHUD>()) { BedsideFlow::Stop(TEXT("HUD handoff failed")); return; }
            UE_LOG(LogBedside, Display, TEXT("READY Verdant HUD and chat enabled"));
            if (bDone) FPlatformMisc::RequestExit(false);
        }
        return;
    }
}

void AHospitalFlowHUD::Caption(const FString& Words, float Y, float Scale)
{
    float W, H;
    UFont* Typeface = GEngine->GetMediumFont();
    GetTextSize(Words, W, H, Typeface, Scale);
    if (W > Canvas->ClipX * .9f)
    {
        Scale *= .9f * Canvas->ClipX / W;
        GetTextSize(Words, W, H, Typeface, Scale);
    }
    const float Left = (Canvas->ClipX - W) / 2;
    DrawRect(FLinearColor(.008f, .015f, .02f, .85f), Left - 10, Y - 6, W + 20, H + 12);
    DrawText(Words, FLinearColor(.98f, .96f, .87f), Left, Y, Typeface, Scale);
}

void AHospitalFlowHUD::SleepBar(float Remaining, float Unit)
{
    const float X = 26 * Unit, Y = Canvas->ClipY - 36 * Unit;
    const float Length = FMath::Min(float(Tuning.Width) * Unit, Canvas->ClipX * .55f);
    const FLinearColor Ink(.015f, .02f, .024f, .86f), Paper(.96f, .89f, .76f);
    if (Remaining > 0)
    {
        DrawRect(Ink, X - 8 * Unit, Y - 33 * Unit, FMath::Max(Length, 162 * Unit) + 16 * Unit, 52 * Unit);
        DrawText(TEXT("Time until sleep"), Paper, X + 30 * Unit, Y - 27 * Unit, GEngine->GetMediumFont(), 1.1f * Unit);
        for (int32 I = 0; I < 12; ++I)
        {
            const auto Lid = [=](int32 K) { return Y + (4 * FMath::Sin(K * PI / 12.f) - 19) * Unit; };
            DrawLine(X + I * 1.8f * Unit, Lid(I), X + (I + 1) * 1.8f * Unit, Lid(I + 1), Paper, 1.6f * Unit);
            if (I == 3 || I == 6 || I == 9)
                DrawLine(X + I * 1.8f * Unit, Lid(I), X + (I * 1.8f + (I - 6) * .6f) * Unit, Lid(I) + 4 * Unit, Paper, Unit);
        }
    }
    DrawRect(Paper, X, Y, Length, 11 * Unit);
    DrawRect(Ink, X + Unit, Y + Unit, Length - 2 * Unit, 9 * Unit);
    if (Remaining > 0) DrawRect(FLinearColor(.79f, .18f, .15f), X + 2 * Unit, Y + 2 * Unit, (Length - 4 * Unit) * Remaining, 7 * Unit);
}

void AHospitalFlowHUD::DrawHUD()
{
    if (!Canvas) return;
    const float W = Canvas->ClipX, H = Canvas->ClipY;
    const float Unit = FMath::Clamp(FMath::Min(W / 960, H / 540), .75f, 3.f);
    const auto Black = [&](float Alpha) { DrawRect(FLinearColor(0, 0, 0, FMath::Clamp(Alpha, 0.f, 1.f)), 0, 0, W, H); };
    switch (Phase)
    {
    case EVisit::Waiting: Black(1); break;
    case EVisit::Title:
    {
        Black(.62f);
        const FLinearColor Paper(.98f, .96f, .87f), Ink(.015f, .02f, .024f);
        float TW, TH, BW, BH;
        UFont* Big = GEngine->GetLargeFont();
        const float TitleScale = 2.6f * Unit, ButtonScale = 1.5f * Unit;
        GetTextSize(Tuning.Title, TW, TH, Big, TitleScale);
        GetTextSize(Tuning.Button, BW, BH, Big, ButtonScale);
        DrawText(Tuning.Title, Paper, (W - TW) / 2, H * .36f - TH / 2, Big, TitleScale);
        const FVector2D Half(BW / 2 + 42 * Unit, BH / 2 + 12 * Unit), Middle(W / 2, H * .6f);
        Button = FBox2D(Middle - Half, Middle + Half);
        DrawRect(bOverButton ? FLinearColor(.2f, .75f, .68f) : Paper, Button.Min.X, Button.Min.Y, 2 * Half.X, 2 * Half.Y);
        DrawText(Tuning.Button, Ink, Middle.X - BW / 2, Middle.Y - BH / 2, Big, ButtonScale);
        break;
    }
    case EVisit::Leaving:
        Black((PhaseTime - .3f) / .7f);
        if (PhaseTime > 1)
        {
            Caption(TEXT("Verdant"), H * .43f, 2.2f * Unit);
            Caption(TEXT("A game by Quartermeat"), H * .55f, 1.15f * Unit);
        }
        break;
    case EVisit::Bedside:
        if (bAsking)
        {
            const bool bOver = !Tuning.Questions.IsValidIndex(Question);
            Caption(bOver ? Tuning.Thanks : Tuning.Questions[Question], H * .74f, 1.3f * Unit);
            if (!bOver)
                Caption(HeardFor >= 0 ? TEXT("\"") + Heard + TEXT("\"") : Speech.IsListening() ? FString(TEXT("Listening..."))
                    : Speech.IsBusy() ? FString(TEXT("...")) : FString(TEXT("Hold T to answer, or say nothing.")), H * .82f, 1.05f * Unit);
        }
        else for (const FCaption& C : Tuning.Lines)
            if (Fraction >= C.Start && Fraction < C.End) Caption(C.Text, H * .74f, 1.3f * Unit);
        if (Fraction > .85f && Fraction < .91f)
            Black((.03f - FMath::Abs(Fraction - .88f)) / .022f);
        else if (Fraction > .98f) Black((Fraction - .98f) / .02f);
        SleepBar(1 - Fraction, Unit);
        break;
    case EVisit::Sleep:
        Black(1);
        if (PhaseTime < 1.25f) SleepBar(0, Unit);
        break;
    case EVisit::Dawn:
        if (PhaseTime < 1.3f) Black(1 - PhaseTime / 1.3f);
        if (bSpoken) Caption(TEXT("You stayed."), H * .74f, 1.5f * Unit);
        break;
    }
}
