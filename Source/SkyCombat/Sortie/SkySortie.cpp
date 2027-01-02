#include "SkySortie.h"

#include "../Combat/SkyBattlefield.h"
#include "../Combat/SkyBoss.h"
#include "../Combat/SkyBossSettings.h"
#include "../Combat/SkyCombatantComponent.h"
#include "../Combat/SkyEnemyPawn.h"
#include "../Flight/SkyFlightPawn.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"

namespace
{
    FAutoConsoleCommandWithWorld SkipCommand(TEXT("sky.SkipStage"), TEXT("Goes on to the next stage of the sortie."), FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
    {
        for (TActorIterator<ASkySortie> It(World); It; ++It)
        {
            It->SkipStage();
        }
    }));
}

const TCHAR* FSkySortieResult::GetRank(const USkySortieSettings& Settings) const
{
    return !bWon ? TEXT("C") : Breaks <= Settings.MostBreaksForS ? TEXT("S") : Breaks <= Settings.MostBreaksForA ? TEXT("A") : TEXT("B");
}

ASkySortie::ASkySortie()
{
    PrimaryActorTick.bCanEverTick = true;
}

void ASkySortie::BeginPlay()
{
    Super::BeginPlay();
    Begin();
}

ASkyFlightPawn* ASkySortie::GetPlayer() const
{
    return Cast<ASkyFlightPawn>(UGameplayStatics::GetPlayerPawn(this, 0));
}

const FSkySortieStage* ASkySortie::GetStage() const
{
    return State == ESkySortieState::Running && Stages.IsValidIndex(StageIndex) ? &Stages[StageIndex] : nullptr;
}

void ASkySortie::Begin()
{
    Stages = GetDefault<USkySortieSettings>()->Stages;
    State = ESkySortieState::Running;
    Result = FSkySortieResult();
    Kills = 0;
    Elapsed = SinceDecided = 0.f;
    SinceKill = 1000.f;
    if (Stages.IsEmpty())
    {
        UE_LOG(LogSkyCombat, Warning, TEXT("The sortie has no stages: see Project Settings > Game > Sky Sortie"));
    }
    EnterStage(0);
}

void ASkySortie::EnterStage(int32 Index)
{
    StageIndex = Index;
    StageTime = 0.f;
    EnemiesLeft = EnemiesFlying = 0;
    NextEnemyIn = -1.f;
    if (!Stages.IsValidIndex(Index))
    {
        Decide(true);
        return;
    }
    const FSkySortieStage& Stage = Stages[Index];
    UE_LOG(LogSkyCombat, Log, TEXT("Sortie stage %d of %d: %s"), Index + 1, Stages.Num(), *Stage.Message);
    if (Stage.Kind == ESkyStageKind::Fight)
    {
        EnemiesLeft = FMath::Max(Stage.Enemies, 1);
        NextEnemyIn = 0.f;
    }
    else if (Stage.Kind == ESkyStageKind::Boss)
    {
        SendBoss();
    }
}

const ASkyBoss* ASkySortie::GetBoss() const
{
    return Boss.IsValid() && !Boss->IsDying() ? Boss.Get() : nullptr;
}

void ASkySortie::SendBoss()
{
    EnemiesLeft = EnemiesFlying = 1;
    Boss = GetWorld()->SpawnActor<ASkyBoss>();
    if (Boss.IsValid())
    {
        Boss->OnDefeated.AddUObject(this, &ASkySortie::OnEnemyDown);
    }
}

void ASkySortie::SendEnemies()
{
    const FSkySortieStage& Stage = Stages[StageIndex];
    FSkyArrival Arrival;
    Arrival.Nearest = Stage.NearestStart;
    Arrival.Farthest = FMath::Max(Stage.NearestStart, Stage.FarthestStart);
    // Only the first of a stage show themselves; the others would pop up in plain view.
    Arrival.bInView = Stage.bInView && EnemiesLeft == FMath::Max(Stage.Enemies, 1);
    Arrival.AimAssist = Stage.Skill.AimAssist;
    Arrival.Skill.GunRange = Stage.Skill.GunRange * 100.f;
    Arrival.GunSpread = Stage.Skill.GunSpread;
    Arrival.LockTime = Stage.Skill.LockTime;
    Arrival.Skill.FireAngle = Stage.Skill.FireAngle;
    Arrival.Skill.BurstTime = Stage.Skill.BurstTime;
    Arrival.Skill.PauseTime = Stage.Skill.PauseTime;
    Arrival.Skill.MissileInterval = Stage.Skill.MissileInterval;
    Arrival.Skill.PeaceTime = Stage.PeaceTime;
    Arrival.Skill.CloudLove = Stage.Skill.CloudChance;
    Arrival.Skill.BrakeLove = Stage.Skill.BrakeChance;

    const ASkyEnemyPawn* Leader = nullptr;
    const int32 Count = FMath::Clamp(Stage.Together, 1, EnemiesLeft);
    for (int32 Index = 0; Index < Count; ++Index)
    {
        ASkyEnemyPawn* Enemy = GetWorld()->SpawnActor<ASkyEnemyPawn>();
        if (!Enemy)
        {
            continue;
        }
        if (Leader)
        {
            Enemy->ArriveBeside(*Leader, Index, Arrival);
        }
        else
        {
            Enemy->Arrive(Arrival);
            Leader = Enemy;
        }
        Enemy->GetCombatant()->OnDown.AddUObject(this, &ASkySortie::OnEnemyDown);
        ++EnemiesFlying;
    }
}

void ASkySortie::OnEnemyDown()
{
    const ASkyFlightPawn* Player = GetPlayer();
    // Too late once the player has gone down as well.
    if (State != ESkySortieState::Running || !Player || Player->GetCombatant()->IsDown())
    {
        return;
    }
    ++Kills;
    SinceKill = 0.f;
    --EnemiesFlying;
    if (--EnemiesLeft <= 0)
    {
        EnterStage(StageIndex + 1);
    }
    else if (EnemiesFlying <= 0)
    {
        NextEnemyIn = GetDefault<USkySortieSettings>()->NextEnemyDelay;
    }
}

void ASkySortie::Decide(bool bWon)
{
    State = ESkySortieState::Ending;
    SinceDecided = 0.f;
    EnemiesLeft = 0;
    NextEnemyIn = -1.f;
    Result = FSkySortieResult();
    Result.bWon = bWon;
    Result.Seconds = Elapsed;
    Result.Kills = Kills;
    if (ASkyFlightPawn* Player = GetPlayer())
    {
        USkyCombatantComponent* Combatant = Player->GetCombatant();
        // Missiles still on their way do not take the win away.
        Combatant->bInvulnerable = bWon;
        Result.bCrashed = Player->HasCrashed();
        // The hit that brings the aircraft down can count for more than there is left to break.
        Result.Breaks = FMath::Min(Player->GetCockpitDamage().GetBreaks(), FMath::RoundToInt(Combatant->MaxHealth));
        Result.WorkingMonitors = Player->GetCockpitDamage().GetWorkingMonitors();
        Result.Bullets = Combatant->GetBullets();
        Result.Missiles = Combatant->GetMissiles();
    }
    UE_LOG(LogSkyCombat, Log, TEXT("Sortie %s"), *GetReport());
}

void ASkySortie::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    StageTime += DeltaTime;
    SinceKill += DeltaTime;
    if (State == ESkySortieState::Ending)
    {
        SinceDecided += DeltaTime;
        const USkySortieSettings* Settings = GetDefault<USkySortieSettings>();
        const float WinDelay = Boss.IsValid() && Boss->IsDying() ? GetDefault<USkyBossSettings>()->WinDelay : Settings->WinDelay;
        if (SinceDecided >= (Result.bWon ? WinDelay : Settings->LossDelay))
        {
            State = ESkySortieState::Result;
            UGameplayStatics::SetGamePaused(this, true);
        }
        return;
    }
    const ASkyFlightPawn* Player = GetPlayer();
    if (State != ESkySortieState::Running || !Player)
    {
        return;
    }

    Elapsed += DeltaTime;
    if (Player->GetCombatant()->IsDown())
    {
        Decide(false);
        return;
    }
    if (const FSkySortieStage* Stage = GetStage(); Stage && Stage->Kind == ESkyStageKind::Wait && StageTime >= Stage->Seconds)
    {
        EnterStage(StageIndex + 1);
    }
    else if (NextEnemyIn >= 0.f && (NextEnemyIn -= DeltaTime) < 0.f)
    {
        SendEnemies();
    }
}

void ASkySortie::SkipStage()
{
    if (State == ESkySortieState::Running)
    {
        RemoveEnemies();
        EnterStage(StageIndex + 1);
    }
}

void ASkySortie::RemoveEnemies()
{
    for (TActorIterator<ASkyEnemyPawn> It(GetWorld()); It; ++It)
    {
        It->Destroy();
    }
    for (TActorIterator<ASkyBoss> It(GetWorld()); It; ++It)
    {
        It->Destroy();
    }
}

void ASkySortie::Restart()
{
    RemoveEnemies();
    if (ASkyFlightPawn* Player = GetPlayer())
    {
        Player->StartOver();
    }
    Begin();
    UGameplayStatics::SetGamePaused(this, false);
}

// DEV ONLY, to be removed.
void ASkySortie::RestartAtBoss()
{
    Restart();
    const int32 BossStage = Stages.IndexOfByPredicate([](const FSkySortieStage& Stage) { return Stage.Kind == ESkyStageKind::Boss; });
    if (BossStage != INDEX_NONE)
    {
        RemoveEnemies();
        EnterStage(BossStage);
    }
}

FString ASkySortie::GetReport() const
{
    int32 Flying = 0;
    for (TActorIterator<ASkyEnemyPawn> It(GetWorld()); It; ++It)
    {
        Flying += It->GetCombatant()->IsDown() ? 0 : 1;
    }
    Flying += GetBoss() ? 1 : 0;
    return FString::Printf(TEXT("state=%s stage=%d left=%d flying=%d kills=%d time=%.1f paused=%d | won=%d crashed=%d rank=%s seconds=%.1f shot=%d breaks=%d monitors=%d bullets=%d missiles=%d"),
        State == ESkySortieState::Running ? TEXT("running") : State == ESkySortieState::Ending ? TEXT("ending") : TEXT("result"),
        StageIndex, EnemiesLeft, Flying, Kills, Elapsed, UGameplayStatics::IsGamePaused(this), Result.bWon, Result.bCrashed, Result.GetRank(*GetDefault<USkySortieSettings>()),
        Result.Seconds, Result.Kills, Result.Breaks, Result.WorkingMonitors, Result.Bullets, Result.Missiles);
}
