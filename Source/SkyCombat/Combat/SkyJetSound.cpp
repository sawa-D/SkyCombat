#include "SkyJetSound.h"

namespace
{
    // Distances in cm.
    constexpr double FullDistance = 20000.0;
    constexpr double SilentDistance = 350000.0;
    constexpr double SoundSpeed = 34300.0;
    /** Time the sound takes to get round the head (s). */
    constexpr float EarDelay = 0.00065f;
}

FSkyJetCue FSkyJetCue::Make(const FVector& Offset, const FVector& Velocity, float Throttle, float Muffle)
{
    const double Distance = Offset.Size();
    const FVector Direction = Offset.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
    const double Near = 1.0 - FMath::Clamp((Distance - FullDistance) / (SilentDistance - FullDistance), 0.0, 1.0);
    FSkyJetCue Cue;
    Cue.Muffle = FMath::Clamp(Muffle, 0.f, 1.f);
    Cue.Throttle = FMath::Clamp(Throttle, 0.f, 1.f);
    Cue.Level = Near * Near * (0.6f + 0.4f * Cue.Throttle) * (1.f - 0.6f * Cue.Muffle);
    Cue.Right = Direction.Y;
    Cue.Ahead = Direction.X;
    // Much milder than the real effect, so that only the fastest passes reach the limits.
    Cue.Pitch = FMath::Clamp(1.0 - 0.25 * (Velocity | Direction) / SoundSpeed, 0.7, 1.4);
    return Cue;
}

void FSkyJetSound::Aim(const FSkyJetCue& Cue)
{
    Target = Cue;
    auto Pole = [this](float Hertz) { return 1.f - FMath::Exp(-UE_TWO_PI * Hertz / Rate); };
    Glide = 1.f - FMath::Exp(-12.f / Rate);
    RoarTop = Pole(1500.f * Now.Pitch);
    RoarBottom = Pole(320.f * Now.Pitch);
    // Dull from behind, through cloud and from far away.
    const float Behind = FMath::Clamp(0.5f - 0.5f * Now.Ahead, 0.f, 1.f);
    AirPole = Pole(FMath::Lerp(6500.f, 900.f, Behind) * (1.f - 0.65f * Now.Muffle) * (0.5f + 0.5f * FMath::Min(Now.Level * 2.f, 1.f)));
    ShadowPole = Pole(900.f);
}

float FSkyJetSound::ReadDelayed(float Samples) const
{
    const float Back = FMath::Clamp(Samples, 0.f, float(DelaySize - 2));
    const int32 Whole = FMath::FloorToInt(Back);
    const float One = Delay[(Write - Whole) & (DelaySize - 1)], Two = Delay[(Write - Whole - 1) & (DelaySize - 1)];
    return FMath::Lerp(One, Two, Back - Whole);
}

void FSkyJetSound::Next(float NoiseA, float NoiseB, float& Left, float& Right)
{
    Now.Level += (Target.Level - Now.Level) * Glide;
    Now.Right += (Target.Right - Now.Right) * Glide;
    Now.Ahead += (Target.Ahead - Now.Ahead) * Glide;
    Now.Pitch += (Target.Pitch - Now.Pitch) * Glide;
    Now.Throttle += (Target.Throttle - Now.Throttle) * Glide;
    Now.Muffle += (Target.Muffle - Now.Muffle) * Glide;

    // Two whistles slightly out of tune over a fluttering roar. Rough, so that it is not taken for a warning tone.
    const float Whistle = (380.f + 190.f * Now.Throttle) * Now.Pitch;
    PhaseA = FMath::Frac(PhaseA + Whistle / Rate);
    PhaseB = FMath::Frac(PhaseB + Whistle * 1.493f / Rate);
    Flutter += (NoiseB - Flutter) * (UE_TWO_PI * 28.f / Rate);
    const float Rough = FMath::Clamp(1.f + 9.f * Flutter, 0.3f, 1.7f);
    RoarLow += (NoiseA - RoarLow) * RoarTop;
    RoarBand += (RoarLow - RoarBand) * RoarBottom;
    const float Engine = ((FMath::Sin(PhaseA * UE_TWO_PI) + 0.6f * FMath::Sin(PhaseB * UE_TWO_PI)) * 0.10f + (RoarLow - RoarBand) * 1.1f) * Rough;

    Air += (Engine * Now.Level - Air) * AirPole;
    AirTwo += (Air - AirTwo) * AirPole;
    Write = (Write + 1) & (DelaySize - 1);
    Delay[Write] = AirTwo;

    // The far ear hears it later, quieter and duller.
    const float ToRight = FMath::Max(Now.Right, 0.f), ToLeft = FMath::Max(-Now.Right, 0.f);
    const float InLeft = ReadDelayed(ToRight * EarDelay * Rate), InRight = ReadDelayed(ToLeft * EarDelay * Rate);
    ShadowLeft += (InLeft - ShadowLeft) * ShadowPole;
    ShadowRight += (InRight - ShadowRight) * ShadowPole;
    Left += FMath::Lerp(InLeft, ShadowLeft, ToRight) * FMath::Sqrt(0.5f - 0.44f * Now.Right) * UE_SQRT_2;
    Right += FMath::Lerp(InRight, ShadowRight, ToLeft) * FMath::Sqrt(0.5f + 0.44f * Now.Right) * UE_SQRT_2;
}
