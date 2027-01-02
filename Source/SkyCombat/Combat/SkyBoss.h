// The boss: a flying wing 800 m across with parts to break. Shot down by breaking all four engines.
// Made of plain boxes for now, to find out how it plays.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "SkyBoss.generated.h"

class ASkyBattlefield;
class UMaterialInterface;
class USkyCombatantComponent;
class UStaticMesh;
class UStaticMeshComponent;

enum class ESkyBossPart : uint8
{
    Engine,
    Radar,
    Launcher,
    Turret,
};

/** Every part is a combatant of its own, so aiming, locking on and being hit work as for any enemy. */
USTRUCT()
struct FSkyBossPart
{
    GENERATED_BODY()

    UPROPERTY()
    TObjectPtr<USkyCombatantComponent> Combatant;

    /** Everything that is seen of the part. */
    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> Meshes;

    /** Turrets: turns towards the player. */
    UPROPERTY()
    TObjectPtr<USceneComponent> Gun;

    ESkyBossPart Kind = ESkyBossPart::Engine;
    /** -1 on the left wing, 1 on the right, 0 in the middle. */
    int32 Side = 0;
    /** Turrets: where the gun points (world). */
    FVector Aim = FVector::ForwardVector;
    float BurstLeft = 0.f;
    float PauseLeft = 0.f;
    float ShotTimer = 0.f;
};

UCLASS()
class SKYCOMBAT_API ASkyBoss : public AActor
{
    GENERATED_BODY()

public:
    ASkyBoss();

    virtual void Tick(float DeltaTime) override;
    virtual FVector GetVelocity() const override { return Motion; }

    /** Where the line first meets the hull. Broken and working parts do not count. */
    bool TraceHull(const FVector& From, const FVector& To, FVector& OutPoint) const;

    /** Inside the hull. */
    bool Contains(const FVector& Location) const;

    int32 CountParts(ESkyBossPart Kind) const;
    bool IsDying() const { return DyingTime >= 0.f; }
    /** How far the warning before a salvo has come, 0-1. */
    float GetSalvoCharge() const { return Charge; }
    /** What was broken last, for a few seconds; otherwise empty. */
    FString GetNews() const;

    /** All engines are gone; it is going down. */
    FSimpleMulticastDelegate OnDefeated;

    // For test scripts.
    UFUNCTION(BlueprintCallable, Category = "Combat")
    FString GetReport() const;
    /** Breaks the next working part of a kind: 0 engine, 1 radar, 2 launcher, 3 turret. */
    UFUNCTION(BlueprintCallable, Category = "Combat")
    bool BreakPart(int32 Kind);

protected:
    virtual void BeginPlay() override;

private:
    // Constructor only. Places and sizes are metres: X ahead, Y right, Z up.
    UStaticMeshComponent* AddMesh(USceneComponent* Parent, UStaticMesh* Shape, const FVector& Place, const FVector& Size, double Yaw);
    void AddHull(const FVector& Place, const FVector& Size, double Yaw);
    FSkyBossPart& AddPart(ESkyBossPart Kind, const FVector& Place, int32 Side, float HitRadius);
    void AddEngine(const FVector& Place, int32 Side);
    void AddLauncher(const FVector& Place, int32 Side);
    void AddTurret(const FVector& Place, int32 Side);

    /** Chooses a place below the clouds ahead of the player. */
    void Arrive();
    /** A heading that keeps out of storm clouds and near the player. */
    double ChooseCourse() const;
    void Fly(float DeltaTime);
    void Sink(float DeltaTime);
    void UpdateSalvo(float DeltaTime);
    void UpdateTurrets(float DeltaTime);
    void UpdateFire(float DeltaTime);
    void OnPartDown(int32 Index);
    USkyCombatantComponent* GetFoe() const;

    UPROPERTY()
    TArray<TObjectPtr<UStaticMeshComponent>> Hull;

    UPROPERTY()
    TArray<FSkyBossPart> Parts;

    int32 MeshCount = 0;

    UPROPERTY()
    TObjectPtr<UStaticMesh> Cube;
    UPROPERTY()
    TObjectPtr<UStaticMesh> Sphere;

    UPROPERTY(Transient)
    TObjectPtr<ASkyBattlefield> Battlefield;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInterface> BrokenMaterial;

    FVector Motion = FVector::ZeroVector;
    double Course = 0.0;
    float NextCourse = 0.f;
    float TurnSpeed = 0.f;
    float Age = 0.f;
    bool bRisen = false;

    float Charge = 0.f;
    float SalvoWait = 0.f;
    /** Missiles of the salvo under way still to be fired, and seconds to the next one. */
    int32 SalvoLeft = 0;
    float SalvoTimer = 0.f;
    int32 NextLauncher = 0;
    int32 SalvosFired = 0;
    int32 TurretShots = 0;
    /** Another turret begins each time, so that they take turns. */
    int32 FirstTurret = 0;

    FString News;
    float NewsTime = 0.f;
    float SmokeTimer = 0.f;
    float BlastTimer = 0.f;
    /** Seconds since the last engine broke; negative before. */
    float DyingTime = -1.f;
};
