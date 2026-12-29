#include "Music.h"
#include "Audio.h"
#include "Components/AudioComponent.h"
#include "Dungeon.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "PlanetWorld.h"
#include "Sound/SoundWaveProcedural.h"
#include "Stonehenge.h"
#include "VerdantHUD.h"

DEFINE_LOG_CATEGORY_STATIC(LogMusic, Log, All);

namespace
{
    // Notes as MIDI numbers: a bass, then four notes above it. Each tune wanders through its four chords and rings bells from its own scale.
    struct FTune { const TCHAR* Name; int32 Chords[4][5]; int32 Bells[6]; float BellEvery; };
    const FTune Songs[FScore::Tunes] = {
        {TEXT("the planet"), {{38, 57, 61, 64, 66}, {35, 57, 62, 64, 66}, {43, 59, 62, 66, 69}, {33, 57, 59, 64, 69}}, {74, 76, 78, 81, 83, 86}, 2.6f},
        {TEXT("the stone hall"), {{38, 50, 57, 60, 65}, {34, 53, 58, 62, 65}, {31, 50, 55, 58, 65}, {33, 52, 57, 62, 64}}, {62, 65, 67, 69, 72, 74}, 5},
        {TEXT("the water rooms"), {{40, 55, 59, 62, 66}, {36, 55, 59, 64, 67}, {33, 57, 61, 64, 66}, {35, 57, 62, 66, 69}}, {76, 79, 81, 83, 86, 88}, 1.5f},
        {TEXT("the dry garden"), {{42, 57, 61, 64, 66}, {38, 57, 62, 66, 73}, {35, 59, 62, 66, 69}, {37, 56, 61, 66, 68}}, {66, 69, 71, 73, 76, 78}, 4},
        {TEXT("the open sky"), {{33, 57, 64, 69, 76}, {31, 55, 62, 67, 74}, {30, 57, 62, 69, 74}, {28, 59, 64, 69, 71}}, {81, 83, 86, 88, 90, 93}, 3.2f}};
    constexpr float ChordSeconds = 11, FadeSeconds = 4, StepSeconds = 0.39f;
    float Hertz(float Midi) { return 440 * FMath::Pow(2.f, (Midi - 69) / 12); }
    float Sine(double Phase) { return FMath::Sin(float(Phase) * UE_TWO_PI); }
    void Turn(double& Phase, double Step) { Phase += Step; if (Phase >= 1) Phase -= 1; }
}

void FScore::Begin(int32 InRate)
{
    Rate = InRate;
    Bells.SetNum(8); Plucks.SetNum(6);
    const int32 CombAt[] = {1557, 1617, 1491, 1422}, PassAt[] = {556, 441};
    const auto Size = [this](FEcho& E, int32 At) { E.Line.Init(0, FMath::Max(1, int32(int64(At) * Rate / 44100))); E.At = 0; };
    for (int32 Side = 0; Side < 2; ++Side)
    {
        for (int32 I = 0; I < 4; ++I) Size(Combs[Side][I], CombAt[I] + 23 * Side);
        for (int32 I = 0; I < 2; ++I) Size(Passes[Side][I], PassAt[I] + 23 * Side);
    }
}

float FScore::Comb(FEcho& E, float In)
{
    const float Out = E.Line[E.At];
    E.Dull = Out * 0.65f + E.Dull * 0.35f;
    E.Line[E.At] = In + E.Dull * 0.87f;
    if (++E.At == E.Line.Num()) E.At = 0;
    return Out;
}

float FScore::Pass(FEcho& E, float In)
{
    const float Old = E.Line[E.At];
    E.Line[E.At] = In + Old * 0.5f;
    if (++E.At == E.Line.Num()) E.At = 0;
    return Old - In;
}

void FScore::NextChord()
{
    // Home first, then any chord but the last one.
    Chord = Chord < 0 ? 0 : (Chord + Dice.RandRange(1, 3)) % 4;
    UntilChord = ChordSeconds + Dice.FRandRange(-1, 2);
    Front = 1 - Front;
    FBank& B = Banks[Front];
    const int32* Notes = Songs[Now].Chords[Chord];
    B.BassHz = Hertz(Notes[0]);
    for (int32 I = 0; I < 4; ++I) B.Hz[I] = Hertz(Notes[I + 1]);
}

void FScore::Strike(TArray<FNote>& Notes, int32& Next, float Midi, float InLoud, float Seconds)
{
    FNote& N = Notes[Next];
    Next = (Next + 1) % Notes.Num();
    N = {0, Hertz(Midi) / double(Rate), InLoud, FMath::Exp(-1 / (Seconds * Rate)), Dice.FRandRange(0.2f, 0.8f)};
}

void FScore::Render(float* Out, int32 Frames)
{
    const float Dt = 1.f / Rate, Want = Tension.load(), Level = Volume.load();
    const int32 Wanted = FMath::Clamp(Tune.load(), 0, Tunes - 1);
    for (int32 F = 0; F < Frames; ++F, Time += Dt)
    {
        Tense += (Want - Tense) * Dt / 1.5f;
        Loud += (Level - Loud) * Dt / (Level < Loud ? 0.12f : 0.8f);
        // A chord changes only once the one before the last has died away, so nothing clicks.
        UntilChord -= Dt;
        if ((UntilChord <= 0 || Wanted != Now) && Banks[1 - Front].Level < 0.002f)
        {
            if (Wanted != Now) { Now = Wanted; Chord = -1; }
            NextChord();
        }
        const float Beat = FMath::SmoothStep(0.3f, 0.7f, Tense);
        if ((UntilBell -= Dt) <= 0)
        {
            UntilBell = Songs[Now].BellEvery * Dice.FRandRange(0.5f, 1.7f);
            Strike(Bells, NextBell, Songs[Now].Bells[Dice.RandRange(0, 5)], Dice.FRandRange(0.09f, 0.18f) * (1 - 0.6f * Beat), 1.1f);
        }
        if ((UntilStep -= Dt) <= 0)
        {
            UntilStep += StepSeconds;
            Step = (Step + 1) % 8;
            if (Beat > 0.01f)
            {
                if (Step == 0 || Step == 3 || Step == 4) { Thump = Step == 3 ? 0.2f : 0.34f; ThumpAge = 0; ThumpPhase = 0; }
                const int32 Pattern[] = {0, 2, 1, 3, 2, 1, 3, 2};
                Strike(Plucks, NextPluck, Songs[Now].Chords[FMath::Max(0, Chord)][1 + Pattern[Step]] + 12, 0.1f, 0.16f);
            }
        }

        float Side[2] = {}, Send[2] = {};
        const float Bright = 0.3f + 0.5f * Tense;
        for (int32 K = 0; K < 2; ++K)
        {
            FBank& B = Banks[K];
            B.Level = FMath::Clamp(B.Level + (K == Front ? Dt : -Dt) / FadeSeconds, 0.f, 1.f);
            if (B.Level <= 0) continue;
            const float Swell = FMath::SmoothStep(0.f, 1.f, B.Level);
            for (int32 I = 0; I < 4; ++I)
            {
                // Two voices a hair apart, one in each ear, breathing slowly.
                const float Breath = Swell * 0.06f * (1 + 0.35f * Sine(FMath::Frac(Time * (0.05 + 0.017 * I) + I * 0.3)));
                for (int32 S = 0; S < 2; ++S)
                {
                    double& P = B.Phase[I][S];
                    Turn(P, B.Hz[I] * (S ? 1.0016 : 0.9988) * Dt);
                    const float V = Breath * (Sine(P) + Bright * (0.45f * Sine(2 * P) + 0.2f * Sine(3 * P)));
                    const float Pan = 0.72f + (I % 2 == S ? 0.12f : -0.12f);
                    Side[S] += V * Pan; Side[1 - S] += V * (1 - Pan);
                }
            }
            Turn(B.Bass, B.BassHz * Dt);
            const float Low = Swell * 0.055f * (Sine(B.Bass) + 0.6f * Sine(2 * B.Bass) + 0.12f * Sine(3 * B.Bass));
            Side[0] += Low; Side[1] += Low;
        }
        Send[0] = Side[0] * 0.35f; Send[1] = Side[1] * 0.35f;
        const auto Ring = [&](FNote& N, float Second, float Ratio, float Gain)
        {
            if (N.Loud < 0.0002f) return;
            Turn(N.Phase, N.Step);
            // The first 4 ms ease in, so a strike does not click.
            N.Loud *= N.Fade;
            N.Rise = FMath::Min(1.f, N.Rise + Dt * 250);
            const float V = Gain * N.Loud * N.Rise * N.Rise * (3 - 2 * N.Rise) * (Sine(N.Phase) + Second * FMath::Sin(float(N.Phase) * UE_TWO_PI * Ratio));
            Side[0] += V * (1 - N.Pan); Side[1] += V * N.Pan;
            Send[0] += V * 0.9f; Send[1] += V * 0.9f;
        };
        for (FNote& N : Bells) Ring(N, 0.25f, 3, 1);
        for (FNote& N : Plucks) Ring(N, 0.4f, 2, Beat);
        if (ThumpAge < 0.6f)
        {
            ThumpAge += Dt;
            Turn(ThumpPhase, (44 + 50 * FMath::Exp(-ThumpAge * 28)) * Dt);
            const float V = Beat * Thump * FMath::Exp(-ThumpAge * 8) * Sine(ThumpPhase);
            Side[0] += V; Side[1] += V;
        }
        for (int32 S = 0; S < 2; ++S)
        {
            float Wet = 0;
            for (FEcho& E : Combs[S]) Wet += Comb(E, Send[S] * 0.12f);
            for (FEcho& E : Passes[S]) Wet = Pass(E, Wet);
            Out[2 * F + S] = FMath::Tanh((Side[S] + Wet) * Loud * 0.55f);
        }
    }
}

bool UScoreComponent::Init(int32& SampleRate)
{
    NumChannels = 2;
    Score.Begin(SampleRate);
    return true;
}

int32 UScoreComponent::OnGenerateAudio(float* Out, int32 NumSamples)
{
    Score.Render(Out, NumSamples / 2);
    return NumSamples;
}

const TArray<FString>& AMusic::Levels()
{
    static const TArray<FString> Words = {TEXT("off"), TEXT("quiet"), TEXT("normal"), TEXT("loud")};
    return Words;
}

AMusic::AMusic()
{
    // It plays on while Carl's thinking holds the world still.
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    Synth = CreateDefaultSubobject<UScoreComponent>(TEXT("Score"));
    RootComponent = Synth;
    Synth->bIsUISound = true;
    Synth->bAlwaysPlay = true;
    Synth->bAllowSpatialization = false;
}

void AMusic::BeginPlay()
{
    Super::BeginPlay();
    if (FString Folder; FParse::Value(FCommandLine::Get(), TEXT("-MusicTest="), Folder)) { WriteTunes(Folder); FPlatformMisc::RequestExit(false); return; }
    Synth->Start();
}

void AMusic::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
    const APawn* Player = PC ? PC->GetPawn() : nullptr;
    const APlanetWorld* Planet = Cast<APlanetWorld>(UGameplayStatics::GetActorOfClass(this, APlanetWorld::StaticClass()));
    if (!Player || !Planet) return;
    const ADungeon* Room = ADungeon::At(GetWorld(), Player->GetActorLocation());
    // Let the Windward's open fifth ring out as the last stones rise, then resolve to the planet's home chord.
    int32 Tune = Room ? Room->Tune() : FScore::Planet;
    if (!Room && Planet->Progress.Beaten.Contains(TEXT("stonehenge")))
        if (const AStonehenge* Circle = Cast<AStonehenge>(UGameplayStatics::GetActorOfClass(this, AStonehenge::StaticClass())); Circle && Circle->IsRevealing())
            Tune = FScore::Sky;
    if (Tune != Synth->Score.Tune) UE_LOG(LogMusic, Display, TEXT("Plays %s"), Songs[Tune].Name);
    Synth->Score.Tune = Tune;
    Synth->Score.Tension = Room ? Room->Tension() : 0.f;
    // Nearly silent while the player talks, so the microphone hears only them.
    const AVerdantHUD* HUD = Cast<AVerdantHUD>(PC->GetHUD());
    const bool bListening = HUD && HUD->IsListening();
    if (bListening) Hush();
    const bool bSpeaking = GetWorld()->GetRealTimeSeconds() < SpeaksUntil;
    if (!bSpeaking && Speech) Hush();
    const float Loud[] = {0, 0.4f, 1, 1.9f};
    Synth->Score.Volume = Loud[FMath::Clamp(Planet->Progress.Music, 0, 3)] * (bListening ? 0.06f : bSpeaking ? 0.35f : 1);
}

void AMusic::Speak(const TArray<uint8>& Pcm, int32 Rate)
{
    const APlanetWorld* Planet = Cast<APlanetWorld>(UGameplayStatics::GetActorOfClass(this, APlanetWorld::StaticClass()));
    const APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
    const AVerdantHUD* HUD = PC ? Cast<AVerdantHUD>(PC->GetHUD()) : nullptr;
    const float Loud[] = {0, 0.5f, 1, 1.6f};
    const float Level = Planet ? Loud[FMath::Clamp(Planet->Progress.Voice, 0, 3)] : 0;
    if (Level <= 0 || Pcm.Num() < 2 || (HUD && HUD->IsListening())) return;
    const double Now = GetWorld()->GetRealTimeSeconds();
    if (!Words)
    {
        Words = NewObject<USoundWaveProcedural>(this);
        Words->SetSampleRate(Rate);
        Words->NumChannels = 1;
        Words->Duration = INDEFINITELY_LOOPING_DURATION;
        Words->SoundGroup = SOUNDGROUP_Voice;
        Words->bLooping = false;
        SpeaksUntil = Now + 0.3;
    }
    Words->QueueAudio(Pcm.GetData(), Pcm.Num() & ~1);
    SpeaksUntil = FMath::Max(SpeaksUntil, Now) + Pcm.Num() / 2.0 / Rate;
    UE_LOG(LogMusic, Display, TEXT("Carl speaks for %.1f s"), Pcm.Num() / 2.0 / Rate);
    if (!Speech)
    {
        // Heard in both ears wherever he is, and also while the world holds still.
        Speech = UGameplayStatics::CreateSound2D(this, Words, Level);
        if (!Speech) return;
        Speech->bIsUISound = true;
        Speech->Play();
    }
}

void AMusic::Hush()
{
    if (Speech) Speech->Stop();
    Speech = nullptr; Words = nullptr; SpeaksUntil = -1;
}

void AMusic::WriteTunes(const FString& Folder)
{
    constexpr int32 Rate = 48000, Seconds = 40;
    for (int32 T = 0; T < FScore::Tunes; ++T)
        for (const float Tension : {0.f, 1.f})
        {
            const TUniquePtr<FScore> Score = MakeUnique<FScore>();
            Score->Begin(Rate);
            Score->Tune = T; Score->Tension = Tension; Score->Volume = 1;
            TArray<float> Sound; Sound.SetNumZeroed(Rate * Seconds * 2);
            const double Start = FPlatformTime::Seconds();
            for (int32 At = 0; At < Rate * Seconds; At += 480) Score->Render(&Sound[At * 2], 480);
            const double Took = FPlatformTime::Seconds() - Start;
            TArray<int16> Pcm; Pcm.Reserve(Sound.Num());
            for (const float V : Sound) Pcm.Add(int16(V * 32767));
            TArray<uint8> File;
            SerializeWaveFile(File, reinterpret_cast<const uint8*>(Pcm.GetData()), Pcm.Num() * 2, 2, Rate);
            FFileHelper::SaveArrayToFile(File, *(Folder / FString::Printf(TEXT("%d-%s.wav"), T, Tension > 0 ? TEXT("tense") : TEXT("calm"))));
            UE_LOG(LogMusic, Display, TEXT("TEST wrote %s, %.1f%% of one core"), Songs[T].Name, 100 * Took / Seconds);
        }
}
