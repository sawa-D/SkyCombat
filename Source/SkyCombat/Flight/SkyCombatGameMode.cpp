#include "SkyCombatGameMode.h"

#include "../Combat/SkyEnemyPawn.h"
#include "SkyFlightHUD.h"
#include "SkyFlightPawn.h"

ASkyCombatGameMode::ASkyCombatGameMode()
{
    DefaultPawnClass = ASkyFlightPawn::StaticClass();
    HUDClass = ASkyFlightHUD::StaticClass();
}

void ASkyCombatGameMode::StartPlay()
{
    Super::StartPlay();
    // It places itself relative to the player, who is already in the air by now.
    GetWorld()->SpawnActor<ASkyEnemyPawn>();
}

APawn* ASkyCombatGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
    FTransform AirTransform = SpawnTransform;
    AirTransform.AddToTranslation(FVector(0.f, 0.f, StartAltitude));
    return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, AirTransform);
}
