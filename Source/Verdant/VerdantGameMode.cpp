#include "VerdantGameMode.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "BellYard.h"
#include "HospitalFlow.h"
#include "Cistern.h"
#include "Companion.h"
#include "Garden.h"
#include "Music.h"
#include "PlanetWorld.h"
#include "Sluice.h"
#include "Stonehenge.h"
#include "Windward.h"
#include "VerdantHUD.h"
#include "Wanderer.h"
#include "WardenHall.h"

AVerdantGameMode::AVerdantGameMode() { DefaultPawnClass = AWanderer::StaticClass(); HUDClass = AVerdantHUD::StaticClass(); PlayerControllerClass = AVerdantController::StaticClass(); }

void AVerdantGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
    if (FParse::Param(FCommandLine::Get(), TEXT("Hospital")) && AHospitalFlowHUD::NeedsOpening())
    {
        DefaultPawnClass = AHospitalVisitor::StaticClass();
        HUDClass = AHospitalFlowHUD::StaticClass();
    }
    else Planet = GetWorld()->SpawnActor<APlanetWorld>();
    // Uncapped, the picture keeps the graphics card full and Carl's mind has to fight it for time.
    GEngine->SetMaxFPS(100);
}

void AVerdantGameMode::RestartPlayer(AController* NewPlayer)
{
    if (!Planet)
    {
        APlayerController* PC = Cast<APlayerController>(NewPlayer);
        if (AHospitalFlowHUD* Opening = PC ? PC->GetHUD<AHospitalFlowHUD>() : nullptr)
            Opening->Enter(*this);
        return;
    }
    // The ground must exist before anyone stands on it.
    Planet->EnsureBuilt();
    RestartPlayerAtTransform(NewPlayer, FTransform(FRotator(0, 25, 0), FVector(0, 0, Planet->HeightAt(0, 0) + 150)));
    if (!UGameplayStatics::GetActorOfClass(this, AWardenHall::StaticClass())) { GetWorld()->SpawnActor<AWardenHall>(); GetWorld()->SpawnActor<ACistern>(); GetWorld()->SpawnActor<AGarden>(); GetWorld()->SpawnActor<ASluice>(); GetWorld()->SpawnActor<AWindward>(); GetWorld()->SpawnActor<ABellYard>(); GetWorld()->SpawnActor<AStonehenge>(); GetWorld()->SpawnActor<AMusic>(); }
    if (!Carl) Carl = GetWorld()->SpawnActor<ACompanion>(FVector(560, -120, Planet->HeightAt(560, -120) + 120), FRotator(0, 210, 0));
    if (APlayerController* PC = Cast<APlayerController>(NewPlayer); PC && Carl && FParse::Param(FCommandLine::Get(), TEXT("WatchCarl"))) PC->SetViewTarget(Carl);
}
