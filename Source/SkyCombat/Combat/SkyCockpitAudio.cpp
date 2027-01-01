#include "SkyCockpitAudio.h"

namespace
{
    /** What the engine gives each speaker of a one-channel sound, which the loudness of everything here was set for. */
    constexpr float SpeakerLevel = 0.5f;
}

USkyCockpitAudio::USkyCockpitAudio(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    NumChannels = 2;
    bAllowSpatialization = false;
    bAutoActivate = true;
}

bool USkyCockpitAudio::Init(int32& SampleRate)
{
    NumChannels = 2;
    Rate = FMath::Max(SampleRate, 8000);
    for (FSkyJetSound& Engine : EnemyEngines)
    {
        Engine.Init(Rate);
    }
    return true;
}

void USkyCockpitAudio::SetEnemy(const FSkyJetCue& Cue, int32 Index)
{
    FEnemy& Enemy = Enemies[Index];
    Enemy.Level = Cue.Level * EnemyEngineLoudness;
    Enemy.Right = Cue.Right;
    Enemy.Ahead = Cue.Ahead;
    Enemy.Pitch = Cue.Pitch;
    Enemy.Throttle = Cue.Throttle;
    Enemy.Muffle = Cue.Muffle;
}

float USkyCockpitAudio::Random()
{
    Seed ^= Seed << 13;
    Seed ^= Seed >> 17;
    Seed ^= Seed << 5;
    return float(Seed) / 2147483648.f - 1.f;
}

int32 USkyCockpitAudio::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
    const float Step = 1.f / Rate;
    const float TargetSpeed = Speed.load(), TargetThrottle = Throttle.load(), TargetLoad = TurnLoad.load(), TargetCloud = Cloud.load();
    const float LockNow = Lock.load();
    const bool bGunNow = bGun.load();
    const int32 WarningNow = Warning.load();
    BoomLevel = FMath::Max(BoomLevel, Boom.exchange(0.f));
    HitLevel = FMath::Max(HitLevel, Hit.exchange(0.f));
    LaunchLevel = FMath::Max(LaunchLevel, Launch.exchange(0.f));

    SparkLevel = FMath::Max(SparkLevel, Spark.exchange(0.f));
    const float SparkDecay = FMath::Exp(-Step * 1.9f), BurstDecay = FMath::Exp(-Step * 260.f);

    const float Glide = 1.f - FMath::Exp(-Step * 5.f);
    const float BoomDecay = FMath::Exp(-Step * 2.6f), HitDecay = FMath::Exp(-Step * 9.f), LaunchDecay = FMath::Exp(-Step * 2.2f), GunDecay = FMath::Exp(-Step * 55.f);
    // One-pole low-pass amount for a cutoff frequency.
    auto Pole = [Step](float Hertz) { return 1.f - FMath::Exp(-UE_TWO_PI * Hertz * Step); };
    const float GunPole = Pole(1400.f), BoomPole = Pole(130.f), LaunchPole = Pole(900.f), EnginePole = Pole(180.f);
    const float WindTop = Pole(FMath::Lerp(500.f, 2600.f, SmoothSpeed) * (1.f - 0.5f * SmoothCloud) + 900.f * SmoothLoad);
    const float WindBottom = Pole(160.f);
    for (int32 Index = 0; Index < MaxEnemies; ++Index)
    {
        const FEnemy& Enemy = Enemies[Index];
        EnemyEngines[Index].Aim({ Enemy.Level.load(), Enemy.Right.load(), Enemy.Ahead.load(), Enemy.Pitch.load(), Enemy.Throttle.load(), Enemy.Muffle.load() });
    }

    for (int32 Index = 0; Index + 1 < NumSamples; Index += 2)
    {
        SmoothSpeed += (TargetSpeed - SmoothSpeed) * Glide;
        SmoothThrottle += (TargetThrottle - SmoothThrottle) * Glide;
        SmoothLoad += (TargetLoad - SmoothLoad) * Glide;
        SmoothCloud += (TargetCloud - SmoothCloud) * Glide;
        Time += Step;
        const float Noise = Random();

        // Wind: louder and brighter with speed, and in hard turns.
        WindLow += (Noise - WindLow) * WindTop;
        WindBand += (WindLow - WindBand) * WindBottom;
        float Out = (WindLow - WindBand) * (0.10f + 0.55f * SmoothSpeed * SmoothSpeed + 0.35f * SmoothLoad);

        // Engine: a low hum with some rumble.
        EnginePhase = FMath::Frac(EnginePhase + (62.f + 34.f * SmoothThrottle + 12.f * SmoothSpeed) * Step);
        EngineLow += (Random() - EngineLow) * EnginePole;
        const float Hum = FMath::Sin(EnginePhase * UE_TWO_PI) + 0.4f * FMath::Sin(EnginePhase * 2.f * UE_TWO_PI);
        Out += Hum * (0.035f + 0.035f * SmoothThrottle) + EngineLow * (0.35f + 0.65f * SmoothThrottle);

        // Gun: twenty thumps a second.
        if (bGunNow)
        {
            GunPhase += 20.f * Step;
            if (GunPhase >= 1.f)
            {
                GunPhase -= 1.f;
                GunLevel = 1.f;
            }
        }
        GunLow += (Random() - GunLow) * GunPole;
        Out += GunLow * GunLevel * 0.9f;
        GunLevel *= GunDecay;

        LaunchLow += (Random() - LaunchLow) * LaunchPole;
        Out += LaunchLow * LaunchLevel * 1.1f;
        LaunchLevel *= LaunchDecay;

        BoomLow += (Random() - BoomLow) * BoomPole;
        Out += BoomLow * BoomLevel * 4.f;
        BoomLevel *= BoomDecay;

        HitPhase = FMath::Frac(HitPhase + 170.f * Step);
        Out += (FMath::Sin(HitPhase * UE_TWO_PI) * 0.5f + Random() * 0.35f) * HitLevel * 0.8f;
        HitLevel *= HitDecay;

        // Short bursts of noise at random moments, over a mains buzz.
        if (SparkLevel > 0.001f)
        {
            if (FMath::Abs(Random()) > 1.f - 90.f * Step)
            {
                SparkBurst = 1.f;
            }
            Out += (Random() * SparkBurst * 0.5f + (FMath::Frac(Time * 100.0) < 0.5 ? 0.035f : -0.035f)) * SparkLevel;
            SparkBurst *= BurstDecay;
            SparkLevel *= SparkDecay;
        }

        // One tone at a time, the most urgent first.
        float Pitch = 0.f, Level = 0.f;
        if (WarningNow == 2)
        {
            Pitch = FMath::Frac(Time * 5.0) < 0.5 ? 1500.f : 1100.f;
            Level = 0.10f;
        }
        else if (WarningNow == 1)
        {
            Pitch = 760.f;
            Level = FMath::Frac(Time * 2.5) < 0.3 ? 0.06f : 0.f;
        }
        else if (LockNow >= 1.f)
        {
            Pitch = 1250.f;
            Level = 0.035f;
        }
        else if (LockNow > 0.05f)
        {
            Pitch = 950.f;
            Level = FMath::Frac(Time * 7.0) < 0.5 ? 0.035f : 0.f;
        }
        // Eased, so that beeps do not click.
        ToneLevel += (Level - ToneLevel) * FMath::Min(1.f, Step * 400.f);
        TonePhase = FMath::Frac(TonePhase + Pitch * Step);
        Out += FMath::Sin(TonePhase * UE_TWO_PI) * ToneLevel;

        // Only enemies have a direction; everything else is in the middle.
        float Left = Out, Right = Out;
        for (FSkyJetSound& Engine : EnemyEngines)
        {
            const float NoiseA = Random(), NoiseB = Random();
            Engine.Next(NoiseA, NoiseB, Left, Right);
        }
        OutAudio[Index] = FMath::Tanh(Left * 1.6f) * Loudness * SpeakerLevel;
        OutAudio[Index + 1] = FMath::Tanh(Right * 1.6f) * Loudness * SpeakerLevel;
    }
    return NumSamples;
}
