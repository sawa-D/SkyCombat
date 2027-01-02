// Weapons, lock-on and damage of one aircraft. The player and the enemy use the same component and the same rules.
// Large things have several, one for each part that can be broken.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "SkyCombatantComponent.generated.h"

class ASkyBattlefield;

UCLASS(ClassGroup = (Combat), meta = (BlueprintSpawnableComponent))
class SKYCOMBAT_API USkyCombatantComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    USkyCombatantComponent();

    // --- Toughness. "Health" is in whatever unit the damage values use. ---

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
    float MaxHealth = 100.f;

    /** Health lost per bullet that hits this aircraft. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
    float BulletDamage = 4.f;

    /** Health lost per missile that hits this aircraft. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
    float MissileDamage = 60.f;

    /** Seconds after a bullet hit during which further bullets do nothing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
    float BulletHitCooldown = 0.f;

    /** Seconds after a missile hit during which further missiles do nothing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Damage")
    float MissileHitCooldown = 0.f;

    // --- Gun ---

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun")
    int32 MaxBullets = 1200;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun")
    float BulletsPerSecond = 20.f;

    /** Random scatter (deg). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun")
    float GunSpread = 0.2f;

    /** Bullets bend toward the right spot when the nose is within this angle (deg) of it. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Gun")
    float GunAimAssist = 2.5f;

    // --- Missiles ---

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Missile")
    int32 MaxMissiles = 24;

    /** Seconds until a fired missile is replaced; two are ready at a time. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Missile")
    float MissileReload = 6.f;

    /** Seconds the target has to stay in view for a lock. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Missile")
    float LockTime = 1.f;

    /** Lock range (cm). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Missile")
    float LockRange = 300000.f;

    /** How far (deg) the target may be from the nose. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Missile")
    float LockAngle = 20.f;

    /** The player's aircraft. Everyone else goes for it, and not for one another. */
    bool bPlayerSide = false;
    /** Hits do nothing, until Restore. */
    bool bInvulnerable = false;

    // --- Parts of something large ---

    /** Where the part is on its owner (cm); its own middle for an aircraft. */
    FVector Place = FVector::ZeroVector;
    /** How close (cm) a shot has to pass to count as a hit, if that is more than for an aircraft. */
    double HitRadius = 0.0;
    /** Shown to the player. Empty for a whole aircraft. */
    FString PartName;
    bool IsPart() const { return !PartName.IsEmpty(); }
    /** Has to be broken to win: heard, and shown on the radar. */
    bool bVital = true;
    /** Computer pilots turn away at this distance (cm), if that is further out than usual. */
    double KeepAway = 0.0;
    /** Warns the player as an enemy with a lock does. */
    bool bAboutToFire = false;

    // --- Controls, set by the owning aircraft ---

    bool bTrigger = false;
    /** Fires one missile if one is ready; it only follows the target when locked. */
    bool FireMissile();

    /** Throws a bomb ahead if one is ready. See USkyBombSettings. */
    bool FireBomb();
    FVector GetBombMuzzle() const;

    /** Full health and ammunition, no lock. */
    void Restore();

    // --- State ---

    USkyCombatantComponent* GetTarget() const { return Target.Get(); }
    /** A new target has to be seen and locked on to afresh. */
    void SetTarget(USkyCombatantComponent* NewTarget);
    /** The target is not hidden by cloud. */
    bool SeesTarget() const { return bSeesTarget; }
    /** Radar loses an aircraft inside thick cloud. */
    bool IsHidden() const;
    /** Lock progress, 0-1. */
    float GetLock() const { return Lock; }
    float GetHealthFraction() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }
    bool IsDown() const { return Health <= 0.f; }
    float GetCloudDensity() const { return CloudDensity; }
    int32 GetBullets() const { return Bullets; }
    int32 GetMissiles() const { return Missiles; }
    int32 GetReadyMissiles() const;
    int32 GetBombs() const { return Bombs; }
    bool IsBombReady() const { return Bombs > 0 && BombReload <= 0.f && !IsDown(); }
    bool IsFiring() const { return bFiring; }

    FVector GetLocation() const;
    FVector GetVelocity() const;
    FVector GetNose() const;
    /** Where to point the gun so that bullets fired now meet the target. */
    FVector GetLeadPoint() const;

    /** From points at where the shot came from. */
    void TakeBullet(const FVector& From);
    void TakeMissile(const FVector& From);
    /** Damage of this many missiles at once. */
    void TakeBlast(const FVector& From, float Missiles);
    /** Destroyed at once, by hitting the sea. */
    void Crash();

    /** Counts hits, so that others can react to new ones. */
    int32 HitsTaken = 0;
    int32 MissilesFired = 0;
    int32 BombsFired = 0;

    FSimpleMulticastDelegate OnDown;
    /** Direction the shot came from (world), and health lost. */
    TMulticastDelegate<void(const FVector&, float)> OnHit;

    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    void Damage(float Amount, const FVector& From);
    void UpdateGun(float DeltaTime);

    UPROPERTY(Transient)
    TObjectPtr<ASkyBattlefield> Battlefield;

    TWeakObjectPtr<USkyCombatantComponent> Target;
    float Health = 100.f;
    float CloudDensity = 0.f;
    float Lock = 0.f;
    int32 Bullets = 0;
    int32 Missiles = 0;
    int32 Bombs = 0;
    float BombReload = 0.f;
    float RailReload[2] = { 0.f, 0.f };
    float ShotTimer = 0.f;
    float SightTimer = 0.f;
    float BulletCooldownLeft = 0.f;
    float MissileCooldownLeft = 0.f;
    bool bSeesTarget = false;
    bool bFiring = false;
};
