// Player aircraft: first-person camera with free look, flown by USkyFlightMovementComponent.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "../Combat/SkyPilot.h"
#include "SkyCockpitDamage.h"
#include "SkyFlightPawn.generated.h"

class UCameraComponent;
class APlayerController;
class UInputAction;
class UInputMappingContext;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPostProcessComponent;
class ASkyBattlefield;
class ASkyCloudscape;
class USkyCockpitAudio;
struct FSkyJetCue;
class USkyCombatantComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USkyFlightMovementComponent;
class USphereComponent;

UCLASS()
class SKYCOMBAT_API ASkyFlightPawn : public APawn
{
    GENERATED_BODY()

public:
    ASkyFlightPawn();

    virtual void Tick(float DeltaTime) override;
    virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
    virtual void NotifyControllerChanged() override;
    virtual void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp, bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;
    virtual UPawnMovementComponent* GetMovementComponent() const override;

    /** Free-look sensitivity with the mouse. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look", meta = (ClampMin = "0"))
    float MouseLookSensitivity = 1.f;

    /** How far (deg) the view can turn away from the nose, left or right. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look", meta = (ClampMin = "0", ClampMax = "180"))
    float MaxLookYaw = 170.f;

    /** How quickly the view returns to the nose after pressing recenter, per second. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Look", meta = (ClampMin = "0.1"))
    float RecenterSpeed = 8.f;

    /** Ice on the aircraft, 0 (clean) to 1 (fully iced). */
    float GetIce() const;

    /** Brought down by the sea rather than by the enemy. */
    bool HasCrashed() const { return bCrashed; }

    USkyCombatantComponent* GetCombatant() const { return Combatant; }
    const ASkyBattlefield* GetBattlefield() const { return Battlefield; }

    /**
     * Half the width of the picture at distance 1. Taken from the real projection, because on screens that are not 16:9
     * the engine keeps the height and changes the horizontal field of view.
     */
    static double GetTanHalfFov(const APlayerController* Player);

    /** Back to the start with everything restored. */
    UFUNCTION(BlueprintCallable, Category = "Combat")
    void StartOver();

    UFUNCTION(BlueprintCallable, Category = "Combat")
    bool IsShotDown() const;

    // For test scripts.
    UFUNCTION(BlueprintCallable, Category = "Combat")
    int32 GetBreaks() const { return CockpitDamage.GetBreaks(); }
    UFUNCTION(BlueprintCallable, Category = "Combat")
    int32 GetMissilesLeft() const;

    /** For test scripts. */
    UFUNCTION(BlueprintCallable, Category = "Combat")
    bool DropBomb();
    UFUNCTION(BlueprintCallable, Category = "Combat")
    int32 GetBulletsLeft() const;
    /** Deep enough to be hidden. */
    UFUNCTION(BlueprintCallable, Category = "Combat")
    bool IsInCloud() const;

    /** State of the fight in one line, for test scripts. */
    UFUNCTION(BlueprintCallable, Category = "Combat")
    FString GetCombatReport() const;

    const FSkyCockpitDamage& GetCockpitDamage() const { return CockpitDamage; }

    /** Whether the player can tell where an enemy is: on a working monitor and not behind cloud, or on the radar. */
    bool KnowsLocation(const USkyCombatantComponent& Enemy) const;

    /** No cloud hides this enemy. */
    bool Sees(const USkyCombatantComponent& Enemy) const;

    /** An enemy, not necessarily the one aimed at, is about to have a lock. */
    bool IsBeingLocked() const;

    /** Aims at the next enemy, and stays with it for a while. */
    UFUNCTION(BlueprintCallable, Category = "Combat")
    void SwitchTarget();

    /** The monitor showing this place is dark. */
    bool IsBehindDarkMonitor(const FVector& Location) const;

    /** A bullet from the given direction (deg, 0 is ahead, 90 right), for testing. */
    UFUNCTION(BlueprintCallable, Category = "Combat")
    void TestHit(float Bearing, float Elevation);

    /** Fades from 1 to 0 after being hit. */
    float GetHitFlash() const { return HitFlash; }

    /** The level's clouds, or null. */
    const ASkyCloudscape* GetCloudscape() const { return Cloudscape; }

protected:
    virtual void BeginPlay() override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<USphereComponent> Collision;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<UCameraComponent> Camera;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<USkyFlightMovementComponent> FlightMovement;

    /** Two sticks and a small console, fixed to the aircraft so head motion is visible against it. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<USceneComponent> Cockpit;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<USkyCombatantComponent> Combatant;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<USkyCockpitAudio> Audio;

    /** Draws the monitor seams and the frost over the outside view. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<UPostProcessComponent> Monitors;

    /** Made by Tools/build_sky_materials.py. */
    UPROPERTY(EditAnywhere, Category = "Components")
    TSoftObjectPtr<UMaterialInterface> MonitorBase;

    /** Made by Tools/blender/build_models.py and Tools/import_models.py. */
    UPROPERTY(EditAnywhere, Category = "Components")
    TSoftObjectPtr<UStaticMesh> StickModel;

    UPROPERTY(EditAnywhere, Category = "Components")
    TSoftObjectPtr<UStaticMesh> StickBaseModel;

    UPROPERTY(EditAnywhere, Category = "Components")
    TSoftObjectPtr<UStaticMesh> ConsoleModel;

    /** Throttle on the left, stick on the right. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TArray<TObjectPtr<UStaticMeshComponent>> Sticks;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TArray<TObjectPtr<UStaticMeshComponent>> StickBases;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
    TObjectPtr<UStaticMeshComponent> Console;

private:
    /** Constructor only; the models are loaded in BeginPlay. */
    void CreateCockpit();
    UStaticMeshComponent* CreateCockpitPart(const TCHAR* Name, const FVector& Location, bool bMirrored);

    /** Moves the sticks with the controls. */
    void UpdateSticks(float DeltaTime);

    /** Creates the input actions and key mappings once. All key assignments live here. */
    void EnsureInputCreated();

    void UpdateLook(float DeltaTime);

    /** Eases the head toward where the current turn, G and acceleration push it. */
    void UpdateHeadMotion(float DeltaTime);

    /** Updates vibration, field of view and edge darkening from speed and turn load. */
    void UpdateSpeedFeel(float DeltaTime);

    /** Trigger, missiles, being hit and being shot down. */
    void UpdateCombat(float DeltaTime);

    void UpdateAudio();
    FSkyJetCue Hear(const USkyCombatantComponent& Enemy) const;

    /** Aims at the enemy nearest to the nose, unless busy with one or told otherwise. */
    void UpdateTarget(float DeltaTime);
    /** How far (deg) an enemy is from the nose; more when its place is unknown. */
    double GetTargetCost(const USkyCombatantComponent& Enemy) const;
    /** The same among the parts of a boss: from one in view to the next further out from the nose, and back to the first. */
    void SwitchPart(const TArrayView<USkyCombatantComponent*>& Enemies);

    /** Wets the monitors deep inside cloud and dries them outside. */
    void UpdateWater(float DeltaTime);

    /** Tells the monitor material where the player looks, so that the seams stay fixed to the aircraft. */
    void UpdateMonitors();

    /** Combines free look, head motion and vibration into the camera transform. */
    void ApplyCamera();

    float GetInputValue(const UInputAction* Action) const;

    UPROPERTY(Transient)
    TObjectPtr<UInputMappingContext> FlightMapping;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> PitchAction;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> RollAction;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> YawAction;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> TurnAction;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> ThrottleAction;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> BrakeAction;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> MouseLookYawAction;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> MouseLookPitchAction;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> RecenterAction;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> FireAction;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> MissileAction;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> BombAction;

    /** Held: the view follows the enemy. */
    UPROPERTY(Transient)
    TObjectPtr<UInputAction> TrackAction;

    UPROPERTY(Transient)
    TObjectPtr<UInputAction> SwitchAction;

    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> MonitorMaterial;

    UPROPERTY(Transient)
    TObjectPtr<ASkyBattlefield> Battlefield;

    UPROPERTY(Transient)
    TObjectPtr<ASkyCloudscape> Cloudscape;

    /** Thickness of the cloud around the aircraft, 0-1. */
    float CloudDensity = 0.f;
    /** Water on the monitors, 0-1. */
    float Wetness = 0.f;

    void OnHit(const FVector& From, float Amount);
    void HitSea();

    FSkyCockpitDamage CockpitDamage;
    /** Where the last hit came from, in the aircraft's axes. */
    FVector HitDirection = FVector::ForwardVector;

    /** Position of the right stick, -1 to 1: X forward and back, Y to the side. */
    FVector2D StickPosition = FVector2D::ZeroVector;

    FTransform StartTransform;
    float HitFlash = 0.f;
    /** Touched something solid since the last frame. */
    bool bTouched = false;
    /** Lies in the sea, stopped, until starting over. */
    bool bStopped = false;
    bool bCrashed = false;
    bool bMissileHeld = false;
    bool bBombHeld = false;
    bool bSwitchHeld = false;
    /** Seconds during which the chosen target is kept whatever happens. */
    float KeepTargetTime = 0.f;
    /** Seconds another enemy has been the better target. */
    float BetterTargetTime = 0.f;
    /** Which enemy each engine sound belongs to. */
    TArray<TWeakObjectPtr<USkyCombatantComponent>> Heard;
    bool bTracking = false;
    int32 HitsSeen = 0;
    int32 MissilesSeen = 0;
    int32 BombsSeen = 0;
    int32 ExplosionsSeen = 0;
    /** 1 right after an explosion next to the aircraft. */
    float BlastShake = 0.f;

    /** Flies the player's aircraft when the console variable sky.Autopilot is on, for testing. */
    FSkyPilot Autopilot;

    /** View direction relative to the aircraft. */
    FRotator LookRotation = FRotator::ZeroRotator;
    bool bRecentering = false;

    /** Head motion at full strength; HeadMotionStrength is applied on output so 0 takes effect at once. */
    FVector HeadOffset = FVector::ZeroVector;
    float HeadLeadYaw = 0.f;

    /** Vibration, already scaled by ShakeStrength. */
    FVector ShakeOffset = FVector::ZeroVector;
    FRotator ShakeRotation = FRotator::ZeroRotator;
    float ShakeTime = 0.f;

    /** How far the streaks at the rim of the view have moved, in streak spacings. */
    float FlowTravel = 0.f;

    /** Edge darkening at full strength, 0-1. */
    float TurnVignette = 0.f;
};
