#include "SkyFlightPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "../Combat/SkyBattlefield.h"
#include "../Combat/SkyBoss.h"
#include "../Combat/SkyCockpitAudio.h"
#include "../Combat/SkyCombatantComponent.h"
#include "../Combat/SkyEnemyPawn.h"
#include "../Sky/SkyCloudscape.h"
#include "HAL/IConsoleManager.h"
#include "SkyFlightMovementComponent.h"
#include "SceneView.h"

namespace
{
    /** Field of view (deg) at minimum speed. The cockpit placement is designed for this. */
    constexpr float BaseFieldOfView = 100.f;
    /** Vignette intensity in the hardest turn; the engine's default look is 0.4. */
    constexpr float FullVignetteIntensity = 1.f;
    /** How quickly the edges darken and clear again, per second. */
    constexpr float VignetteResponse = 2.5f;

    /** Fraction of top speed at which the rim of the view starts to stream past. */
    constexpr float FlowStartSpeed = 0.2f;
    /** How fast the streaks there move at top speed, in spacings per second. Slower than real air, which would only flicker. */
    constexpr float FlowRate = 3.f;
    /** The streak pattern repeats after this many spacings, to keep the number small. */
    constexpr float FlowWrap = 1024.f;

    /** How much the airflow at top speed pushes water back over the monitors, compared to gravity. Below 1, so that drops still show which way is down. */
    constexpr float WaterDrift = 0.4f;

    /** Vibration at ShakeStrength 1 in the worst case: noise steps per second, cm and deg. */
    constexpr float ShakeFrequency = 14.f;
    constexpr float ShakeDistance = 0.3f;
    constexpr float ShakeAngle = 0.12f;
    /** Extra vibration, in the same unit, right after a hit. */
    constexpr float HitShake = 7.f;
    /** The same for an explosion right next to the aircraft. */
    constexpr float NearBlastShake = 9.f;

    /** The sea is at height 0; the aircraft is destroyed when its middle gets this low (cm). */
    constexpr double CrashHeight = 400.0;

    TAutoConsoleVariable<bool> CVarAutopilot(TEXT("sky.Autopilot"), false, TEXT("Lets the computer fly and fight for the player."));
}

ASkyFlightPawn::ASkyFlightPawn()
    // Loaded when play starts: loading it here would lock the asset, and rebuilding it would crash the editor.
    : MonitorBase(FSoftObjectPath(TEXT("/Game/Cockpit/M_Monitors.M_Monitors")))
    , StickModel(FSoftObjectPath(TEXT("/Game/Models/SM_Stick.SM_Stick")))
    , StickBaseModel(FSoftObjectPath(TEXT("/Game/Models/SM_StickBase.SM_StickBase")))
    , ConsoleModel(FSoftObjectPath(TEXT("/Game/Models/SM_Console.SM_Console")))
{
    PrimaryActorTick.bCanEverTick = true;

    Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
    Collision->InitSphereRadius(300.f);
    Collision->SetCollisionProfileName(TEXT("Pawn"));
    SetRootComponent(Collision);

    // The aircraft's attitude drives the view, not the controller's rotation.
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(Collision);
    Camera->bUsePawnControlRotation = false;
    Camera->SetFieldOfView(BaseFieldOfView);
    // The cockpit keeps this field of view, so it stays small when speed widens the outside view.
    Camera->bEnableFirstPersonFieldOfView = true;
    Camera->FirstPersonFieldOfView = BaseFieldOfView;
    // Blended over the level's own vignette by weight, in UpdateSpeedFeel.
    Camera->PostProcessSettings.bOverride_VignetteIntensity = true;
    Camera->PostProcessSettings.VignetteIntensity = FullVignetteIntensity;
    Camera->PostProcessBlendWeight = 0.f;

    FlightMovement = CreateDefaultSubobject<USkyFlightMovementComponent>(TEXT("FlightMovement"));
    FlightMovement->SetUpdatedComponent(Collision);
    // Read input first, then move, so controls have no extra frame of delay.
    // Movement components tick before their owner by default, which would conflict.
    FlightMovement->bTickBeforeOwner = false;
    FlightMovement->PrimaryComponentTick.AddPrerequisite(this, PrimaryActorTick);

    Combatant = CreateDefaultSubobject<USkyCombatantComponent>(TEXT("Combatant"));
    // Every hit breaks one thing in the cockpit; the one after the fifth brings the aircraft down. A burst counts as one hit.
    Combatant->MaxHealth = 6.f;
    Combatant->bPlayerSide = true;
    Combatant->BulletDamage = 1.f;
    Combatant->MissileDamage = 2.f;
    Combatant->BulletHitCooldown = 1.2f;
    // Or a salvo would destroy it at once.
    Combatant->MissileHitCooldown = 1.f;

    Audio = CreateDefaultSubobject<USkyCockpitAudio>(TEXT("Audio"));
    Audio->SetupAttachment(Collision);

    CreateCockpit();

    Monitors = CreateDefaultSubobject<UPostProcessComponent>(TEXT("Monitors"));
    Monitors->SetupAttachment(Collision);
}

void ASkyFlightPawn::CreateCockpit()
{
    Cockpit = CreateDefaultSubobject<USceneComponent>(TEXT("Cockpit"));
    Cockpit->SetupAttachment(Collision);

    // Positions are relative to the resting eye point and match docs/skycombat-concept.png at 100 deg FOV, 16:9.
    Console = CreateCockpitPart(TEXT("Console"), FVector(50.f, 0.f, -41.f), false);
    for (const float Side : { -1.f, 1.f })
    {
        const FVector Foot(60.f, Side * 57.7f, -42.f);
        StickBases.Add(CreateCockpitPart(Side < 0.f ? TEXT("LeftStickBase") : TEXT("RightStickBase"), Foot, Side < 0.f));
        Sticks.Add(CreateCockpitPart(Side < 0.f ? TEXT("LeftStick") : TEXT("RightStick"), Foot, Side < 0.f));
    }
}

UStaticMeshComponent* ASkyFlightPawn::CreateCockpitPart(const TCHAR* Name, const FVector& Location, bool bMirrored)
{
    UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
    Part->SetupAttachment(Cockpit);
    Part->SetRelativeLocation(Location);
    Part->SetRelativeScale3D(FVector(1.f, bMirrored ? -1.f : 1.f, 1.f));
    Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Part->SetCastShadow(false);
    Part->FirstPersonPrimitiveType = EFirstPersonPrimitiveType::FirstPerson;
    return Part;
}

void ASkyFlightPawn::UpdateSticks(float DeltaTime)
{
    const FVector2D Wanted(FlightMovement->GetPitchInput(), FlightMovement->GetSideInput());
    StickPosition = FMath::Vector2DInterpTo(StickPosition, Wanted, DeltaTime, 12.f);
    // Both lean inward at rest. Pulling back climbs; the throttle goes forward for more, and back to brake.
    constexpr float Lean = 13.f;
    Sticks[0]->SetRelativeRotation(FRotator(8.f - 24.f * FlightMovement->GetThrottle() + 10.f * FlightMovement->GetBrake(), 0.f, Lean));
    Sticks[1]->SetRelativeRotation(FRotator(StickPosition.X * 13.f, 0.f, -Lean + StickPosition.Y * 13.f));
}

void ASkyFlightPawn::BeginPlay()
{
    Super::BeginPlay();

    for (TActorIterator<ASkyCloudscape> It(GetWorld()); It; ++It)
    {
        Cloudscape = *It;
        break;
    }

    Battlefield = ASkyBattlefield::Get(GetWorld());
    StartTransform = GetActorTransform();
    FlightMovement->ForwardSpeed = FlightMovement->Tuning.StartSpeed;
    Combatant->OnHit.AddUObject(this, &ASkyFlightPawn::OnHit);
    Heard.SetNum(USkyCockpitAudio::MaxEnemies);
    Autopilot.Skill.PeaceTime = 3.f;
    Autopilot.Skill.MissileInterval = 5.f;

    if (UMaterialInterface* Base = MonitorBase.LoadSynchronous())
    {
        MonitorMaterial = UMaterialInstanceDynamic::Create(Base, this);
        Monitors->Settings.AddBlendable(MonitorMaterial, 1.f);
    }

    Console->SetStaticMesh(ConsoleModel.LoadSynchronous());
    for (UStaticMeshComponent* Stick : Sticks)
    {
        Stick->SetStaticMesh(StickModel.LoadSynchronous());
    }
    for (UStaticMeshComponent* Base : StickBases)
    {
        Base->SetStaticMesh(StickBaseModel.LoadSynchronous());
    }
}

UPawnMovementComponent* ASkyFlightPawn::GetMovementComponent() const
{
    return FlightMovement;
}

void ASkyFlightPawn::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    FlightMovement->SetPitchInput(GetInputValue(PitchAction));
    FlightMovement->SetRollInput(GetInputValue(RollAction));
    FlightMovement->SetYawInput(GetInputValue(YawAction));
    FlightMovement->SetTurnInput(GetInputValue(TurnAction));
    FlightMovement->SetThrottleInput(GetInputValue(ThrottleAction));
    FlightMovement->SetBrakeInput(GetInputValue(BrakeAction));

    CloudDensity = Cloudscape ? Cloudscape->GetCloudDensity(GetActorLocation()) : 0.f;
    FlightMovement->UpdateIcing(CloudDensity, DeltaTime);
    UpdateWater(DeltaTime);
    UpdateCombat(DeltaTime);
    UpdateLook(DeltaTime);
    UpdateHeadMotion(DeltaTime);
    UpdateSpeedFeel(DeltaTime);
    ApplyCamera();
    UpdateSticks(DeltaTime);
    UpdateMonitors();
    UpdateAudio();
}

void ASkyFlightPawn::UpdateWater(float DeltaTime)
{
    // By depth, not density: density is already full just inside the surface, so brushing a cloud would count as much as crossing it.
    const FSkyFlightTuning& Tuning = FlightMovement->Tuning;
    const float Depth = Cloudscape ? Cloudscape->GetCloudDepth(GetActorLocation()) : 0.f;
    const float Range = FMath::Max(Tuning.WaterFullDepth - Tuning.WaterStartDepth, 1.f);
    const float Wanted = FMath::Clamp((Depth - Tuning.WaterStartDepth) / Range, 0.f, 1.f);
    const float Seconds = Wanted > Wetness ? Tuning.WetTime : Tuning.DryTime;
    Wetness = FMath::FInterpConstantTo(Wetness, Wanted, DeltaTime, 1.f / FMath::Max(Seconds, 0.1f));
}

float ASkyFlightPawn::GetIce() const
{
    return FlightMovement->Icing;
}

void ASkyFlightPawn::OnHit(const FVector& From, float Amount)
{
    HitDirection = GetActorTransform().InverseTransformVectorNoScale(From);
    CockpitDamage.Strike(HitDirection, FMath::RoundToInt(Amount));
    Audio->PlaySpark();
}

void ASkyFlightPawn::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp, bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit)
{
    Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);
    // Dealt with in the next Tick, because this arrives in the middle of moving.
    bTouched = true;
}

void ASkyFlightPawn::HitSea()
{
    bStopped = true;
    // Already shot down: the message stays, only the fall ends here.
    bCrashed = !Combatant->IsDown();
    Combatant->Crash();
    FlightMovement->Halt();
    HitFlash = 1.f;
    Audio->PlayHit();
    if (Battlefield)
    {
        // Ahead of the eye, to be seen rather than sat in.
        Battlefield->Explode(GetActorLocation() + GetActorForwardVector().GetSafeNormal2D() * 3000.0, FVector::ZeroVector, 2000.f);
    }
}

void ASkyFlightPawn::TestHit(float Bearing, float Elevation)
{
    Combatant->TakeBullet(GetActorTransform().TransformVectorNoScale(FRotator(Elevation, Bearing, 0.f).Vector()));
}

bool ASkyFlightPawn::IsBehindDarkMonitor(const FVector& Location) const
{
    return CockpitDamage.IsDark(GetActorTransform().InverseTransformVectorNoScale(Location - Camera->GetComponentLocation()));
}

bool ASkyFlightPawn::Sees(const USkyCombatantComponent& Enemy) const
{
    // Cloud works both ways, so for the others their own view of the player tells.
    return &Enemy == Combatant->GetTarget() ? Combatant->SeesTarget() : Enemy.SeesTarget();
}

bool ASkyFlightPawn::KnowsLocation(const USkyCombatantComponent& Enemy) const
{
    if (Enemy.IsDown())
    {
        return false;
    }
    return (CockpitDamage.IsWorking(ESkyInstrument::Radar) && !Enemy.IsHidden())
        || (Sees(Enemy) && !IsBehindDarkMonitor(Enemy.GetLocation()));
}

bool ASkyFlightPawn::IsBeingLocked() const
{
    if (Battlefield && !Combatant->IsDown())
    {
        for (const USkyCombatantComponent* Enemy : Battlefield->GetFoes(*Combatant))
        {
            if (!Enemy->IsDown() && (Enemy->GetLock() > 0.4f || Enemy->bAboutToFire))
            {
                return true;
            }
        }
    }
    return false;
}

double ASkyFlightPawn::GetTargetCost(const USkyCombatantComponent& Enemy) const
{
    const FVector To = (Enemy.GetLocation() - Combatant->GetLocation()).GetSafeNormal();
    return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(To | Combatant->GetNose(), -1.0, 1.0))) + ((Enemy.IsPart() ? Sees(Enemy) : KnowsLocation(Enemy)) ? 0.0 : 90.0);
}

void ASkyFlightPawn::UpdateTarget(float DeltaTime)
{
    if (!Battlefield)
    {
        return;
    }
    KeepTargetTime -= DeltaTime;
    USkyCombatantComponent* Current = Combatant->GetTarget();
    USkyCombatantComponent* Best = nullptr;
    double BestCost = 0.0;
    for (USkyCombatantComponent* Enemy : Battlefield->GetFoes(*Combatant))
    {
        // The computer goes for what wins; a player decides by pointing the nose.
        const double Cost = GetTargetCost(*Enemy) + (!Enemy->bVital && CVarAutopilot.GetValueOnGameThread() ? 60.0 : 0.0);
        if (!Enemy->IsDown() && (!Best || Cost < BestCost))
        {
            Best = Enemy;
            BestCost = Cost;
        }
    }
    if (!Current || Current->IsDown())
    {
        if (Best)
        {
            Combatant->SetTarget(Best);
        }
        KeepTargetTime = BetterTargetTime = 0.f;
        return;
    }
    // Clearly better, and for a moment, or it would flicker between two that fly side by side.
    // Parts of a boss are close together and nearly always being locked on, so there the nose decides more freely.
    const bool bPart = Current->IsPart();
    const bool bBusy = KeepTargetTime > 0.f || bTracking || (Combatant->GetLock() > 0.f && !bPart);
    const bool bBetter = !bBusy && Best && Best != Current && BestCost + (bPart ? 4.0 : 15.0) < GetTargetCost(*Current);
    BetterTargetTime = bBetter ? BetterTargetTime + DeltaTime : 0.f;
    if (BetterTargetTime > 0.4f)
    {
        Combatant->SetTarget(Best);
        BetterTargetTime = 0.f;
    }
}

void ASkyFlightPawn::SwitchPart(const TArrayView<USkyCombatantComponent*>& Enemies)
{
    const USkyCombatantComponent* Current = Combatant->GetTarget();
    const double From = Current ? GetTargetCost(*Current) : -1.0;
    USkyCombatantComponent* Nearest = nullptr;
    USkyCombatantComponent* Next = nullptr;
    double NearestCost = 0.0, NextCost = 0.0;
    for (USkyCombatantComponent* Enemy : Enemies)
    {
        const double Cost = GetTargetCost(*Enemy);
        if (Enemy == Current || !Sees(*Enemy))
        {
            continue;
        }
        if (!Nearest || Cost < NearestCost)
        {
            Nearest = Enemy;
            NearestCost = Cost;
        }
        if (Cost > From && (!Next || Cost < NextCost))
        {
            Next = Enemy;
            NextCost = Cost;
        }
    }
    if (USkyCombatantComponent* Chosen = Next ? Next : Nearest)
    {
        Combatant->SetTarget(Chosen);
        KeepTargetTime = 8.f;
        BetterTargetTime = 0.f;
    }
}

void ASkyFlightPawn::SwitchTarget()
{
    if (!Battlefield)
    {
        return;
    }
    ASkyBattlefield::FCombatants Enemies = Battlefield->GetFoes(*Combatant);
    Enemies.RemoveAll([](const USkyCombatantComponent* Enemy) { return Enemy->IsDown(); });
    if (!Enemies.IsEmpty() && Enemies[0]->IsPart())
    {
        SwitchPart(Enemies);
    }
    else if (Enemies.Num() > 1)
    {
        Combatant->SetTarget(Enemies[(Enemies.Find(Combatant->GetTarget()) + 1) % Enemies.Num()]);
        // Long enough to turn all the way round to it.
        KeepTargetTime = 8.f;
        BetterTargetTime = 0.f;
    }
}

void ASkyFlightPawn::UpdateCombat(float DeltaTime)
{
    CockpitDamage.Tick(DeltaTime);
    HitFlash = FMath::Max(0.f, HitFlash - DeltaTime * 1.6f);
    if (Combatant->HitsTaken != HitsSeen)
    {
        HitsSeen = Combatant->HitsTaken;
        HitFlash = 1.f;
        Audio->PlayHit();
    }

    // Overtaken by the boss, the aircraft itself touches nothing.
    bTouched |= Battlefield && Battlefield->Boss.IsValid() && Battlefield->Boss->Contains(GetActorLocation());
    if (!bStopped && (bTouched || GetActorLocation().Z < CrashHeight))
    {
        HitSea();
    }
    bTouched = false;

    if (Combatant->IsDown())
    {
        // Out of control until starting over.
        Combatant->bTrigger = false;
        FlightMovement->SetThrottleInput(0.2f);
        FlightMovement->SetBrakeInput(0.f);
        FlightMovement->SetTurnInput(0.f);
        FlightMovement->SetPitchInput(-0.25f);
        FlightMovement->SetRollInput(0.35f);
        return;
    }

    const bool bSwitch = GetInputValue(SwitchAction) > 0.5f;
    if (bSwitch && !bSwitchHeld)
    {
        SwitchTarget();
    }
    bSwitchHeld = bSwitch;
    UpdateTarget(DeltaTime);

    const bool bMissile = GetInputValue(MissileAction) > 0.5f;
    const bool bBomb = GetInputValue(BombAction) > 0.5f;
    if (CVarAutopilot.GetValueOnGameThread() && Battlefield)
    {
        Autopilot.Fly(DeltaTime, *FlightMovement, *Combatant, *Battlefield);
    }
    else
    {
        Combatant->bTrigger = GetInputValue(FireAction) > 0.5f;
        if (bMissile && !bMissileHeld)
        {
            Combatant->FireMissile();
        }
        if (bBomb && !bBombHeld)
        {
            Combatant->FireBomb();
        }
    }
    bMissileHeld = bMissile;
    bBombHeld = bBomb;
}

double ASkyFlightPawn::GetTanHalfFov(const APlayerController* Player)
{
    const ULocalPlayer* LocalPlayer = Player ? Player->GetLocalPlayer() : nullptr;
    FSceneViewProjectionData Projection;
    if (LocalPlayer && LocalPlayer->ViewportClient && LocalPlayer->GetProjectionData(LocalPlayer->ViewportClient->Viewport, Projection)
        && Projection.ProjectionMatrix.M[0][0] > 0.0)
    {
        return 1.0 / Projection.ProjectionMatrix.M[0][0];
    }
    return FMath::Tan(FMath::DegreesToRadians(BaseFieldOfView * 0.5));
}

FString ASkyFlightPawn::GetCombatReport() const
{
    const USkyCombatantComponent* Enemy = Combatant->GetTarget();
    const ASkyEnemyPawn* EnemyPawn = Enemy ? Cast<ASkyEnemyPawn>(Enemy->GetOwner()) : nullptr;
    if (!EnemyPawn)
    {
        return (Enemy && Enemy->IsPart() ? FString::Printf(TEXT("target=%s seen=%d lock=%.1f | "), *Enemy->GetName(), Combatant->SeesTarget(), Combatant->GetLock()) : FString())
            + FString::Printf(TEXT("no enemy | hp=%.0f%% ice=%.2f wet=%.2f v=%.0f bullets=%d missiles=%d bombs=%d | %s"), Combatant->GetHealthFraction() * 100.f, GetIce(), Wetness,
            Combatant->GetVelocity().Size() / 100.0, Combatant->GetBullets(), Combatant->GetMissiles(), Combatant->GetBombs(), *CockpitDamage.GetReport());
    }
    auto Side = [](const USkyCombatantComponent& One, const FSkyPilot& Pilot, float Ice)
    {
        const FVector To = One.GetTarget() ? One.GetTarget()->GetLocation() - One.GetLocation() : FVector::ForwardVector;
        const double Off = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(To.GetSafeNormal() | One.GetNose(), -1.0, 1.0)));
        return FString::Printf(TEXT("hp=%.0f%% state=%d sees=%d hidden=%d lock=%.1f off=%.0f ice=%.1f v=%.0f"), One.GetHealthFraction() * 100.f, int32(Pilot.GetState()),
            One.SeesTarget(), One.IsHidden(), One.GetLock(), Off, Ice, One.GetVelocity().Size() / 100.0);
    };
    const USkyFlightMovementComponent* EnemyMovement = Cast<USkyFlightMovementComponent>(EnemyPawn->GetMovementComponent());
    const FSkyJetCue Cue = Hear(*Enemy);
    return FString::Printf(TEXT("target=%s | ME %s | FOE %s | %s | hear=%.2f right=%.2f ahead=%.2f pitch=%.2f | bombs=%d"), *EnemyPawn->GetName(), *Side(*Combatant, Autopilot, GetIce()), *Side(*Enemy, EnemyPawn->GetPilot(), EnemyMovement->Icing), *CockpitDamage.GetReport(),
        Cue.Level, Cue.Right, Cue.Ahead, Cue.Pitch, Combatant->GetBombs());
}

bool ASkyFlightPawn::DropBomb()
{
    return Combatant->FireBomb();
}

int32 ASkyFlightPawn::GetMissilesLeft() const
{
    return Combatant->GetMissiles();
}

int32 ASkyFlightPawn::GetBulletsLeft() const
{
    return Combatant->GetBullets();
}

bool ASkyFlightPawn::IsInCloud() const
{
    return Combatant->IsHidden();
}

bool ASkyFlightPawn::IsShotDown() const
{
    return Combatant->IsDown();
}

void ASkyFlightPawn::StartOver()
{
    HitFlash = 0.f;
    BlastShake = 0.f;
    if (Battlefield)
    {
        Battlefield->Clear();
    }
    SetActorTransform(StartTransform, false, nullptr, ETeleportType::ResetPhysics);
    FlightMovement->Restart(FlightMovement->Tuning.StartSpeed);
    bTouched = bStopped = bCrashed = false;
    FlightMovement->Icing = 0.f;
    Wetness = 0.f;
    Combatant->Restore();
    CockpitDamage.Reset();
    Autopilot.Reset();
    LookRotation = ShakeRotation = FRotator::ZeroRotator;
    HeadOffset = ShakeOffset = FVector::ZeroVector;
    HeadLeadYaw = TurnVignette = 0.f;
    bRecentering = bTracking = false;
    KeepTargetTime = BetterTargetTime = 0.f;
    StickPosition = FVector2D::ZeroVector;
    // So that the first picture after the results is right already.
    ApplyCamera();
    UpdateMonitors();
}

FSkyJetCue ASkyFlightPawn::Hear(const USkyCombatantComponent& Enemy) const
{
    const APawn* EnemyPawn = Cast<APawn>(Enemy.GetOwner());
    // Hidden once it has blown up. The engines of a boss fall silent one by one.
    if (Enemy.GetOwner()->IsHidden() || (Enemy.IsPart() && Enemy.IsDown()))
    {
        return FSkyJetCue();
    }
    const USkyFlightMovementComponent* Movement = EnemyPawn ? Cast<USkyFlightMovementComponent>(EnemyPawn->GetMovementComponent()) : nullptr;
    const FTransform Head = Camera->GetComponentTransform();
    FSkyJetCue Cue = FSkyJetCue::Make(Head.InverseTransformVectorNoScale(Enemy.GetLocation() - Head.GetLocation()),
        Head.InverseTransformVectorNoScale(Enemy.GetVelocity() - Combatant->GetVelocity()),
        Movement ? Movement->GetThrottle() : 0.5f,
        FMath::Max(Enemy.GetCloudDensity(), Sees(Enemy) ? 0.f : 0.6f));
    if (Enemy.IsPart())
    {
        // Large engines, several at a time.
        Cue.Level *= 0.5f;
        Cue.Pitch *= 0.65f;
    }
    return Cue;
}

void ASkyFlightPawn::UpdateAudio()
{
    Audio->Speed = FlightMovement->GetSpeedFraction();
    Audio->Throttle = FlightMovement->GetThrottle();
    Audio->TurnLoad = FlightMovement->GetTurnLoad();
    Audio->Cloud = CloudDensity;
    Audio->Lock = Combatant->GetLock();
    Audio->bGun = Combatant->IsFiring();
    if (Battlefield)
    {
        for (USkyCombatantComponent* Enemy : Battlefield->GetFoes(*Combatant))
        {
            const int32 Free = Heard.IndexOfByPredicate([](const TWeakObjectPtr<USkyCombatantComponent>& One) { return !One.IsValid(); });
            if (Enemy->bVital && !Heard.Contains(Enemy) && Free != INDEX_NONE)
            {
                Heard[Free] = Enemy;
            }
        }
    }
    for (int32 Index = 0; Index < USkyCockpitAudio::MaxEnemies; ++Index)
    {
        Audio->SetEnemy(Heard[Index].IsValid() ? Hear(*Heard[Index]) : FSkyJetCue(), Index);
    }
    if (Combatant->MissilesFired != MissilesSeen)
    {
        MissilesSeen = Combatant->MissilesFired;
        Audio->PlayLaunch();
    }
    if (Combatant->BombsFired != BombsSeen)
    {
        BombsSeen = Combatant->BombsFired;
        Audio->PlayLaunch();
    }
    if (Battlefield)
    {
        Audio->Warning = !CockpitDamage.IsWorking(ESkyInstrument::Warning) ? 0 : Battlefield->FindThreat(Combatant) ? 2 : IsBeingLocked() ? 1 : 0;
        if (Battlefield->Explosions != ExplosionsSeen)
        {
            ExplosionsSeen = Battlefield->Explosions;
            const double Distance = FVector::Dist(Battlefield->LastExplosion, GetActorLocation());
            Audio->PlayBoom(FMath::Clamp(1.2f - Distance / 250000.0, 0.1, 1.0) * Battlefield->ExplosionLoudness);
            BlastShake = FMath::Max<float>(BlastShake, 1.0 - Distance / Battlefield->ExplosionReach);
        }
    }
}

void ASkyFlightPawn::UpdateMonitors()
{
    if (!MonitorMaterial)
    {
        return;
    }
    const FQuat View = Camera->GetRelativeRotation().Quaternion();
    MonitorMaterial->SetVectorParameterValue(TEXT("Forward"), FLinearColor(FVector(View.GetForwardVector())));
    MonitorMaterial->SetVectorParameterValue(TEXT("Right"), FLinearColor(FVector(View.GetRightVector())));
    MonitorMaterial->SetVectorParameterValue(TEXT("Up"), FLinearColor(FVector(View.GetUpVector())));
    MonitorMaterial->SetScalarParameterValue(TEXT("TanHalfFov"), GetTanHalfFov(Cast<APlayerController>(Controller)));
    MonitorMaterial->SetScalarParameterValue(TEXT("Ice"), FlightMovement->Icing);
    MonitorMaterial->SetScalarParameterValue(TEXT("Flow"), FMath::SmoothStep(FlowStartSpeed, 1.f, FlightMovement->GetSpeedFraction()) * FlightMovement->Tuning.EdgeFlowStrength);
    MonitorMaterial->SetScalarParameterValue(TEXT("Travel"), FlowTravel);
    const FVector Heading = GetActorTransform().InverseTransformVectorNoScale(FlightMovement->Velocity).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
    MonitorMaterial->SetVectorParameterValue(TEXT("Heading"), FLinearColor(Heading));
    const FVector Down = GetActorTransform().InverseTransformVectorNoScale(FVector::DownVector);
    MonitorMaterial->SetScalarParameterValue(TEXT("Wet"), Wetness * FlightMovement->Tuning.WaterStrength);
    MonitorMaterial->SetVectorParameterValue(TEXT("Pull"), FLinearColor(Down - Heading * WaterDrift * FlightMovement->GetSpeedFraction()));
    MonitorMaterial->SetVectorParameterValue(TEXT("HitDirection"), FLinearColor(HitDirection));
    MonitorMaterial->SetScalarParameterValue(TEXT("HitPulse"), HitFlash);
    static const FName PanelNames[FSkyCockpitDamage::MaxMonitors] = { TEXT("Panel0"), TEXT("Panel1"), TEXT("Panel2"), TEXT("Panel3"), TEXT("Panel4"), TEXT("Panel5"), TEXT("Panel6"), TEXT("Panel7") };
    const TArray<FSkyMonitor>& Damaged = CockpitDamage.GetMonitors();
    for (int32 Index = 0; Index < FSkyCockpitDamage::MaxMonitors; ++Index)
    {
        // Column, row, state.
        const FLinearColor Value = Damaged.IsValidIndex(Index) ? FLinearColor(Damaged[Index].Column, Damaged[Index].Row, CockpitDamage.GetMonitorState(Damaged[Index])) : FLinearColor(99.f, 99.f, 0.f);
        MonitorMaterial->SetVectorParameterValue(PanelNames[Index], Value);
    }
}

void ASkyFlightPawn::UpdateLook(float DeltaTime)
{
    // Mouse values are already a per-frame distance.
    const float YawDelta = GetInputValue(MouseLookYawAction) * MouseLookSensitivity;
    const float PitchDelta = GetInputValue(MouseLookPitchAction) * MouseLookSensitivity;

    const USkyCombatantComponent* Enemy = Combatant->GetTarget();
    if (GetInputValue(TrackAction) > 0.5f && Enemy && KnowsLocation(*Enemy))
    {
        bTracking = true;
        const FRotator Wanted = GetActorTransform().InverseTransformVectorNoScale(Enemy->GetLocation() - Camera->GetComponentLocation()).Rotation();
        LookRotation.Yaw = FMath::FInterpTo(LookRotation.Yaw, FMath::Clamp(Wanted.Yaw, -MaxLookYaw, MaxLookYaw), DeltaTime, RecenterSpeed);
        LookRotation.Pitch = FMath::FInterpTo(LookRotation.Pitch, FMath::Clamp(Wanted.Pitch, -89.0, 89.0), DeltaTime, RecenterSpeed);
        return;
    }
    if (bTracking)
    {
        bTracking = false;
        bRecentering = true;
    }

    if (GetInputValue(RecenterAction) > 0.f)
    {
        bRecentering = true;
    }
    else if (YawDelta != 0.f || PitchDelta != 0.f)
    {
        bRecentering = false;
    }

    if (bRecentering)
    {
        LookRotation.Yaw = FMath::FInterpTo(LookRotation.Yaw, 0.f, DeltaTime, RecenterSpeed);
        LookRotation.Pitch = FMath::FInterpTo(LookRotation.Pitch, 0.f, DeltaTime, RecenterSpeed);
        bRecentering = !LookRotation.IsNearlyZero(0.01f);
    }
    else
    {
        LookRotation.Yaw = FMath::Clamp(LookRotation.Yaw + YawDelta, -MaxLookYaw, MaxLookYaw);
        LookRotation.Pitch = FMath::Clamp(LookRotation.Pitch + PitchDelta, -89.f, 89.f);
    }
}

void ASkyFlightPawn::UpdateHeadMotion(float DeltaTime)
{
    const FSkyFlightTuning& Tuning = FlightMovement->Tuning;
    const FRotator& Rate = FlightMovement->CurrentAngularVelocity;

    // Each signal as a fraction of its maximum, -1..1.
    auto Fraction = [](float Value, float Max)
    {
        return Max > 0.f ? FMath::Clamp(Value / Max, -1.f, 1.f) : 0.f;
    };
    const float Turn = FlightMovement->GetTurnFraction();
    const float Pull = Fraction(Rate.Pitch, Tuning.MaxPitchRate);
    const float Accel = Fraction(FlightMovement->ForwardAcceleration, Tuning.EnginePower);

    // Look into the turn, sink when pulling up, get pushed back when accelerating.
    const FVector TargetOffset(-Accel * Tuning.AccelPushback, 0.f, -Pull * Tuning.GSinkOffset);
    HeadOffset = FMath::VInterpTo(HeadOffset, TargetOffset, DeltaTime, Tuning.HeadMotionResponsiveness);
    HeadLeadYaw = FMath::FInterpTo(HeadLeadYaw, Turn * Tuning.TurnLeadAngle, DeltaTime, Tuning.HeadMotionResponsiveness);
}

void ASkyFlightPawn::UpdateSpeedFeel(float DeltaTime)
{
    const FSkyFlightTuning& Tuning = FlightMovement->Tuning;
    const float Speed = FlightMovement->GetSpeedFraction();
    const float Load = FlightMovement->GetTurnLoad();

    Camera->SetFieldOfView(BaseFieldOfView + Speed * Tuning.SpeedFovIncrease);

    FlowTravel = FMath::Fmod(FlowTravel + DeltaTime * FlowRate * Speed, FlowWrap);

    // Squared so that it is calm at cruise and only builds up near the limits.
    const float Shake = FMath::Min(0.4f * Speed * Speed + 0.6f * Load * Load + Tuning.CloudShake * CloudDensity + (Combatant->IsFiring() ? 0.25f : 0.f), 1.f) * Tuning.ShakeStrength
        + (HitShake * HitFlash * HitFlash + NearBlastShake * BlastShake) * Tuning.ShakeStrength;
    BlastShake *= FMath::Exp(-3.f * DeltaTime);
    ShakeTime += DeltaTime * ShakeFrequency;
    auto Noise = [this](float Channel)
    {
        // Far apart on the noise line, so the axes move independently.
        return FMath::PerlinNoise1D(ShakeTime + Channel * 37.3f);
    };
    // The offset moves the cockpit in view; the rotation moves the outside world.
    ShakeOffset = FVector(0.f, Noise(0.f), Noise(1.f)) * ShakeDistance * Shake;
    ShakeRotation = FRotator(Noise(2.f), Noise(3.f), Noise(4.f)) * ShakeAngle * Shake;

    const float VignetteTarget = FMath::SmoothStep(Tuning.TurnVignetteThreshold, 1.f, Load);
    TurnVignette = FMath::FInterpTo(TurnVignette, VignetteTarget, DeltaTime, VignetteResponse);
    Camera->PostProcessBlendWeight = TurnVignette * Tuning.TurnVignetteStrength;
}

void ASkyFlightPawn::ApplyCamera()
{
    const float Strength = FlightMovement->Tuning.HeadMotionStrength;
    const FRotator Rotation(LookRotation.Pitch, LookRotation.Yaw + HeadLeadYaw * Strength, 0.f);
    // Vibration is applied in view space, so it feels the same wherever the player looks.
    Camera->SetRelativeLocationAndRotation(HeadOffset * Strength + ShakeOffset, Rotation.Quaternion() * ShakeRotation.Quaternion());
}

float ASkyFlightPawn::GetInputValue(const UInputAction* Action) const
{
    const UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
    return Input && Action ? Input->GetBoundActionValue(Action).Get<float>() : 0.f;
}

void ASkyFlightPawn::EnsureInputCreated()
{
    if (FlightMapping)
    {
        return;
    }

    FlightMapping = NewObject<UInputMappingContext>(this, TEXT("FlightMapping"));

    auto MakeAction = [this](const TCHAR* Name)
    {
        UInputAction* Action = NewObject<UInputAction>(this, Name);
        Action->ValueType = EInputActionValueType::Axis1D;
        return Action;
    };
    auto Map = [this](const UInputAction* Action, FKey Key, bool bNegate = false)
    {
        FEnhancedActionKeyMapping& Mapping = FlightMapping->MapKey(Action, Key);
        if (bNegate)
        {
            Mapping.Modifiers.Add(NewObject<UInputModifierNegate>(FlightMapping));
        }
    };

    // The left stick does the same as WASD: the nose goes where you push.
    PitchAction = MakeAction(TEXT("Pitch"));
    Map(PitchAction, EKeys::Gamepad_LeftY);
    Map(PitchAction, EKeys::W);
    Map(PitchAction, EKeys::S, true);

    RollAction = MakeAction(TEXT("Roll"));
    Map(RollAction, EKeys::E);
    Map(RollAction, EKeys::Q, true);

    YawAction = MakeAction(TEXT("Yaw"));
    Map(YawAction, EKeys::Gamepad_RightShoulder);
    Map(YawAction, EKeys::Gamepad_LeftShoulder, true);

    TurnAction = MakeAction(TEXT("Turn"));
    Map(TurnAction, EKeys::Gamepad_LeftX);
    Map(TurnAction, EKeys::D);
    Map(TurnAction, EKeys::A, true);

    ThrottleAction = MakeAction(TEXT("Throttle"));
    Map(ThrottleAction, EKeys::Gamepad_RightTriggerAxis);
    Map(ThrottleAction, EKeys::LeftShift);
    BrakeAction = MakeAction(TEXT("Brake"));
    Map(BrakeAction, EKeys::Gamepad_LeftTriggerAxis);
    Map(BrakeAction, EKeys::X);

    MouseLookYawAction = MakeAction(TEXT("MouseLookYaw"));
    Map(MouseLookYawAction, EKeys::MouseX);
    MouseLookPitchAction = MakeAction(TEXT("MouseLookPitch"));
    Map(MouseLookPitchAction, EKeys::MouseY);

    RecenterAction = MakeAction(TEXT("Recenter"));
    Map(RecenterAction, EKeys::MiddleMouseButton);
    Map(RecenterAction, EKeys::C);

    FireAction = MakeAction(TEXT("Fire"));
    Map(FireAction, EKeys::Gamepad_FaceButton_Bottom);
    Map(FireAction, EKeys::LeftMouseButton);
    Map(FireAction, EKeys::SpaceBar);
    MissileAction = MakeAction(TEXT("Missile"));
    Map(MissileAction, EKeys::Gamepad_FaceButton_Right);
    Map(MissileAction, EKeys::RightMouseButton);
    BombAction = MakeAction(TEXT("Bomb"));
    Map(BombAction, EKeys::Gamepad_RightThumbstick);
    Map(BombAction, EKeys::G);
    TrackAction = MakeAction(TEXT("Track"));
    Map(TrackAction, EKeys::Gamepad_FaceButton_Top);
    Map(TrackAction, EKeys::F);
    SwitchAction = MakeAction(TEXT("Switch"));
    Map(SwitchAction, EKeys::Gamepad_FaceButton_Left);
    Map(SwitchAction, EKeys::R);
}

void ASkyFlightPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
    EnsureInputCreated();

    UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(PlayerInputComponent);
    for (const UInputAction* Action : { PitchAction.Get(), RollAction.Get(), YawAction.Get(), TurnAction.Get(), ThrottleAction.Get(), BrakeAction.Get(),
        MouseLookYawAction.Get(), MouseLookPitchAction.Get(), RecenterAction.Get(),
        FireAction.Get(), MissileAction.Get(), BombAction.Get(), TrackAction.Get(), SwitchAction.Get() })
    {
        Input->BindActionValue(Action);
    }
}

void ASkyFlightPawn::NotifyControllerChanged()
{
    Super::NotifyControllerChanged();

    auto GetSubsystem = [](AController* InController) -> UEnhancedInputLocalPlayerSubsystem*
    {
        const APlayerController* PlayerController = Cast<APlayerController>(InController);
        return PlayerController ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer()) : nullptr;
    };

    if (FlightMapping)
    {
        if (UEnhancedInputLocalPlayerSubsystem* Previous = GetSubsystem(PreviousController))
        {
            Previous->RemoveMappingContext(FlightMapping);
        }
    }
    if (UEnhancedInputLocalPlayerSubsystem* Current = GetSubsystem(Controller))
    {
        EnsureInputCreated();
        Current->AddMappingContext(FlightMapping, 0);
    }
}
