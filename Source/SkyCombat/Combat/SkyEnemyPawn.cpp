#include "SkyEnemyPawn.h"

#include "../Flight/SkyFlightMovementComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SkyBattlefield.h"
#include "SkyCombatantComponent.h"
#include "SkyJetMesh.h"

namespace
{
    /** Drawn larger than life, so that it can be made out at fighting distance. */
    constexpr double BodyScale = 1.5;

    // Speed (cm/s) and thrust close to the player, and far away.
    constexpr float NormalMaxSpeed = 29000.f;
    constexpr float NormalEnginePower = 9400.f;
    constexpr float CatchUpMaxSpeed = 42000.f;
    constexpr float CatchUpEnginePower = 21000.f;
}

ASkyEnemyPawn::ASkyEnemyPawn()
{
    PrimaryActorTick.bCanEverTick = true;
    AutoPossessAI = EAutoPossessAI::Disabled;

    USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);
    Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
    Body->SetupAttachment(Root);
    Body->SetRelativeScale3D(FVector(BodyScale));
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    FlightMovement = CreateDefaultSubobject<USkyFlightMovementComponent>(TEXT("FlightMovement"));
    FlightMovement->SetUpdatedComponent(Root);
    FlightMovement->bTickBeforeOwner = false;
    FlightMovement->PrimaryComponentTick.AddPrerequisite(this, PrimaryActorTick);
    // A little slower and wider in turns than the player, so that it can be chased down.
    FSkyFlightTuning& Tuning = FlightMovement->Tuning;
    Tuning.MinSpeed = 9000.f;
    Tuning.MaxSpeed = NormalMaxSpeed;
    Tuning.EnginePower = NormalEnginePower;
    Tuning.AssistedTurnRate = 36.f;
    Tuning.AssistedBankAngle = 68.f;
    Tuning.MaxPitchRate = 40.f;
    Tuning.PitchBuildTime = 0.f;
    Tuning.PitchStopBoost = 1.f;
    Tuning.FullLoadTurnRate = 40.f;

    Combatant = CreateDefaultSubobject<USkyCombatantComponent>(TEXT("Combatant"));
    Combatant->GunSpread = 0.6f;
    Combatant->LockTime = 1.5f;
}

UPawnMovementComponent* ASkyEnemyPawn::GetMovementComponent() const
{
    return FlightMovement;
}

void ASkyEnemyPawn::BeginPlay()
{
    Super::BeginPlay();
    Battlefield = ASkyBattlefield::Get(GetWorld());
    Body->SetStaticMesh(SkyJetMesh::Get());
    if (UMaterialInterface* Paint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Combat/M_Jet.M_Jet")))
    {
        Body->SetMaterial(0, Paint);
    }
    Combatant->OnDown.AddWeakLambda(this, [this]()
    {
        ++TimesDowned;
        DownTime = 0.f;
        FallTime = FMath::FRandRange(1.8f, 3.2f);
        Battlefield->Explode(GetActorLocation(), GetVelocity(), 1300.f);
    });
    Arrive();
}

void ASkyEnemyPawn::Arrive()
{
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    const FVector Center = Player ? Player->GetActorLocation() : GetActorLocation();
    const FRotator Facing(0.0, Player ? Player->GetActorRotation().Yaw : 0.0, 0.0);
    FVector Place = Center + Facing.RotateVector(FVector(250000.0, 0.0, 20000.0));
    for (int32 Try = 0; Try < 60; ++Try)
    {
        // The first one flies ahead of the player, an invitation to give chase; later ones come from anywhere in front.
        const double Spread = bFirstArrival ? 10.0 + Try : 75.0 + Try;
        const FRotator Bearing = Facing + FRotator(0.0, FMath::FRandRange(-Spread, Spread), 0.0);
        const double Distance = bFirstArrival ? FMath::FRandRange(130000.f, 190000.f) : FMath::FRandRange(260000.f, 380000.f);
        FVector Candidate = Center + Bearing.RotateVector(FVector(Distance, 0.0, 0.0));
        Candidate.Z = FMath::Clamp(Center.Z + FMath::FRandRange(-10000.f, 30000.f), 130000.0, 400000.0);
        if (!Battlefield || (Battlefield->GetCloudDensity(Candidate) <= 0.f && (!bFirstArrival || Battlefield->IsClearBetween(Center, Candidate))))
        {
            Place = Candidate;
            break;
        }
    }
    Pilot.Reset();
    // Time to get going before the first shots.
    Pilot.Skill.PeaceTime = bFirstArrival ? 14.f : 5.f;
    const double Heading = Facing.Yaw + (bFirstArrival ? FMath::FRandRange(-25.f, 25.f) : FMath::FRandRange(60.f, 300.f));
    bFirstArrival = false;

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
    // The player starts over after being shot down, and so does the enemy.
    const USkyCombatantComponent* Foe = Combatant->GetTarget();
    const bool bPlayerDown = Foe && Foe->IsDown();
    if (bPlayerWasDown && !bPlayerDown)
    {
        bFirstArrival = true;
        Arrive();
    }
    bPlayerWasDown = bPlayerDown;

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
    else if (DownTime > FallTime + RespawnDelay)
    {
        const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
        const USkyCombatantComponent* Foe = Combatant->GetTarget();
        if (Player && Foe && !Foe->IsDown())
        {
            Arrive();
        }
    }
}

void ASkyEnemyPawn::UpdateTrail(float DeltaTime)
{
    const float Density = Combatant->GetCloudDensity();
    SinceCloud = Density > 0.4f ? 0.f : SinceCloud + DeltaTime;
    // Fresh out of a cloud it drags some of it along.
    const float Drag = 1.f - FMath::Clamp(SinceCloud / 1.3f, 0.f, 1.f);
    const float Load = FlightMovement->GetTurnLoad();
    const float Opacity = FMath::Clamp(0.25f + 0.5f * Load + 0.6f * Drag, 0.f, 0.9f);
    const float Hurt = 1.f - Combatant->GetHealthFraction();
    const FVector Tail = GetActorLocation() - GetActorForwardVector() * 1200.0;
    const double Gap = FVector::Dist(Tail, TrailEnd);
    if (Gap > 1600.0)
    {
        const float Size = 200.f + 900.f * Drag;
        // Smoke darkens as damage builds up.
        const bool bSmoking = Hurt > 0.45f;
        if (Gap < 20000.0) // Not from where it was before arriving somewhere new.
        {
            Battlefield->AddTrail(TrailEnd, Tail, Size, Size * 3.f, bSmoking ? 3.5f : 2.6f, bSmoking ? 0.85f : Opacity, bSmoking ? 0.1f : 0.85f);
        }
        TrailEnd = Tail;
    }
    for (const double Side : { -78.0, 78.0 })
    {
        const FVector Nozzle = GetActorTransform().TransformPosition(FVector(-800.0, Side, -8.0) * BodyScale);
        Battlefield->AddGlow(Nozzle + GetVelocity() * DeltaTime, GetVelocity(), 95.f, 60.f, DeltaTime * 1.5f, FVector3f(30.f, 13.f, 5.f));
    }
}
