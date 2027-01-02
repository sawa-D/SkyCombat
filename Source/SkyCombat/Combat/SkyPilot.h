// Computer pilot: decides where to fly and when to shoot. Works on any aircraft with a flight movement and a combatant component.

#pragma once

#include "CoreMinimal.h"

class ASkyBattlefield;
class USkyCombatantComponent;
class USkyFlightMovementComponent;

struct FSkyPilotSkill
{
    /** Nose error (deg) within which it shoots, and seconds of firing and pausing. */
    float FireAngle = 3.f;
    /** Distance (cm) from which it fires the gun. */
    float GunRange = 110000.f;
    float BurstTime = 0.7f;
    float PauseTime = 1.2f;
    /** Seconds between missiles. */
    float MissileInterval = 9.f;
    /** Seconds after the start during which it does not shoot. */
    float PeaceTime = 6.f;
    /** Chance of running for a cloud, rather than turning hard, when attacked. */
    float CloudLove = 0.45f;
    /** Chance of braking hard so that a pursuer close behind flies past. */
    float BrakeLove = 0.35f;
};

class SKYCOMBAT_API FSkyPilot
{
public:
    FSkyPilotSkill Skill;

    enum class EState : uint8 { Chase, Search, Evade, Pass };

    void Reset();

    /** Sets the flight controls, the trigger and missiles for this frame. */
    void Fly(float DeltaTime, USkyFlightMovementComponent& Movement, USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield);

    EState GetState() const { return State; }

private:
    void ChooseState(const USkyFlightMovementComponent& Movement, const USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield);
    void StartEvading(const USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield);
    void Enter(EState NewState);
    void Steer(USkyFlightMovementComponent& Movement, const FVector& Location, const FRotator& Rotation, FVector Direction) const;
    void Shoot(float DeltaTime, USkyCombatantComponent& Self);
    /** Comes at the foe from the side away from a companion, and keeps clear of it. */
    FVector Flank(const USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield, const FVector& Aim) const;
    FVector KeepClear(const USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield, const FVector& Direction) const;
    /** A point inside a nearby cloud, ahead rather than behind. */
    bool FindCloud(const USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield, FVector& OutPoint) const;
    /** A direction that leads out of the cloud soonest. */
    FVector FindWayOut(const USkyCombatantComponent& Self, const ASkyBattlefield& Battlefield) const;

    EState State = EState::Search;
    float StateTime = 0.f;
    float TotalTime = 0.f;
    float EvadeTime = 0.f;
    float NextEvade = 0.f;
    float JinkTime = 0.f;
    float SinceSeen = 1000.f;
    float BurstLeft = 0.f;
    float PauseLeft = 0.f;
    float MissileWait = 0.f;
    float WayOutTime = 0.f;
    bool bToCloud = false;
    bool bBraking = false;
    bool bLeavingCloud = false;
    FVector LastSeen = FVector::ZeroVector;
    FVector Goal = FVector::ZeroVector;
    FVector BreakDirection = FVector::ForwardVector;
    FVector WayOut = FVector::UpVector;
};
