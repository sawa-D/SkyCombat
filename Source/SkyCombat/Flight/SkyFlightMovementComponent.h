// Arcade-style flight movement: flies toward the nose, falls when too slow, with tunable thrust, drag, and control response.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PawnMovementComponent.h"
#include "SkyFlightTuning.h"
#include "SkyFlightMovementComponent.generated.h"

UCLASS(ClassGroup = (Flight), meta = (BlueprintSpawnableComponent))
class SKYCOMBAT_API USkyFlightMovementComponent : public UPawnMovementComponent
{
    GENERATED_BODY()

public:
    /** All the tunable flight numbers. Edit here (even live in PIE) to change the feel. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Flight Tuning")
    FSkyFlightTuning Tuning;

    /** Current forward airspeed (cm/s). Read-only at runtime; useful for HUD/debug. */
    UPROPERTY(BlueprintReadOnly, Category = "Flight State")
    float ForwardSpeed = 0.f;

    /** Current acceleration along the nose (cm/s^2), after thrust, gravity, drag and speed limits. */
    UPROPERTY(BlueprintReadOnly, Category = "Flight State")
    float ForwardAcceleration = 0.f;

    /** Current angular velocity being applied (deg/s), body-local (Pitch, Yaw, Roll). */
    UPROPERTY(BlueprintReadOnly, Category = "Flight State")
    FRotator CurrentAngularVelocity = FRotator::ZeroRotator;

    /** Ice on the aircraft, 0-1: controls turn sluggish and drag rises. */
    UPROPERTY(BlueprintReadOnly, Category = "Flight State")
    float Icing = 0.f;

    // -1..1 input setters (0..1 for throttle), called every frame from the owning Pawn.
    void SetPitchInput(float Value) { PitchInput = FMath::Clamp(Value, -1.f, 1.f); }
    void SetRollInput(float Value) { RollInput = FMath::Clamp(Value, -1.f, 1.f); }
    void SetYawInput(float Value) { YawInput = FMath::Clamp(Value, -1.f, 1.f); }
    /** Assisted turn: banks into the turn by itself and levels the wings on release. Using roll input switches the assist off. */
    void SetTurnInput(float Value) { TurnInput = FMath::Clamp(Value, -1.f, 1.f); }
    void SetThrottleInput(float Value) { ThrottleInput = FMath::Clamp(Value, 0.f, 1.f); }
    /** Air brake, 0..1. Wins over the throttle. */
    void SetBrakeInput(float Value) { BrakeInput = FMath::Clamp(Value, 0.f, 1.f); }

    float GetPitchInput() const { return PitchInput; }
    /** Rolling or turning to the side, whichever is used. */
    float GetSideInput() const { return RollInput != 0.f ? RollInput : TurnInput; }

    /** Ice builds up inside clouds and melts outside. Called every frame from the owning Pawn with the cloud's thickness, 0-1. */
    void UpdateIcing(float CloudDensity, float DeltaTime);

    /** How hard the aircraft is turning, -1 (left) to 1 (right). */
    float GetTurnFraction() const;

    /** Engine setting, 0-1, following the input with a short delay. */
    float GetThrottle() const { return CurrentThrottle; }

    /** Air brake, 0-1, following the input with a short delay. */
    float GetBrake() const { return CurrentBrake; }

    /** How much of the weight the wings carry: 1 in normal flight, 0 in free fall. */
    float GetLift() const;

    /** Clears all motion and carries on at this speed. */
    void Restart(float Speed);
    /** Stops dead until Restart. */
    void Halt();

    /** Airspeed as a fraction of the range from MinSpeed (0) to MaxSpeed (1). */
    float GetSpeedFraction() const;

    /** Rough G load, 0 (straight) to 1 (hardest pull at top speed): turning tighter or faster both raise it. */
    float GetTurnLoad() const;

    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
    float PitchInput = 0.f;
    float RollInput = 0.f;
    float YawInput = 0.f;
    float ThrottleInput = 0.f;
    float BrakeInput = 0.f;
    float TurnInput = 0.f;
    float CurrentThrottle = 0.f;
    float CurrentBrake = 0.f;
    /** Motion from falling (cm/s, world), on top of the motion toward the nose. */
    FVector FallVelocity = FVector::ZeroVector;

    /** On after turn input, off after roll input, so manual rolls are left alone. */
    bool bTurnAssist = true;
    /** Assisted motion against the horizon (deg/s): nose up, and turn to the right. */
    float ClimbRate = 0.f;
    /** How long, and which way, the pitch control has been held. */
    float PitchHeldTime = 0.f;
    float PitchHeldInput = 0.f;
    float TurnRate = 0.f;

    float GetControlAuthority() const;

    void UpdateAngularVelocity(float DeltaTime);
    void UpdateFall(float DeltaTime, FQuat& Rotation);
};
