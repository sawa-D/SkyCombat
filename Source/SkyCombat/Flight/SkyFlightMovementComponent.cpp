#include "SkyFlightMovementComponent.h"

void USkyFlightMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    if (DeltaTime <= 0.f || ShouldSkipUpdate(DeltaTime) || !UpdatedComponent)
    {
        return;
    }

    // Rotation. Components are interpolated separately because RInterpTo would wrap rates beyond 180 deg/s.
    const float Authority = GetControlAuthority();
    const float Response = Tuning.ControlResponsiveness;
    CurrentAngularVelocity.Pitch = FMath::FInterpTo(CurrentAngularVelocity.Pitch, PitchInput * Tuning.MaxPitchRate * Authority, DeltaTime, Response);
    CurrentAngularVelocity.Yaw = FMath::FInterpTo(CurrentAngularVelocity.Yaw, YawInput * Tuning.MaxYawRate * Authority, DeltaTime, Response);
    CurrentAngularVelocity.Roll = FMath::FInterpTo(CurrentAngularVelocity.Roll, RollInput * Tuning.MaxRollRate * Authority, DeltaTime, Response);

    // Right-multiplying applies the rotation in body space.
    const FQuat DeltaRotation = (CurrentAngularVelocity * DeltaTime).Quaternion();
    const FQuat NewRotation = (UpdatedComponent->GetComponentQuat() * DeltaRotation).GetNormalized();
    const FVector Forward = NewRotation.GetForwardVector();

    const float PreviousSpeed = ForwardSpeed;

    // Speed: thrust, plus gravity along the nose (climbing slows, diving accelerates).
    CurrentThrottle = FMath::FInterpTo(CurrentThrottle, ThrottleInput, DeltaTime, Tuning.ThrottleResponse);
    const float Thrust = CurrentThrottle * Tuning.EnginePower;
    const float GravityAlongNose = GetGravityZ() * Forward.Z * Tuning.GravityInfluence;
    ForwardSpeed += (Thrust + GravityAlongNose) * DeltaTime;

    // Quadratic drag, integrated implicitly so it stays stable at low frame rates.
    ForwardSpeed /= 1.f + Tuning.Drag * FMath::Abs(ForwardSpeed) * DeltaTime;
    ForwardSpeed = FMath::Clamp(ForwardSpeed, Tuning.MinSpeed, FMath::Max(Tuning.MinSpeed, Tuning.MaxSpeed));
    ForwardAcceleration = (ForwardSpeed - PreviousSpeed) / DeltaTime;

    // Always fly toward the nose.
    Velocity = Forward * ForwardSpeed;
    const FVector Delta = Velocity * DeltaTime;

    FHitResult Hit(1.f);
    SafeMoveUpdatedComponent(Delta, NewRotation, true, Hit);
    if (Hit.IsValidBlockingHit())
    {
        HandleImpact(Hit, DeltaTime, Delta);
        SlideAlongSurface(Delta, 1.f - Hit.Time, Hit.Normal, Hit, true);
    }

    UpdateComponentVelocity();
}

float USkyFlightMovementComponent::GetControlAuthority() const
{
    if (Tuning.ControlAuthoritySpeedThreshold <= 0.f)
    {
        return 1.f;
    }

    const float Alpha = FMath::Clamp(ForwardSpeed / Tuning.ControlAuthoritySpeedThreshold, 0.f, 1.f);
    return FMath::Lerp(Tuning.MinControlAuthority, 1.f, Alpha);
}
