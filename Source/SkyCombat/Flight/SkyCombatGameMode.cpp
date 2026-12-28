#include "SkyCombatGameMode.h"

#include "SkyFlightHUD.h"
#include "SkyFlightPawn.h"

ASkyCombatGameMode::ASkyCombatGameMode()
{
    DefaultPawnClass = ASkyFlightPawn::StaticClass();
    HUDClass = ASkyFlightHUD::StaticClass();
}

APawn* ASkyCombatGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
    FTransform AirTransform = SpawnTransform;
    AirTransform.AddToTranslation(FVector(0.f, 0.f, StartAltitude));
    return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, AirTransform);
}
