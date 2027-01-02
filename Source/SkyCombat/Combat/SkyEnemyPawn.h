// Enemy jet: the same flight and weapons as the player, flown by FSkyPilot.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "SkyPilot.h"
#include "SkyEnemyPawn.generated.h"

class ASkyBattlefield;
class USkyCombatantComponent;
class USkyFlightMovementComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** Where and how an enemy appears. */
struct FSkyArrival
{
    /** Distance from the player (m). */
    float Nearest = 2600.f;
    float Farthest = 3800.f;
    /** In plain view ahead, flying away: an invitation to give chase. Otherwise from anywhere in front. */
    bool bInView = false;
    FSkyPilotSkill Skill;
    /** See USkyCombatantComponent. */
    float AimAssist = 2.5f;
    float GunSpread = 0.6f;
    float LockTime = 1.5f;
};

UCLASS()
class SKYCOMBAT_API ASkyEnemyPawn : public APawn
{
    GENERATED_BODY()

public:
    ASkyEnemyPawn();

    /** Made by Tools/blender/build_models.py and Tools/import_models.py. */
    UPROPERTY(EditAnywhere, Category = "Model")
    TSoftObjectPtr<UStaticMesh> JetModel;

    UPROPERTY(EditAnywhere, Category = "Model")
    TSoftObjectPtr<UStaticMesh> FlameModel;

    virtual void Tick(float DeltaTime) override;
    virtual UPawnMovementComponent* GetMovementComponent() const override;

    /** Appears with full health a few kilometres from the player, in clear air. */
    void Arrive(const FSkyArrival& Arrival);
    /** Appears next to another one, on the same course. Number counts the companions of that leader from 1. */
    void ArriveBeside(const ASkyEnemyPawn& Leader, int32 Number, const FSkyArrival& Arrival);

    /** Destroys it as if hit, for testing. */
    UFUNCTION(BlueprintCallable, Category = "Combat")
    void ShootDown();

    const FSkyPilot& GetPilot() const { return Pilot; }
    USkyCombatantComponent* GetCombatant() const { return Combatant; }

protected:
    virtual void BeginPlay() override;

private:
    void Begin(const FVector& Place, double Heading, const FSkyArrival& Arrival);
    void Fall(float DeltaTime);
    void UpdateTrail(float DeltaTime);

    UPROPERTY(VisibleAnywhere, Category = "Components")
    TObjectPtr<UStaticMeshComponent> Body;

    UPROPERTY(VisibleAnywhere, Category = "Components")
    TArray<TObjectPtr<UStaticMeshComponent>> Flames;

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
    FVector TipEnds[2] = { FVector::ZeroVector, FVector::ZeroVector };
    float SinceCloud = 100.f;
};
