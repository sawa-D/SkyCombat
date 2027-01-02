// Everything in the air that is not an aircraft: bullets, missiles, smoke and explosions. Also answers what clouds hide.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SkyBattlefield.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogSkyCombat, Log, All);

class ASkyBoss;
class ASkyCloudscape;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class USkyCombatantComponent;

/** One puff of smoke, lump of fire or glowing spark. */
struct FSkyParticle
{
    FVector Location = FVector::ZeroVector;
    FVector Velocity = FVector::ZeroVector;
    float StartSize = 0.f;
    float EndSize = 0.f;
    float Age = 0.f;
    /** 0 means the slot is free. */
    float Life = 0.f;
    /** Smoke: opacity, brightness, seed (0 for a trail). Glow: emitted colour. Fire: unused, heat, seed. */
    FVector3f Look = FVector3f::ZeroVector;
    /** Direction and length (cm) of the stretch of trail this covers; zero for a round puff. */
    FVector Stretch = FVector::ZeroVector;
    /** Downwards (cm/s2). */
    float Gravity = 0.f;
    /** How quickly the air stops it. */
    float Drag = 1.5f;
    /** Drawn as a line as long as the way it makes in this many seconds. */
    float Streak = 0.f;
};

/** What the three numbers of a particle do as it ages. */
enum class ESkyParticleLook : uint8
{
    Smoke,
    Glow,
    Fire
};

/** A burning piece thrown out by an explosion, dragging smoke behind it. */
struct FSkyDebris
{
    FVector Location;
    FVector Velocity;
    FVector TrailEnd;
    float Size;
    float Life;
    float Age = 0.f;
};

/** A fixed number of particles drawn as instances of one mesh; the oldest is reused when full. */
struct FSkyParticlePool
{
    TArray<FSkyParticle> Items;
    TArray<FTransform> Transforms;
    TArray<float> Looks;
    int32 Next = 0;

    void Init(UInstancedStaticMeshComponent* InMesh, int32 Count);
    void Add(const FSkyParticle& Particle);
    void Update(float DeltaTime, ESkyParticleLook Look);
    void Clear();

private:
    UInstancedStaticMeshComponent* Mesh = nullptr;
};

struct FSkyBullet
{
    TWeakObjectPtr<USkyCombatantComponent> Shooter;
    FVector Location;
    FVector Velocity;
    float Life;
    bool bFriendly;
};

struct FSkyMissile
{
    TWeakObjectPtr<USkyCombatantComponent> Shooter;
    /** Null once it has lost its target; it then flies straight on. */
    TWeakObjectPtr<USkyCombatantComponent> Target;
    FVector Location;
    FVector Direction;
    double Speed;
    float Life;
    /** Seconds the target has been hidden by cloud. */
    float BlindTime = 0.f;
    float SightTimer = 0.f;
    /** Fired by the player. */
    bool bFriendly = false;
    /** Where its smoke trail ends so far. */
    FVector TrailEnd = FVector::ZeroVector;
};

/** Flies in a curve that is known from the start, so that the sight can show where it will go off. */
struct FSkyBomb
{
    FVector Start;
    FVector Direction;
    /** At the start (cm/s). */
    double Speed;
    bool bFriendly = false;
    float Age = 0.f;
    FVector Location;
    FVector TrailEnd;
    FVector GetLocationAt(float Time) const;
};

UCLASS()
class SKYCOMBAT_API ASkyBattlefield : public AActor
{
    GENERATED_BODY()

public:
    ASkyBattlefield();

    /** The world's battlefield, created on first use. Null outside of play. */
    static ASkyBattlefield* Get(UWorld* World);

    /** Bullet speed (cm/s), added to the shooter's own. */
    static constexpr double BulletSpeed = 120000.0;

    /** Missile top speed (cm/s). Faster than any aircraft, but it turns wider. */
    UPROPERTY(EditAnywhere, Category = "Missile")
    double MissileSpeed = 62000.0;

    UPROPERTY(EditAnywhere, Category = "Missile")
    float MissileTurnRate = 19.f;

    UPROPERTY(EditAnywhere, Category = "Missile")
    float MissileLife = 9.f;

    void Register(USkyCombatantComponent* Combatant);
    void Unregister(USkyCombatantComponent* Combatant);

    using FCombatants = TArray<USkyCombatantComponent*, TInlineAllocator<20>>;
    /** Everyone on the other side, including those shot down and still falling. */
    FCombatants GetFoes(const USkyCombatantComponent& Self) const;
    /** The others on the same side that are still flying. */
    FCombatants GetMates(const USkyCombatantComponent& Self) const;

    float GetCloudDensity(const FVector& Location) const;
    /** False when there is enough cloud between two points to hide one from the other. */
    bool IsClearBetween(const FVector& From, const FVector& To) const;
    /** The boss is in the way. */
    bool IsHullBetween(const FVector& From, const FVector& To) const;

    /** While there is one. */
    TWeakObjectPtr<ASkyBoss> Boss;

    void FireBullet(USkyCombatantComponent* Shooter, const FVector& Location, const FVector& Velocity);
    void FireMissile(USkyCombatantComponent* Shooter, USkyCombatantComponent* Target, const FVector& Location, const FVector& Direction, double Speed);

    void FireBomb(USkyCombatantComponent* Shooter, const FVector& Location, const FVector& Direction, double Speed);
    /** Where a bomb fired like this would go off by itself, or on the boss's hull before that, and after how many seconds. */
    FVector PredictBomb(const FVector& Location, const FVector& Direction, double Speed, float& OutTime) const;
    int32 GetBombCount() const { return Bombs.Num(); }

    /** The nearest missile still following this aircraft, or null. */
    const FSkyMissile* FindThreat(const USkyCombatantComponent* Combatant) const;
    const TArray<FSkyMissile>& GetMissiles() const { return Missiles; }

    void Explode(const FVector& Location, const FVector& Velocity, float Size);
    void AddSmoke(const FVector& Location, const FVector& Velocity, float StartSize, float EndSize, float Life, float Opacity, float Brightness);
    /** A piece of a trail: the pieces overlap into one streak. */
    void AddTrail(const FVector& From, const FVector& To, float StartSize, float EndSize, float Life, float Opacity, float Brightness);
    void AddGlow(const FVector& Location, const FVector& Velocity, float StartSize, float EndSize, float Life, const FVector3f& Color);

    /** A lump of fire. Heat 1 starts white-hot, 0.5 orange. */
    void AddFire(const FVector& Location, const FVector& Velocity, float StartSize, float EndSize, float Life, float Heat);

    /** Removes all bullets, missiles, smoke and fire. */
    void Clear();

    FVector LastExplosion = FVector::ZeroVector;
    int32 Explosions = 0;
    /** Of the last one; 1 is an ordinary one. */
    float ExplosionLoudness = 1.f;
    /** How far off (cm) the last one still shakes an aircraft. */
    float ExplosionReach = 1.f;

    virtual void Tick(float DeltaTime) override;

protected:
    virtual void BeginPlay() override;

private:
    FCombatants GetSide(bool bPlayerSide) const;

    void UpdateBullets(float DeltaTime);
    void UpdateMissiles(float DeltaTime);
    void UpdateBombs(float DeltaTime);
    void UpdateDebris(float DeltaTime);
    void UpdateFlash(float DeltaTime);
    /** Sparks, burning pieces, a blast wave and light on everything around. Size as in Explode. */
    void Burst(const FVector& Location, const FVector& Velocity, float Size, int32 Sparks, int32 Pieces, float WaveSize);
    /** The bomb goes off: damage, fire, and a hole in the clouds. */
    void Blast(const FVector& Location, bool bFriendly);

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> SmokeMesh;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> GlowMesh;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> TracerMesh;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> FireMesh;

    UPROPERTY()
    TObjectPtr<UInstancedStaticMeshComponent> WaveMesh;

    /** Shines on aircraft and smoke; the clouds have their own (ASkyCloudscape::SetFlash). */
    UPROPERTY()
    TObjectPtr<UPointLightComponent> FlashLight;

    UPROPERTY(Transient)
    TObjectPtr<ASkyCloudscape> Cloudscape;

    FSkyParticlePool Smoke;
    FSkyParticlePool Glow;
    FSkyParticlePool Fire;
    FSkyParticlePool Waves;
    TArray<FSkyDebris> Debris;
    /** Of the brightest explosion now: its size (cm) and age. */
    float FlashSize = 0.f;
    float FlashAge = 0.f;
    TArray<FSkyBullet> Bullets;
    TArray<FSkyMissile> Missiles;
    TArray<FSkyBomb> Bombs;
    TArray<TWeakObjectPtr<USkyCombatantComponent>> Combatants;
};
