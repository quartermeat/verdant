#include "HospitalAudio.h"

#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Music.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
    constexpr int32 EffectRate = 24000;
    constexpr int32 SpeechRate = 22050; // Joe Piper model's native rate.

    void PlayEffect(UWorld* World, const TArray<int16>& Samples)
    {
        if (!World || Samples.IsEmpty()) return;

        USoundWaveProcedural* Wave = NewObject<USoundWaveProcedural>(World);
        if (!Wave) return;
        Wave->NumChannels = 1;
        Wave->SetSampleRate(EffectRate);
        Wave->Duration = float(Samples.Num()) / EffectRate;
        Wave->bLooping = false;
        Wave->SoundGroup = SOUNDGROUP_Effects;
        Wave->QueueAudio(reinterpret_cast<const uint8*>(Samples.GetData()), Samples.Num() * sizeof(int16));
        UGameplayStatics::PlaySound2D(World, Wave, 0.35f);
    }

    TArray<int16> Knock()
    {
        // Three uneven strikes: a dull wood resonance with a short, noisy attack.
        TArray<int16> Samples;
        Samples.SetNumZeroed(EffectRate);
        uint32 NoiseState = 0x937a412u;
        const float Starts[] = {0.06f, 0.31f, 0.60f};
        const float Strengths[] = {1.f, 0.82f, 0.92f};
        for (int32 Index = 0; Index < Samples.Num(); ++Index)
        {
            const float Time = float(Index) / EffectRate;
            float Value = 0;
            for (int32 Strike = 0; Strike < 3; ++Strike)
            {
                const float Age = Time - Starts[Strike];
                if (Age < 0 || Age > 0.18f) continue;
                NoiseState = NoiseState * 1664525u + 1013904223u;
                const float Noise = float(int32((NoiseState >> 16) & 0xffffu) - 32768) / 32768.f;
                const float Attack = FMath::Min(1.f, Age * 1800.f);
                Value += Strengths[Strike] * Attack *
                    (0.24f * FMath::Exp(-42.f * Age) * Noise +
                     0.40f * FMath::Exp(-27.f * Age) * FMath::Sin(UE_TWO_PI * 145.f * Age) +
                     0.14f * FMath::Exp(-42.f * Age) * FMath::Sin(UE_TWO_PI * 263.f * Age));
            }
            Samples[Index] = int16(FMath::Clamp(Value, -0.8f, 0.8f) * 32767.f);
        }
        return Samples;
    }

    TArray<int16> PowerOn()
    {
        // A single mechanical spin-up, without discrete pitches or a repeating motif.
        constexpr float Seconds = 0.72f;
        TArray<int16> Samples;
        Samples.SetNumZeroed(FMath::RoundToInt(EffectRate * Seconds));
        float Phase = 0;
        for (int32 Index = 0; Index < Samples.Num(); ++Index)
        {
            const float Time = float(Index) / EffectRate;
            const float Rise = FMath::Min(1.f, Time / 0.12f);
            const float Fall = FMath::Min(1.f, (Seconds - Time) / 0.18f);
            const float Envelope = Rise * Fall;
            const float Frequency = 68.f + 115.f * FMath::Min(1.f, Time / 0.42f);
            Phase += UE_TWO_PI * Frequency / EffectRate;
            const float Motor = FMath::Sin(Phase) + 0.22f * FMath::Sin(2.f * Phase);
            const float Value = 0.27f * Envelope * Motor;
            Samples[Index] = int16(FMath::Clamp(Value, -0.8f, 0.8f) * 32767.f);
        }
        return Samples;
    }
}

void HospitalAudio::Wake(UWorld* World)
{
    if (!World) return;
    AMusic* Music = Cast<AMusic>(UGameplayStatics::GetActorOfClass(World, AMusic::StaticClass()));
    if (!Music) return;

    const FString Path = FPaths::ProjectDir() / TEXT("World/HospitalStayed.pcm");
    TArray<uint8> Pcm;
    if (!FFileHelper::LoadFileToArray(Pcm, *Path) || Pcm.Num() < 2 || (Pcm.Num() & 1) != 0) return;
    Music->Speak(Pcm, SpeechRate);
}

void HospitalAudio::Cue(UWorld* World, int32 N)
{
    if (!World) return;
    if (N == 0) PlayEffect(World, Knock());
    else if (N == 1) PlayEffect(World, PowerOn());
}
