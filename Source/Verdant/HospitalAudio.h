#pragma once

#include "CoreMinimal.h"

class UWorld;

/** Small, offline bedside sounds. Cue 0 is a door knock; cue 1 is a power-on hum. */
namespace HospitalAudio
{
    void Wake(UWorld* World);
    void Cue(UWorld* World, int32 N);
}
