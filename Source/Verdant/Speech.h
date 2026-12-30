#pragma once
#include "CoreMinimal.h"

class APlayerController;

/** Holding T, for the hospital: Voxtype writes what was said to a file, as it does for Carl. */
class FSpeech
{
public:
    /** Call every frame. Returns the words once, when they have arrived. */
    FString Tick(APlayerController& PC);
    void Cancel();
    /** Voxtype is running, so the player can be asked something. */
    bool IsReady() const { return bReady; }
    bool IsListening() const { return bTalking; }
    /** Talking, or waiting for the words. */
    bool IsBusy() const { return bAwaiting; }

private:
    void Run(const TCHAR* Command, double Now);
    bool bTalking = false, bHandsFree = false, bAwaiting = false, bReady = false, bWorking = false;
    double TalkAt = 0, BusyAt = 0, LookAt = 0;
};
