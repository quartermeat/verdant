#include "Speech.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"

namespace
{
    FString Folder() { return FPlatformMisc::GetEnvironmentVariable(TEXT("XDG_RUNTIME_DIR")); }
    FString WordsFile() { return Folder() / TEXT("verdant-words.txt"); }
}

void FSpeech::Run(const TCHAR* Command, double Now)
{
    const bool bStart = FCString::Strcmp(Command, TEXT("start")) == 0, bStop = FCString::Strcmp(Command, TEXT("stop")) == 0;
    if (!bStop) IFileManager::Get().Delete(*WordsFile(), false, false, true);
    const FString Line = FString::Printf(TEXT("voxtype record %s"), Command) + (bStart ? FString::Printf(TEXT(" \"--file=%s\""), *WordsFile()) : FString());
    FProcHandle Process = FPlatformProcess::CreateProc(TEXT("/usr/bin/env"), *Line, true, true, true, nullptr, 0, nullptr, nullptr);
    FPlatformProcess::CloseProc(Process);
    bTalking = bStart;
    bHandsFree = false;
    bAwaiting = bStart || bStop;
    if (bStart) TalkAt = Now;
    BusyAt = Now;
}

void FSpeech::Cancel() { if (bAwaiting) Run(TEXT("cancel"), FPlatformTime::Seconds()); }

FString FSpeech::Tick(APlayerController& PC)
{
    const double Now = FPlatformTime::Seconds();
    if (Now >= LookAt)
    {
        LookAt = Now + 0.04;
        FString State;
        if (Folder().IsEmpty() || !FFileHelper::LoadFileToString(State, *(Folder() / TEXT("voxtype/state")), FFileHelper::EHashOptions::None, FILEREAD_Silent)) State.Reset();
        State.TrimStartAndEndInline();
        bReady = !State.IsEmpty();
        bWorking = bReady && State != TEXT("idle");
        // Voxtype stops by itself after a long recording.
        if (State == TEXT("idle") && Now - TalkAt > 1) bTalking = false;
    }
    const bool bPressed = PC.WasInputKeyJustPressed(EKeys::T);
    if (bTalking)
    {
        // Whoever turns to another program is no longer answering.
        if (!FSlateApplication::Get().IsActive()) Run(TEXT("cancel"), Now);
        else if (bHandsFree ? bPressed : !PC.IsInputKeyDown(EKeys::T))
        {
            // A quick tap keeps listening until the next one.
            if (bHandsFree || Now - TalkAt > 0.35) Run(TEXT("stop"), Now);
            else bHandsFree = true;
        }
        return FString();
    }
    if (bAwaiting)
    {
        if (bWorking) { BusyAt = Now; return FString(); }
        FString Words;
        FFileHelper::LoadFileToString(Words, *WordsFile(), FFileHelper::EHashOptions::None, FILEREAD_Silent);
        Words = Words.Replace(TEXT("\n"), TEXT(" ")).TrimStartAndEnd();
        if (Words.IsEmpty() && Now - BusyAt < 2) return FString();
        bAwaiting = false;
        IFileManager::Get().Delete(*WordsFile(), false, false, true);
        return Words;
    }
    if (bPressed && bReady && !bWorking) Run(TEXT("start"), Now);
    return FString();
}
