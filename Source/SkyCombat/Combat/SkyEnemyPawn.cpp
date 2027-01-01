#include "SkyEnemyPawn.h"

#include "../Flight/SkyFlightMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/StaticMesh.h"
#include "SkyBattlefield.h"
#include "SkyCombatantComponent.h"

namespace
{
    /** Drawn larger than life, so that it can be made out at fighting distance. */
    constexpr double BodyScale = 1.5;
    // Places on the model (cm).
    constexpr double NozzleX = -800.0, NozzleY = 100.0, NozzleZ = -8.0;
    // Well behind the tip, because fresh pieces of trail reach forward.
    const FVector WingTip(-900.0, 590.0, -9.0);

    // Speed (cm/s) and thrust close to the player, and far away.
    constexpr float NormalMaxSpeed = 29000.f;
    constexpr float NormalEnginePower = 9400.f;
    constexpr float CatchUpMaxSpeed = 42000.f;
    constexpr float CatchUpEnginePower = 21000.f;
}

ASkyEnemyPawn::ASkyEnemyPawn()
    : JetModel(FSoftObjectPath(TEXT("/Game/Models/SM_Jet.SM_Jet")))
    , FlameModel(FSoftObjectPath(TEXT("/Game/Models/SM_Flame.SM_Flame")))
{
    PrimaryActorTick.bCanEverTick = true;
    AutoPossessAI = EAutoPossessAI::Disabled;

    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);
    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    Body->SetupAttachment(Root);
    Body->SetRelativeScale3D(FVector(BodyScale));
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    for (const double Side : { -1.0, 1.0 })
    {
        UStaticMeshComponent* Flame = CreateDefaultSubobject<UStaticMeshComponent>(Side < 0.0 ? TEXT("LeftFlame") : TEXT("RightFlame"));
        Flame->SetupAttachment(Body);
        Flame->SetRelativeLocation(FVector(NozzleX + 15.0, Side * NozzleY, NozzleZ));
        Flame->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Flame->SetCastShadow(false);
        Flames.Add(Flame);
    }

    FlightMovement = CreateDefaultSubobject<USkyFlightMovementComponent>(TEXT("FlightMovement"));
    FlightMovement->SetUpdatedComponent(Root);
    FlightMovement->bTickBeforeOwner = false;
    FlightMovement->PrimaryComponentTick.AddPrerequisite(this, PrimaryActorTick);
    // A little slower and wider in turns than the player, so that it can be chased down.
    FSkyFlightTuning& Tuning = FlightMovement->Tuning;
    Tuning.MinSpeed = 9000.f;
    // The pilot slows down by easing the throttle; it has no brake.
    Tuning.CoastDrag = 1.f;
    Tuning.MaxSpeed = NormalMaxSpeed;
    Tuning.EnginePower = NormalEnginePower;
    Tuning.AssistedTurnRate = 36.f;
    Tuning.AssistedBankAngle = 68.f;
    Tuning.MaxPitchRate = 40.f;
    Tuning.PitchBuildTime = 0.f;
    Tuning.PitchStopBoost = 1.f;
    Tuning.FullLoadTurnRate = 40.f;

    Combatant = CreateDefaultSubobject<USkyCombatantComponent>(TEXT("Combatant"));
}

UPawnMovementComponent* ASkyEnemyPawn::GetMovementComponent() const
{
    return FlightMovement;
}

void ASkyEnemyPawn::BeginPlay()
{
    Super::BeginPlay();
    Battlefield = ASkyBattlefield::Get(GetWorld());
    Body->SetStaticMesh(JetModel.LoadSynchronous());
    for (UStaticMeshComponent* Flame : Flames)
    {
        Flame->SetStaticMesh(FlameModel.LoadSynchronous());
    }
    Combatant->OnDown.AddWeakLambda(this, [this]()
    {
        DownTime = 0.f;
        FallTime = FMath::FRandRange(1.8f, 3.2f);
        Battlefield->Explode(GetActorLocation(), GetVelocity(), 1300.f);
    });
    Arrive(FSkyArrival());
}

void ASkyEnemyPawn::Arrive(const FSkyArrival& Arrival)
{
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    const FVector Center = Player ? Player->GetActorLocation() : GetActorLocation();
    const FRotator Facing(0.0, Player ? Player->GetActorRotation().Yaw : 0.0, 0.0);
    FVector Place = Center + Facing.RotateVector(FVector(250000.0, 0.0, 20000.0));
    for (int32 Try = 0; Try < 60; ++Try)
    {
        const double Spread = Arrival.bInView ? 10.0 + Try : 75.0 + Try;
        const FRotator Bearing = Facing + FRotator(0.0, FMath::FRandRange(-Spread, Spread), 0.0);
        const double Distance = FMath::FRandRange(Arrival.Nearest, Arrival.Farthest) * 100.0;
        FVector Candidate = Center + Bearing.RotateVector(FVector(Distance, 0.0, 0.0));
        Candidate.Z = FMath::Clamp(Center.Z + FMath::FRandRange(-10000.f, 30000.f), 130000.0, 400000.0);
        if (!Battlefield || (Battlefield->GetCloudDensity(Candidate) <= 0.f && (!Arrival.bInView || Battlefield->IsClearBetween(Center, Candidate))))
        {
            Place = Candidate;
            break;
        }
    }
    Begin(Place, Facing.Yaw + (Arrival.bInView ? FMath::FRandRange(-25.f, 25.f) : FMath::FRandRange(60.f, 300.f)), Arrival);
}

void ASkyEnemyPawn::ArriveBeside(const ASkyEnemyPawn& Leader, int32 Number, const FSkyArrival& Arrival)
{
    const FRotator Course(0.0, Leader.GetActorRotation().Yaw, 0.0);
    // Left and right in turn, each pair further out and back.
    const double Side = Number % 2 == 1 ? 1.0 : -1.0;
    const double Out = (Number + 1) / 2;
    FVector Place = Leader.GetActorLocation() + Course.RotateVector(FVector(-12000.0 * Out, Side * 35000.0 * Out, 0.0));
    for (int32 Try = 0; Try < 30; ++Try)
    {
        const FVector Candidate = Leader.GetActorLocation() + Course.RotateVector(FVector(-12000.0 * Out, Side * (35000.0 * Out + Try * 1500.0), FMath::FRandRange(-5000.f, 5000.f)));
        if (!Battlefield || Battlefield->GetCloudDensity(Candidate) <= 0.f)
        {
            Place = Candidate;
            break;
        }
    }
    Begin(Place, Course.Yaw, Arrival);
}

void ASkyEnemyPawn::Begin(const FVector& Place, double Heading, const FSkyArrival& Arrival)
{
    Pilot.Reset();
    Pilot.Skill = Arrival.Skill;
    Combatant->GunAimAssist = Arrival.AimAssist;
    Combatant->GunSpread = Arrival.GunSpread;
    Combatant->LockTime = Arrival.LockTime;

    SetActorLocationAndRotation(Place, FRotator(0.0, Heading, 0.0), false, nullptr, ETeleportType::ResetPhysics);
    FlightMovement->ForwardSpeed = 20000.f;
    FlightMovement->CurrentAngularVelocity = FRotator::ZeroRotator;
    FlightMovement->Icing = 0.f;
    Combatant->Restore();
    DownTime = -1.f;
    SetActorHiddenInGame(false);
}

void ASkyEnemyPawn::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (!Battlefield)
    {
        return;
    }
    const USkyCombatantComponent* Foe = Combatant->GetTarget();
    // Far away it gets extra speed, so that running in a straight line does not end the fight.
    const double Gap = Foe ? FVector::Dist(Foe->GetLocation(), GetActorLocation()) : 0.0;
    const float CatchUp = FMath::GetMappedRangeValueClamped(FVector2D(120000.0, 300000.0), FVector2D(0.0, 1.0), Gap);
    FlightMovement->Tuning.MaxSpeed = FMath::Lerp(NormalMaxSpeed, CatchUpMaxSpeed, CatchUp);
    FlightMovement->Tuning.EnginePower = FMath::Lerp(NormalEnginePower, CatchUpEnginePower, CatchUp);

    if (DownTime >= 0.f)
    {
        Fall(DeltaTime);
        return;
    }
    FlightMovement->UpdateIcing(Combatant->GetCloudDensity(), DeltaTime);
    Pilot.Fly(DeltaTime, *FlightMovement, *Combatant, *Battlefield);
    UpdateTrail(DeltaTime);
}

void ASkyEnemyPawn::ShootDown()
{
    Combatant->Crash();
}

void ASkyEnemyPawn::Fall(float DeltaTime)
{
    const bool bWasFalling = DownTime < FallTime;
    DownTime += DeltaTime;
    if (bWasFalling)
    {
        // Out of control: rolling, nose dropping, on fire.
        FlightMovement->SetThrottleInput(0.3f);
        FlightMovement->SetTurnInput(0.f);
        FlightMovement->SetRollInput(0.9f);
        FlightMovement->SetPitchInput(-0.15f);
        for (TrailDistance += GetVelocity().Size() * DeltaTime; TrailDistance > 700.0; TrailDistance -= 700.0)
        {
            const FVector At = GetActorLocation() - GetActorForwardVector() * TrailDistance;
            Battlefield->AddSmoke(At, GetVelocity() * 0.15 + FMath::VRand() * 300.0, 500.f, 1900.f, 4.f, 0.95f, 0.04f);
            Battlefield->AddGlow(At, GetVelocity() * 0.5, 500.f, 120.f, 0.25f, FVector3f(36.f, 14.f, 3.f));
        }
        if (DownTime >= FallTime || GetActorLocation().Z < 3000.0)
        {
            DownTime = FMath::Max(DownTime, FallTime);
            Battlefield->Explode(GetActorLocation(), GetVelocity() * 0.4, 3200.f);
            SetActorHiddenInGame(true);
        }
    }
    else
    {
        Destroy();
    }
}

void ASkyEnemyPawn::UpdateTrail(float DeltaTime)
{
    const float Density = Combatant->GetCloudDensity();
    SinceCloud = Density > 0.4f ? 0.f : SinceCloud + DeltaTime;
    // Fresh out of a cloud it drags some of it along.
    const float Drag = 1.f - FMath::Clamp(SinceCloud / 1.3f, 0.f, 1.f);
    const float Load = FlightMovement->GetTurnLoad();
    const float Hurt = 1.f - Combatant->GetHealthFraction();
    // Damaged: one thick dark trail. Otherwise two thin ones from the wing tips, plus whatever cloud it drags along.
    const bool bSmoking = Hurt > 0.45f;
    const FVector Tail = GetActorLocation() - GetActorForwardVector() * 1200.0;
    const double Gap = FVector::Dist(Tail, TrailEnd);
    if (Gap > 1600.0)
    {
        const bool bSamePlace = Gap < 20000.0; // Not from where it was before arriving somewhere new.
        if (bSamePlace && (bSmoking || Drag > 0.f))
        {
            const float Size = 200.f + 900.f * Drag;
            Battlefield->AddTrail(TrailEnd, Tail, Size, Size * 3.f, bSmoking ? 3.5f : 2.6f, bSmoking ? 0.85f : 0.9f * Drag, bSmoking ? 0.1f : 0.85f);
        }
        TrailEnd = Tail;
        for (int32 Index = 0; Index < 2; ++Index)
        {
            const FVector Tip = GetActorTransform().TransformPosition(FVector(WingTip.X, Index == 0 ? -WingTip.Y : WingTip.Y, WingTip.Z) * BodyScale);
            if (bSamePlace)
            {
                Battlefield->AddTrail(TipEnds[Index], Tip, 90.f, 330.f, 2.6f, FMath::Clamp(0.35f + 0.6f * Load, 0.f, 0.95f), 0.9f);
            }
            TipEnds[Index] = Tip;
        }
    }

    // Flames grow with the throttle. From far away the glow is what can be seen.
    const float Power = FlightMovement->GetThrottle();
    for (UStaticMeshComponent* Flame : Flames)
    {
        Flame->SetRelativeScale3D(FVector(1.2 + 5.0 * Power * Power, 1.0, 1.0));
        const FVector Nozzle = Flame->GetComponentLocation() + GetActorForwardVector() * 40.0;
        Battlefield->AddGlow(Nozzle + GetVelocity() * DeltaTime, GetVelocity(), 55.f, 40.f, DeltaTime * 1.5f, FVector3f(24.f, 10.f, 3.5f) * (0.35f + 0.65f * Power));
    }
}
