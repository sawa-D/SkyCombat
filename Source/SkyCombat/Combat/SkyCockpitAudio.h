// All sound heard in the cockpit, generated in code: wind, engine, gun, lock tone, warnings and explosions.

#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include <atomic>
#include "SkyCockpitAudio.generated.h"

UCLASS()
class SKYCOMBAT_API USkyCockpitAudio : public USynthComponent
{
    GENERATED_BODY()

public:
    USkyCockpitAudio(const FObjectInitializer& ObjectInitializer);

    /** Overall loudness, 0-1. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound", meta = (ClampMin = "0", ClampMax = "1"))
    float Loudness = 0.8f;

    // Set every frame by the aircraft.
    std::atomic<float> Speed{ 0.f };
    std::atomic<float> Throttle{ 0.f };
    std::atomic<float> TurnLoad{ 0.f };
    /** Muffles the wind inside clouds. */
    std::atomic<float> Cloud{ 0.f };
    std::atomic<float> Lock{ 0.f };
    std::atomic<bool> bGun{ false };
    /** 0 none, 1 being locked on to, 2 missile on its way. */
    std::atomic<int32> Warning{ 0 };

    /** One-off sounds, at a loudness of 0-1. */
    void PlayBoom(float Strength) { Boom.store(FMath::Max(Boom.load(), Strength)); }
    void PlayHit() { Hit.store(1.f); }
    void PlayLaunch() { Launch.store(1.f); }
    /** Crackle of something electrical breaking. */
    void PlaySpark() { Spark.store(1.f); }

protected:
    virtual bool Init(int32& SampleRate) override;
    virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;

private:
    float Random();

    std::atomic<float> Boom{ 0.f };
    std::atomic<float> Hit{ 0.f };
    std::atomic<float> Launch{ 0.f };
    std::atomic<float> Spark{ 0.f };

    // Audio thread only.
    float Rate = 48000.f;
    uint32 Seed = 22222;
    double Time = 0.0;
    float SmoothSpeed = 0.f, SmoothThrottle = 0.f, SmoothLoad = 0.f, SmoothCloud = 0.f;
    float WindLow = 0.f, WindBand = 0.f, EngineLow = 0.f, BoomLow = 0.f, GunLow = 0.f, LaunchLow = 0.f;
    float EnginePhase = 0.f, TonePhase = 0.f, HitPhase = 0.f;
    float GunPhase = 0.f, GunLevel = 0.f, BoomLevel = 0.f, HitLevel = 0.f, LaunchLevel = 0.f, SparkLevel = 0.f, SparkBurst = 0.f, ToneLevel = 0.f;
};
