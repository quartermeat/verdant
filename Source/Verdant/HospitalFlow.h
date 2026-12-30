#pragma once
#include "GameFramework/HUD.h"
#include "Speech.h"
#include "GameFramework/Pawn.h"
#include "HospitalFlow.generated.h"

class AVerdantGameMode;

// The visitor has no mining tool, voice controls or knowledge of the planet.
UCLASS()
class AHospitalVisitor : public APawn
{
    GENERATED_BODY()
public:
    AHospitalVisitor();
    void Walk(APlayerController& PC, float Seconds);
    void Sit(APlayerController& PC);
    void Arrive(APlayerController& PC);
    bool bSeated = false;

private:
    UPROPERTY() TObjectPtr<class UCameraComponent> Eyes;
};

// A separate HUD keeps even the talk-key polling out of the hospital.
UCLASS()
class AHospitalFlowHUD : public AHUD
{
    GENERATED_BODY()
public:
    AHospitalFlowHUD();
    static bool NeedsOpening();
    void Enter(AVerdantGameMode& Mode);
    virtual void Tick(float DeltaSeconds) override;
    virtual void DrawHUD() override;

private:
    UPROPERTY() TObjectPtr<class AHospitalVisitor> Visitor;
    UPROPERTY() TObjectPtr<class AHospitalRoom> Room;
    UPROPERTY() TObjectPtr<class AHospitalPeople> People;
    enum class EVisit { Waiting, Title, Bedside, Leaving, Sleep, Dawn };
    EVisit Phase = EVisit::Waiting;
    bool bSized = false, bOverButton = false;
    FBox2D Button = FBox2D(ForceInit);
    float Fraction = 0, PhaseTime = 0, PollIn = 0;
    bool bSpoken = false;
    FString Probe;
    FDateTime ConfigStamp = FDateTime::MinValue();
    struct FCaption
    {
        double Start, End;
        FString Text;
    };
    struct FTuning
    {
        double Duration = 110, Width = 225, Darkness = 2, Credits = 6;
        FString Title = TEXT("Welcome to Carl's world"), Button = TEXT("Start");
        TArray<FCaption> Lines;
        TArray<FString> Questions;
        double AskAt = .592, Silence = 12;
        FString Thanks;
    } Tuning;
    void ReadTuning();
    /** The room waits, still, until the player presses Start. */
    void Title(float Seconds);
    void Begin();
    /** Back to the start of the visit. Escape does this until the player wakes. */
    void ShowTitle();
    int32 Rewinds = 0;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    /** Dr. Vale asks about Carl and the clock waits. False once she is done. */
    bool Ask(float Seconds);
    void Next();
    FSpeech Speech;
    /** The question she is on, or past the last when she is done. */
    int32 Question = 0, Unanswered = 0;
    bool bAsking = false;
    double AskingSince = 0;
    float AskedFor = 0, HeardFor = -1;
    FString Heard;
    TArray<FString> Described;
    void Bedside(float Seconds);
    void Caption(const FString& Words, float Y, float Scale);
    void SleepBar(float Remaining, float Unit);
};
