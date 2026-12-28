#pragma once
#include "Components/SynthComponent.h"
#include "GameFramework/Actor.h"
#include <atomic>
#include "Music.generated.h"

/** Composes the soundtrack as it plays: slow chords, a bass and stray bells, with a heartbeat under them when a boss is awake. No two minutes repeat. */
class FScore
{
public:
    enum ETune { Planet, Hall, Water, Garden, Sky, Tunes };
    /** Set by the game, read by the sound thread. */
    std::atomic<int32> Tune{Planet};
    std::atomic<float> Tension{0}, Volume{0};

    void Begin(int32 InRate);
    /** Writes stereo frames. */
    void Render(float* Out, int32 Frames);

private:
    struct FNote { double Phase = 0, Step = 0; float Loud = 0, Fade = 0, Pan = 0.5f, Rise = 0; };
    struct FBank { double Phase[4][2] = {}, Bass = 0; float Hz[4] = {}, BassHz = 0, Level = 0; };
    struct FEcho { TArray<float> Line; int32 At = 0; float Dull = 0; };
    void NextChord();
    void Strike(TArray<FNote>& Notes, int32& Next, float Midi, float Loud, float Seconds);
    static float Comb(FEcho& E, float In);
    static float Pass(FEcho& E, float In);

    int32 Rate = 48000, Now = Planet, Chord = -1, Front = 0, NextBell = 0, NextPluck = 0, Step = 0;
    float Tense = 0, Loud = 0, UntilChord = 0, UntilBell = 3, UntilStep = 0, Thump = 0, ThumpAge = 1;
    double Time = 0, ThumpPhase = 0;
    FBank Banks[2];
    TArray<FNote> Bells, Plucks;
    FEcho Combs[2][4], Passes[2][2];
    FRandomStream Dice{7};
};

UCLASS()
class UScoreComponent : public USynthComponent
{
    GENERATED_BODY()
public:
    FScore Score;
protected:
    virtual bool Init(int32& SampleRate) override;
    virtual int32 OnGenerateAudio(float* Out, int32 NumSamples) override;
};

/** Picks the tune for where the player is, plays Carl's voice over it, and keeps both down while the player talks. */
UCLASS()
class AMusic : public AActor
{
    GENERATED_BODY()
public:
    AMusic();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    /** The words Carl may set the music to, from silent to loud. */
    static const TArray<FString>& Levels();
    /** Plays Carl's speech, 16-bit mono, after whatever he is still saying. The music dips under it. */
    void Speak(const TArray<uint8>& Pcm, int32 Rate);
    /** Cuts him off. */
    void Hush();

private:
    /** -MusicTest=FOLDER writes every tune to a file, calm and tense, and quits. */
    void WriteTunes(const FString& Folder);
    UPROPERTY() TObjectPtr<UScoreComponent> Synth;
    UPROPERTY() TObjectPtr<class UAudioComponent> Speech;
    UPROPERTY() TObjectPtr<class USoundWaveProcedural> Words;
    double SpeaksUntil = -1;
};
