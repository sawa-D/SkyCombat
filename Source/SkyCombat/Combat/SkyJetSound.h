// The engine of another aircraft as heard from the cockpit: which side it is on, whether it is behind, how far and how fast it closes in.

#pragma once

#include "CoreMinimal.h"

/** What the ears need to know about the aircraft. */
struct FSkyJetCue
{
    /** 0-1. */
    float Level = 0.f;
    /** Direction as seen by the listener: -1 left to 1 right, and -1 behind to 1 ahead. */
    float Right = 0.f;
    float Ahead = 1.f;
    /** Above 1 while closing in. */
    float Pitch = 1.f;
    float Throttle = 0.f;
    /** Cloud in the way, 0-1. */
    float Muffle = 0.f;

    /** Offset and velocity are those of the aircraft relative to the listener, in the listener's own axes (cm, cm/s). */
    static FSkyJetCue Make(const FVector& Offset, const FVector& Velocity, float Throttle, float Muffle);
};

class FSkyJetSound
{
public:
    void Init(float SampleRate) { Rate = SampleRate; }
    /** Call once per block, before Next. */
    void Aim(const FSkyJetCue& Cue);
    /** Adds one sample to each ear. Noise is two random values, -1 to 1. */
    void Next(float NoiseA, float NoiseB, float& Left, float& Right);

private:
    static constexpr int32 DelaySize = 256;

    float ReadDelayed(float Samples) const;

    float Rate = 48000.f;
    FSkyJetCue Target, Now;
    float Glide = 0.f, RoarTop = 0.f, RoarBottom = 0.f, AirPole = 0.f, ShadowPole = 0.f;
    float PhaseA = 0.f, PhaseB = 0.f, RoarLow = 0.f, RoarBand = 0.f, Flutter = 0.f;
    float Air = 0.f, AirTwo = 0.f, ShadowLeft = 0.f, ShadowRight = 0.f;
    float Delay[DelaySize] = {};
    int32 Write = 0;
};
