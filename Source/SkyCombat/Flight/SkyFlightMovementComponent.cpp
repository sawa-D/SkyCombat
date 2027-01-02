#include "SkyFlightMovementComponent.h"

void USkyFlightMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

    if (DeltaTime <= 0.f || ShouldSkipUpdate(DeltaTime) || !UpdatedComponent)
    {
        return;
    }

    const float PreviousSpeed = ForwardSpeed;
    UpdateAngularVelocity(DeltaTime);

    // Right-multiplying applies the rotation in body space.
    const FQuat DeltaRotation = (CurrentAngularVelocity * DeltaTime).Quaternion();
    FQuat NewRotation = (UpdatedComponent->GetComponentQuat() * DeltaRotation).GetNormalized();
    UpdateFall(DeltaTime, NewRotation);
    const FVector Forward = NewRotation.GetForwardVector();

    // Speed: thrust or brake, plus gravity along the nose (climbing slows, diving accelerates).
    CurrentThrottle = FMath::FInterpTo(CurrentThrottle, ThrottleInput * (1.f - BrakeInput), DeltaTime, Tuning.ThrottleResponse);
    CurrentBrake = FMath::FInterpTo(CurrentBrake, BrakeInput, DeltaTime, Tuning.ThrottleResponse * 2.f);
    const float Thrust = CurrentThrottle * Tuning.EnginePower;
    const float GravityAlongNose = GetGravityZ() * Forward.Z * Tuning.GravityInfluence;
    ForwardSpeed += (Thrust + GravityAlongNose - CurrentBrake * Tuning.BrakePower) * DeltaTime;

    // Quadratic drag, integrated implicitly so it stays stable at low frame rates.
    // Less of it with the engine at idle; all of it at full throttle, which leaves the top speed as it is.
    const float Drag = Tuning.Drag * FMath::Lerp(Tuning.CoastDrag, 1.f, CurrentThrottle) * (1.f + Icing * Tuning.IceDrag);
    ForwardSpeed = FMath::Max(ForwardSpeed, 0.f);
    ForwardSpeed /= 1.f + Drag * ForwardSpeed * DeltaTime;
    ForwardSpeed = FMath::Clamp(ForwardSpeed, Tuning.MinSpeed, FMath::Max(Tuning.MinSpeed, Tuning.MaxSpeed));
    ForwardAcceleration = (ForwardSpeed - PreviousSpeed) / DeltaTime;

    Velocity = Forward * ForwardSpeed + FallVelocity;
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

float USkyFlightMovementComponent::GetLift() const
{
    return Tuning.StallSpeed > 0.f ? FMath::SmoothStep(0.25f * Tuning.StallSpeed, Tuning.StallSpeed, ForwardSpeed) : 1.f;
}

void USkyFlightMovementComponent::UpdateFall(float DeltaTime, FQuat& Rotation)
{
    const float Lift = GetLift();
    if (Lift >= 1.f && FallVelocity.IsNearlyZero(1.0))
    {
        FallVelocity = FVector::ZeroVector;
        return;
    }

    // The nose drops, but not past about 50 deg down, so that it is easy to recover.
    const FVector Nose = Rotation.GetForwardVector();
    const FVector Axis = (Nose ^ FVector::DownVector).GetSafeNormal(UE_SMALL_NUMBER, Rotation.GetRightVector());
    const float Room = FMath::Clamp((Nose.Z + 0.77) / 0.3, 0.0, 1.0);
    Rotation = (FQuat(Axis, FMath::DegreesToRadians(Tuning.StallNoseDrop * (1.f - Lift) * Room * DeltaTime)) * Rotation).GetNormalized();

    // Gravity pulls down as far as the wings do not carry; drag limits the fall.
    FallVelocity.Z += GetGravityZ() * (1.f - Lift) * DeltaTime;
    FallVelocity /= 1.0 + Tuning.Drag * FallVelocity.Size() * DeltaTime;

    // Falling nose first turns into forward speed, unless the brake holds it back.
    const FVector Forward = Rotation.GetForwardVector();
    const double Gained = FMath::Max(0.0, FallVelocity | Forward) * FMath::Min(1.f, DeltaTime * (1.f - CurrentBrake));
    FallVelocity -= Forward * Gained;
    ForwardSpeed += Gained;
    // Wings that carry again catch the fall.
    FallVelocity *= FMath::Max(0.f, 1.f - 1.5f * Lift * DeltaTime);
}

void USkyFlightMovementComponent::Restart(float Speed)
{
    Halt();
    ForwardSpeed = Speed;
    SetComponentTickEnabled(true);
}

void USkyFlightMovementComponent::Halt()
{
    SetComponentTickEnabled(false);
    ForwardSpeed = ForwardAcceleration = 0.f;
    CurrentThrottle = CurrentBrake = 0.f;
    ClimbRate = TurnRate = 0.f;
    RollInput = 0.f;
    bTurnAssist = true;
    CurrentAngularVelocity = FRotator::ZeroRotator;
    FallVelocity = FVector::ZeroVector;
    Velocity = FVector::ZeroVector;
    UpdateComponentVelocity();
}

void USkyFlightMovementComponent::UpdateAngularVelocity(float DeltaTime)
{
    const float Authority = GetControlAuthority();
    const float Response = Tuning.ControlResponsiveness * FMath::Lerp(1.f, 0.35f, Icing * Tuning.IceControlLoss);
    // The longer the control is held the same way, the more of the pitch rate it gets.
    PitchHeldTime = PitchInput * PitchHeldInput > 0.f ? PitchHeldTime + DeltaTime : 0.f;
    PitchHeldInput = PitchInput;
    const float PitchLimit = Tuning.PitchBuildTime > 0.f ? FMath::Lerp(Tuning.PitchStart, 1.f, FMath::Min(PitchHeldTime / Tuning.PitchBuildTime, 1.f)) : 1.f;
    const float PitchResponse = Response * (PitchInput == 0.f ? Tuning.PitchStopBoost : 1.f);
    const float PitchTarget = FMath::Clamp(PitchInput, -PitchLimit, PitchLimit) * Tuning.MaxPitchRate * Authority;
    const float YawTarget = YawInput * Tuning.MaxYawRate * Authority;
    FRotator& Rates = CurrentAngularVelocity;

    const float Bank = FRotator::NormalizeAxis(UpdatedComponent->GetComponentRotation().Roll);
    const bool bInverted = FMath::Abs(Bank) > 90.f;
    // Inverted, the climb axis flips so that a loop carries on over the top.
    const float Upright = bInverted ? -1.f : 1.f;
    float BankSin, BankCos;
    FMath::SinCos(&BankSin, &BankCos, FMath::DegreesToRadians(Bank));

    if (RollInput != 0.f)
    {
        bTurnAssist = false;
    }
    else if (TurnInput != 0.f && !bTurnAssist)
    {
        // Carry the current motion over so that taking control does not jerk.
        bTurnAssist = true;
        ClimbRate = (Rates.Pitch * BankCos - Rates.Yaw * BankSin) * Upright;
        TurnRate = Rates.Pitch * BankSin + Rates.Yaw * BankCos;
    }

    // Rates are interpolated separately because RInterpTo would wrap beyond 180 deg/s.
    if (!bTurnAssist)
    {
        Rates.Pitch = FMath::FInterpTo(Rates.Pitch, PitchTarget, DeltaTime, PitchResponse);
        Rates.Yaw = FMath::FInterpTo(Rates.Yaw, YawTarget, DeltaTime, Response);
        Rates.Roll = FMath::FInterpTo(Rates.Roll, RollInput * Tuning.MaxRollRate * Authority, DeltaTime, Response);
        return;
    }

    // "Left" and "level" lose their meaning near vertical, so the assist fades out there.
    const float Horizontal = UpdatedComponent->GetForwardVector().Size2D();
    const float Weight = FMath::SmoothStep(0.2f, 0.5f, Horizontal);

    // Smooth the turn and climb as seen against the horizon, then convert with the current bank.
    // Smoothing the body rates instead would lag behind the bank and make turns lose height.
    ClimbRate = FMath::FInterpTo(ClimbRate, PitchTarget, DeltaTime, PitchResponse);
    TurnRate = FMath::FInterpTo(TurnRate, (TurnInput * Tuning.AssistedTurnRate * Authority + YawTarget) * Weight, DeltaTime, Response);
    Rates.Pitch = ClimbRate * BankCos * Upright + TurnRate * BankSin;
    Rates.Yaw = -ClimbRate * BankSin * Upright + TurnRate * BankCos;

    // Hold the bank for the turn, or level the wings. Not while pulling through a loop, which rolling would break up.
    float RollTarget = 0.f;
    if (!bInverted || PitchInput == 0.f)
    {
        const float BankError = FRotator::NormalizeAxis(TurnInput * Tuning.AssistedBankAngle - Bank);
        // Half the control response settles quickly with almost no overshoot.
        RollTarget = BankError * Response * 0.5f;
        // Turning while climbing or diving also changes the bank; cancel that.
        RollTarget -= TurnRate * UpdatedComponent->GetForwardVector().Z / FMath::Max(Horizontal, 0.2f);
        RollTarget = FMath::Clamp(RollTarget, -Tuning.MaxRollRate, Tuning.MaxRollRate) * Weight * Authority;
    }
    Rates.Roll = FMath::FInterpTo(Rates.Roll, RollTarget, DeltaTime, Response);
}

void USkyFlightMovementComponent::UpdateIcing(float CloudDensity, float DeltaTime)
{
    // Thin cloud neither builds nor melts much, so brushing past an edge is safe.
    const float Rate = CloudDensity > 0.f ? CloudDensity / Tuning.IceBuildTime : -1.f / Tuning.IceMeltTime;
    Icing = FMath::Clamp(Icing + Rate * DeltaTime, 0.f, 1.f);
}

float USkyFlightMovementComponent::GetTurnFraction() const
{
    auto Fraction = [](float Value, float Max)
    {
        return Max > 0.f ? Value / Max : 0.f;
    };
    // With the assist, follow the turn alone so that levelling the wings does not swing the view the other way.
    const float Turn = bTurnAssist
        ? Fraction(TurnRate, Tuning.AssistedTurnRate)
        : Fraction(CurrentAngularVelocity.Yaw, Tuning.MaxYawRate) + Fraction(CurrentAngularVelocity.Roll, Tuning.MaxRollRate);
    return FMath::Clamp(Turn, -1.f, 1.f);
}

float USkyFlightMovementComponent::GetSpeedFraction() const
{
    const float Range = Tuning.MaxSpeed - Tuning.MinSpeed;
    return Range > 0.f ? FMath::Clamp((Velocity.Size() - Tuning.MinSpeed) / Range, 0.f, 1.f) : 0.f;
}

float USkyFlightMovementComponent::GetTurnLoad() const
{
    // Turning acceleration is turn rate times speed; rolling does not bend the flight path.
    const float Rate = FMath::Sqrt(FMath::Square(CurrentAngularVelocity.Pitch) + FMath::Square(CurrentAngularVelocity.Yaw));
    const float MaxLoad = Tuning.FullLoadTurnRate * Tuning.MaxSpeed;
    return MaxLoad > 0.f ? FMath::Clamp(Rate * ForwardSpeed / MaxLoad, 0.f, 1.f) : 0.f;
}

float USkyFlightMovementComponent::GetControlAuthority() const
{
    const float IceFactor = 1.f - 0.6f * Icing * Tuning.IceControlLoss;
    if (Tuning.ControlAuthoritySpeedThreshold <= 0.f)
    {
        return IceFactor;
    }

    const float Alpha = FMath::Clamp(ForwardSpeed / Tuning.ControlAuthoritySpeedThreshold, 0.f, 1.f);
    return FMath::Lerp(Tuning.MinControlAuthority, 1.f, Alpha) * IceFactor;
}
