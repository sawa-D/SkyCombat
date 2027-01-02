// One sortie from start to result: brings in the enemies stage by stage, keeps time and score, and decides who won.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SkySortieSettings.h"
#include "SkySortie.generated.h"

class ASkyBoss;
class ASkyEnemyPawn;
class ASkyFlightPawn;

enum class ESkySortieState : uint8
{
    Running,
    /** Decided; flying on for a moment before the results. */
    Ending,
    /** The world stands still behind the results. */
    Result,
};

/** How things stood when the sortie was decided. */
struct FSkySortieResult
{
    bool bWon = false;
    bool bCrashed = false;
    float Seconds = 0.f;
    int32 Kills = 0;
    int32 Breaks = 0;
    int32 WorkingMonitors = 0;
    int32 Bullets = 0;
    int32 Missiles = 0;

    /** S, A, B or C. */
    const TCHAR* GetRank(const USkySortieSettings& Settings) const;
};

UCLASS()
class SKYCOMBAT_API ASkySortie : public AActor
{
    GENERATED_BODY()

public:
    ASkySortie();

    virtual void Tick(float DeltaTime) override;

    /** From the beginning, with aircraft, ammunition, damage, enemies, smoke and time as at the first start. */
    UFUNCTION(BlueprintCallable, Category = "Sortie")
    void Restart();

    /** Goes on to the next stage without a fight, for testing. */
    UFUNCTION(BlueprintCallable, Category = "Sortie")
    void SkipStage();

    /** DEV ONLY, to be removed: from the beginning, but straight to the boss. */
    void RestartAtBoss();

    /** State in one line, for test scripts. */
    UFUNCTION(BlueprintCallable, Category = "Sortie")
    FString GetReport() const;

    ESkySortieState GetState() const { return State; }
    const FSkySortieResult& GetResult() const { return Result; }
    /** The stage going on, or null once it is over. */
    const FSkySortieStage* GetStage() const;
    /** Seconds since the stage began. */
    float GetStageTime() const { return StageTime; }
    /** Enemies still to be shot down in this stage. */
    int32 GetEnemiesLeft() const { return EnemiesLeft; }
    /** The boss while it is being fought, or null. */
    const ASkyBoss* GetBoss() const;
    /** Seconds since the last kill; large when there was none. */
    float GetSinceKill() const { return SinceKill; }

protected:
    virtual void BeginPlay() override;

private:
    void Begin();
    void EnterStage(int32 Index);
    void SendEnemies();
    void SendBoss();
    void OnEnemyDown();
    void Decide(bool bWon);
    void RemoveEnemies();
    ASkyFlightPawn* GetPlayer() const;

    TWeakObjectPtr<ASkyBoss> Boss;

    /** Copied at the start, so that editing them does not upset a sortie under way. */
    TArray<FSkySortieStage> Stages;
    ESkySortieState State = ESkySortieState::Running;
    FSkySortieResult Result;
    int32 StageIndex = 0;
    int32 EnemiesLeft = 0;
    /** Of those, how many are about. */
    int32 EnemiesFlying = 0;
    int32 Kills = 0;
    float StageTime = 0.f;
    float SinceKill = 1000.f;
    float Elapsed = 0.f;
    float SinceDecided = 0.f;
    /** Seconds until the next enemies appear; negative while some are about. */
    float NextEnemyIn = -1.f;
};
