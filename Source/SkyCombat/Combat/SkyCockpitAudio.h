// All sound heard in the cockpit, generated in code: wind, engine, the enemies' engines, gun, lock tone, warnings and explosions.

#pragma once

#include "CoreMinimal.h"
#include "Components/SynthComponent.h"
#include "SkyJetSound.h"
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

    /** Loudness of the enemy's engine; 0 turns it off. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sound", meta = (ClampMin = "0", ClampMax = "2"))
    float EnemyEngineLoudness = 1.f;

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

    /** How many engines of enemies can be heard at once. */
    static constexpr int32 MaxEnemies = 4;
    /** Where an enemy's engine is heard from. Set every frame; the default cue is silence. An enemy should keep its index while it is about. */
    void SetEnemy(const FSkyJetCue& Cue, int32 Index = 0);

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
    friend class FSkyEnemyEngineSoundTest;

    float Random();

    struct FEnemy
    {
        std::atomic<float> Level{ 0.f }, Right{ 0.f }, Ahead{ 1.f }, Pitch{ 1.f }, Throttle{ 0.f }, Muffle{ 0.f };
    };
    FEnemy Enemies[MaxEnemies];

    std::atomic<float> Boom{ 0.f };
    std::atomic<float> Hit{ 0.f };
    std::atomic<float> Launch{ 0.f };
    std::atomic<float> Spark{ 0.f };

    // Audio thread only.
    float Rate = 48000.f;
    uint32 Seed = 22222;
    FSkyJetSound EnemyEngines[MaxEnemies];
    double Time = 0.0;
    float SmoothSpeed = 0.f, SmoothThrottle = 0.f, SmoothLoad = 0.f, SmoothCloud = 0.f;
    float WindLow = 0.f, WindBand = 0.f, EngineLow = 0.f, BoomLow = 0.f, GunLow = 0.f, LaunchLow = 0.f;
    float EnginePhase = 0.f, TonePhase = 0.f, HitPhase = 0.f;
    float GunPhase = 0.f, GunLevel = 0.f, BoomLevel = 0.f, HitLevel = 0.f, LaunchLevel = 0.f, SparkLevel = 0.f, SparkBurst = 0.f, ToneLevel = 0.f;
};
