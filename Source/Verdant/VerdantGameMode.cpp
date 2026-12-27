#include "VerdantGameMode.h"
#include "Engine/World.h"
#include "PlanetWorld.h"
#include "VerdantHUD.h"
#include "Wanderer.h"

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
}
