// Default game mode: starts the player in the air in an ASkyFlightPawn.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SkyCombatGameMode.generated.h"

UCLASS()
class SKYCOMBAT_API ASkyCombatGameMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ASkyCombatGameMode();

    /** Height (cm) added above the PlayerStart. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight", meta = (ClampMin = "0"))
    float StartAltitude = 30000.f;

    /** Adds the enemy. */
    virtual void StartPlay() override;

protected:
    virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;
};
