#include "VerdantGameMode.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Companion.h"
#include "PlanetWorld.h"
#include "VerdantHUD.h"
#include "Wanderer.h"
#include "WardenHall.h"

AVerdantGameMode::AVerdantGameMode() { DefaultPawnClass = AWanderer::StaticClass(); HUDClass = AVerdantHUD::StaticClass(); }

void AVerdantGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    Planet = GetWorld()->SpawnActor<APlanetWorld>();
}

void AVerdantGameMode::RestartPlayer(AController* NewPlayer)
{
    // The ground must exist before anyone stands on it.
    Planet->EnsureBuilt();
    RestartPlayerAtTransform(NewPlayer, FTransform(FRotator(0, 25, 0), FVector(0, 0, Planet->HeightAt(0, 0) + 150)));
    if (!UGameplayStatics::GetActorOfClass(this, AWardenHall::StaticClass())) GetWorld()->SpawnActor<AWardenHall>();
    if (!Carl) Carl = GetWorld()->SpawnActor<ACompanion>(FVector(560, -120, Planet->HeightAt(560, -120) + 120), FRotator(0, 210, 0));
    if (APlayerController* PC = Cast<APlayerController>(NewPlayer); PC && Carl && FParse::Param(FCommandLine::Get(), TEXT("WatchCarl"))) PC->SetViewTarget(Carl);
}
