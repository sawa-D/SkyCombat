// Enemy jet: the same flight and weapons as the player, flown by FSkyPilot.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "SkyPilot.h"
#include "SkyEnemyPawn.generated.h"

class ASkyBattlefield;
class USkyCombatantComponent;
class USkyFlightMovementComponent;
class UStaticMeshComponent;

UCLASS()
class SKYCOMBAT_API ASkyEnemyPawn : public APawn
{
    GENERATED_BODY()

public:
    ASkyEnemyPawn();

    /** Seconds from being shot down until the next enemy arrives. */
    UPROPERTY(EditAnywhere, Category = "Combat")
    float RespawnDelay = 7.f;

    virtual void Tick(float DeltaTime) override;
    virtual UPawnMovementComponent* GetMovementComponent() const override;

    /** Appears with full health a few kilometres from the player, in clear air. */
    void Arrive();

    const FSkyPilot& GetPilot() const { return Pilot; }

    /** How many have been shot down since play started. */
    int32 TimesDowned = 0;

protected:
    virtual void BeginPlay() override;

private:
    void Fall(float DeltaTime);
    void UpdateTrail(float DeltaTime);

    UPROPERTY(VisibleAnywhere, Category = "Components")
    TObjectPtr<UStaticMeshComponent> Body;

    UPROPERTY(VisibleAnywhere, Category = "Components")
    TObjectPtr<USkyFlightMovementComponent> FlightMovement;

    UPROPERTY(VisibleAnywhere, Category = "Components")
    TObjectPtr<USkyCombatantComponent> Combatant;

    UPROPERTY(Transient)
    TObjectPtr<ASkyBattlefield> Battlefield;

    FSkyPilot Pilot;
    /** Seconds since being shot down; negative while flying. */
    float DownTime = -1.f;
    float FallTime = 3.f;
    double TrailDistance = 0.0;
    FVector TrailEnd = FVector::ZeroVector;
    float SinceCloud = 100.f;
    bool bFirstArrival = true;
    bool bPlayerWasDown = false;
};
