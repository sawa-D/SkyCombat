#include "SkyCombatantComponent.h"

#include "GameFramework/Actor.h"
#include "SkyBattlefield.h"
#include "SkyBombSettings.h"

namespace
{
    /** Seconds between checks for cloud in the line of sight. */
    constexpr float SightInterval = 0.12f;
    /** From this cloud density on, an aircraft is hidden. */
    constexpr float HidingDensity = 0.6f;
    constexpr double MuzzleAhead = 900.0;
    constexpr double MuzzleBelow = 160.0;
}

USkyCombatantComponent::USkyCombatantComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
}

void USkyCombatantComponent::BeginPlay()
{
    Super::BeginPlay();
    Battlefield = ASkyBattlefield::Get(GetWorld());
    if (Battlefield)
    {
        Battlefield->Register(this);
    }
    Restore();
}

void USkyCombatantComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Battlefield)
    {
        Battlefield->Unregister(this);
    }
    Super::EndPlay(Reason);
}

void USkyCombatantComponent::Restore()
{
    Health = MaxHealth;
    Bullets = MaxBullets;
    Missiles = MaxMissiles;
    // Only the player's aircraft carries any.
    Bombs = bPlayerSide ? GetDefault<USkyBombSettings>()->Count : 0;
    BombReload = 0.f;
    RailReload[0] = RailReload[1] = 0.f;
    Lock = 0.f;
    bSeesTarget = false;
    bTrigger = false;
    bInvulnerable = false;
    bAboutToFire = false;
    BulletCooldownLeft = MissileCooldownLeft = 0.f;
}

void USkyCombatantComponent::SetTarget(USkyCombatantComponent* NewTarget)
{
    if (Target.Get() != NewTarget)
    {
        Target = NewTarget;
        Lock = SightTimer = 0.f;
        bSeesTarget = false;
    }
}

FVector USkyCombatantComponent::GetLocation() const
{
    return GetOwner()->GetActorTransform().TransformPosition(Place);
}

FVector USkyCombatantComponent::GetVelocity() const
{
    return GetOwner()->GetVelocity();
}

FVector USkyCombatantComponent::GetNose() const
{
    return GetOwner()->GetActorForwardVector();
}

bool USkyCombatantComponent::IsHidden() const
{
    return CloudDensity >= HidingDensity;
}

int32 USkyCombatantComponent::GetReadyMissiles() const
{
    return FMath::Min(Missiles, (RailReload[0] <= 0.f ? 1 : 0) + (RailReload[1] <= 0.f ? 1 : 0));
}

FVector USkyCombatantComponent::GetLeadPoint() const
{
    const USkyCombatantComponent* Other = Target.Get();
    if (!Other)
    {
        return GetLocation() + GetNose() * 100000.0;
    }
    const FVector Start = GetLocation();
    const double Speed = ASkyBattlefield::BulletSpeed + GetVelocity().Size();
    FVector Point = Other->GetLocation();
    for (int32 Step = 0; Step < 3; ++Step)
    {
        Point = Other->GetLocation() + Other->GetVelocity() * (FVector::Dist(Start, Point) / Speed);
    }
    return Point;
}

void USkyCombatantComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (!Battlefield)
    {
        return;
    }

    CloudDensity = Battlefield->GetCloudDensity(GetLocation());
    BulletCooldownLeft = FMath::Max(0.f, BulletCooldownLeft - DeltaTime);
    MissileCooldownLeft = FMath::Max(0.f, MissileCooldownLeft - DeltaTime);
    if (Missiles > 0)
    {
        for (float& Rail : RailReload)
        {
            Rail = FMath::Max(0.f, Rail - DeltaTime);
        }
    }

    const USkyCombatantComponent* Other = Target.Get();
    const bool bFighting = Other && !Other->IsDown() && !IsDown();
    SightTimer -= DeltaTime;
    if (!bFighting)
    {
        bSeesTarget = false;
    }
    else if (SightTimer <= 0.f)
    {
        SightTimer = SightInterval;
        bSeesTarget = !IsHidden() && !Other->IsHidden() && Battlefield->IsClearBetween(GetLocation(), Other->GetLocation())
            && !Battlefield->IsHullBetween(GetLocation(), Other->GetLocation());
    }

    bool bInCone = false;
    if (bSeesTarget)
    {
        const FVector To = Other->GetLocation() - GetLocation();
        bInCone = To.SizeSquared() < FMath::Square(double(LockRange)) && (To.GetSafeNormal() | GetNose()) > FMath::Cos(FMath::DegreesToRadians(LockAngle));
    }
    // A lock is lost faster than it builds, but not from a single wisp of cloud.
    Lock = FMath::Clamp(Lock + (bInCone ? DeltaTime / FMath::Max(LockTime, 0.05f) : -DeltaTime * 3.f), 0.f, 1.f);

    BombReload = FMath::Max(BombReload - DeltaTime, 0.f);
    UpdateGun(DeltaTime);
}

void USkyCombatantComponent::UpdateGun(float DeltaTime)
{
    bFiring = bTrigger && Bullets > 0 && !IsDown();
    if (!bFiring)
    {
        ShotTimer = 0.f;
        return;
    }
    const FVector Nose = GetNose();
    const FVector Muzzle = GetLocation() + Nose * MuzzleAhead - GetOwner()->GetActorUpVector() * MuzzleBelow;
    FVector Aim = Nose;
    if (bSeesTarget)
    {
        const FVector Lead = (GetLeadPoint() - Muzzle).GetSafeNormal();
        if ((Lead | Nose) > FMath::Cos(FMath::DegreesToRadians(GunAimAssist)))
        {
            Aim = Lead;
        }
    }
    const float Interval = 1.f / FMath::Max(BulletsPerSecond, 1.f);
    for (ShotTimer += DeltaTime; ShotTimer >= Interval && Bullets > 0; ShotTimer -= Interval)
    {
        --Bullets;
        const FVector Direction = FMath::VRandCone(Aim, FMath::DegreesToRadians(GunSpread));
        Battlefield->FireBullet(this, Muzzle, Direction * (ASkyBattlefield::BulletSpeed + GetVelocity().Size()));
    }
}

bool USkyCombatantComponent::FireMissile()
{
    if (!Battlefield || IsDown() || GetReadyMissiles() <= 0)
    {
        return false;
    }
    const int32 Rail = RailReload[0] <= 0.f ? 0 : 1;
    RailReload[Rail] = MissileReload;
    --Missiles;
    ++MissilesFired;
    const FVector Side = GetOwner()->GetActorRightVector() * (Rail == 0 ? -350.0 : 350.0) - GetOwner()->GetActorUpVector() * 250.0;
    Battlefield->FireMissile(this, Lock >= 1.f ? Target.Get() : nullptr, GetLocation() + Side, GetNose(), GetVelocity().Size());
    return true;
}

FVector USkyCombatantComponent::GetBombMuzzle() const
{
    return GetLocation() - GetOwner()->GetActorUpVector() * 400.0;
}

bool USkyCombatantComponent::FireBomb()
{
    if (!Battlefield || !IsBombReady())
    {
        return false;
    }
    --Bombs;
    ++BombsFired;
    BombReload = GetDefault<USkyBombSettings>()->Reload;
    Battlefield->FireBomb(this, GetBombMuzzle(), GetNose(), GetVelocity().Size());
    return true;
}

void USkyCombatantComponent::TakeBlast(const FVector& From, float InMissiles)
{
    Damage(MissileDamage * InMissiles, From);
}

void USkyCombatantComponent::TakeBullet(const FVector& From)
{
    if (BulletCooldownLeft <= 0.f)
    {
        BulletCooldownLeft = BulletHitCooldown;
        Damage(BulletDamage, From);
    }
}

void USkyCombatantComponent::TakeMissile(const FVector& From)
{
    if (MissileCooldownLeft <= 0.f)
    {
        MissileCooldownLeft = MissileHitCooldown;
        Damage(MissileDamage, From);
    }
}

void USkyCombatantComponent::Crash()
{
    if (!IsDown())
    {
        Health = 0.f;
        Lock = 0.f;
        OnDown.Broadcast();
    }
}

void USkyCombatantComponent::Damage(float Amount, const FVector& From)
{
    if (IsDown() || bInvulnerable)
    {
        return;
    }
    ++HitsTaken;
    Health = FMath::Max(0.f, Health - Amount);
    UE_LOG(LogSkyCombat, Log, TEXT("%s hit for %.0f, %.0f left, %.0f m apart"), *GetOwner()->GetClass()->GetName(), Amount, Health,
        Target.IsValid() ? FVector::Dist(GetLocation(), Target->GetLocation()) / 100.0 : 0.0);
    OnHit.Broadcast(From, Amount);
    if (IsDown())
    {
        Lock = 0.f;
        OnDown.Broadcast();
    }
}
