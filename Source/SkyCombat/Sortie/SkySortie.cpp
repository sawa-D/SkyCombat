#include "SkySortie.h"

#include "../Combat/SkyBattlefield.h"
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
    EnemiesLeft = 0;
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
}

void ASkySortie::SendEnemy()
{
    const FSkySortieStage& Stage = Stages[StageIndex];
    if (ASkyEnemyPawn* Enemy = GetWorld()->SpawnActor<ASkyEnemyPawn>())
    {
        // Only the first of a stage shows itself; the others would pop up in plain view.
        const bool bFirst = EnemiesLeft == FMath::Max(Stage.Enemies, 1);
        Enemy->Arrive({ Stage.NearestStart, FMath::Max(Stage.NearestStart, Stage.FarthestStart), Stage.PeaceTime, Stage.bInView && bFirst });
        Enemy->GetCombatant()->OnDown.AddUObject(this, &ASkySortie::OnEnemyDown);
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
    if (--EnemiesLeft > 0)
    {
        NextEnemyIn = GetDefault<USkySortieSettings>()->NextEnemyDelay;
    }
    else
    {
        EnterStage(StageIndex + 1);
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
        if (SinceDecided >= (Result.bWon ? Settings->WinDelay : Settings->LossDelay))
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
        SendEnemy();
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

FString ASkySortie::GetReport() const
{
    int32 Flying = 0;
    for (TActorIterator<ASkyEnemyPawn> It(GetWorld()); It; ++It)
    {
        Flying += It->GetCombatant()->IsDown() ? 0 : 1;
    }
    return FString::Printf(TEXT("state=%s stage=%d left=%d flying=%d kills=%d time=%.1f paused=%d | won=%d crashed=%d rank=%s seconds=%.1f shot=%d breaks=%d monitors=%d bullets=%d missiles=%d"),
        State == ESkySortieState::Running ? TEXT("running") : State == ESkySortieState::Ending ? TEXT("ending") : TEXT("result"),
        StageIndex, EnemiesLeft, Flying, Kills, Elapsed, UGameplayStatics::IsGamePaused(this), Result.bWon, Result.bCrashed, Result.GetRank(*GetDefault<USkySortieSettings>()),
        Result.Seconds, Result.Kills, Result.Breaks, Result.WorkingMonitors, Result.Bullets, Result.Missiles);
}
