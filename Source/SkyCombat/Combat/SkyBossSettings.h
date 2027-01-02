// Strength of the boss. Edit under Project Settings > Game > Sky Boss; saved in Config/DefaultGame.ini.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "SkyBossSettings.generated.h"

/** What it takes to break a part: this many bullets or this many missiles, or a mixture. */
USTRUCT(BlueprintType)
struct FSkyPartStrength
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Part", meta = (ClampMin = "1"))
    int32 Bullets = 15;

    UPROPERTY(EditAnywhere, Category = "Part", meta = (ClampMin = "1"))
    int32 Missiles = 1;
};

UCLASS(BlueprintType, Config = Game, DefaultConfig, meta = (DisplayName = "Sky Boss"))
class SKYCOMBAT_API USkyBossSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    virtual FName GetCategoryName() const override { return TEXT("Game"); }

    // --- Flight ---

    /** m/s */
    UPROPERTY(Config, EditAnywhere, Category = "Flight", meta = (ClampMin = "0", ClampMax = "300"))
    float Speed = 83.f;

    /** deg/s */
    UPROPERTY(Config, EditAnywhere, Category = "Flight", meta = (ClampMin = "0", ClampMax = "20"))
    float TurnRate = 3.f;

    /** Height (m), and how much of it each lost engine costs. */
    UPROPERTY(Config, EditAnywhere, Category = "Flight", meta = (ClampMin = "500", ClampMax = "6000"))
    float Altitude = 2500.f;

    UPROPERTY(Config, EditAnywhere, Category = "Flight", meta = (ClampMin = "0", ClampMax = "1000"))
    float SinkPerEngine = 150.f;

    /** How far from the player it rises out of the clouds (m). */
    UPROPERTY(Config, EditAnywhere, Category = "Flight", meta = (ClampMin = "1000", ClampMax = "10000"))
    float StartDistance = 3000.f;

    // --- Parts ---

    UPROPERTY(Config, EditAnywhere, Category = "Parts")
    FSkyPartStrength Radar = { 25, 2 };

    UPROPERTY(Config, EditAnywhere, Category = "Parts")
    FSkyPartStrength Launcher = { 15, 1 };

    UPROPERTY(Config, EditAnywhere, Category = "Parts")
    FSkyPartStrength Turret = { 15, 1 };

    UPROPERTY(Config, EditAnywhere, Category = "Parts")
    FSkyPartStrength Engine = { 40, 2 };

    // --- Attacks ---

    /** Seconds after appearing during which it does not shoot. */
    UPROPERTY(Config, EditAnywhere, Category = "Attack", meta = (ClampMin = "0"))
    float PeaceTime = 12.f;

    /** Seconds from one salvo to the next warning; the second value counts once two engines or fewer are left. */
    UPROPERTY(Config, EditAnywhere, Category = "Salvo", meta = (ClampMin = "0"))
    float SalvoPause = 18.f;

    UPROPERTY(Config, EditAnywhere, Category = "Salvo", meta = (ClampMin = "0"))
    float AngrySalvoPause = 11.f;

    /** Seconds of warning, during which the player has to stay in view; multiplied without the radar. */
    UPROPERTY(Config, EditAnywhere, Category = "Salvo", meta = (ClampMin = "0.1"))
    float SalvoWarning = 3.f;

    UPROPERTY(Config, EditAnywhere, Category = "Salvo", meta = (ClampMin = "1"))
    float WarningWithoutRadar = 2.f;

    UPROPERTY(Config, EditAnywhere, Category = "Salvo", meta = (ClampMin = "0", ClampMax = "8"))
    int32 MissilesPerLauncher = 2;

    /** m */
    UPROPERTY(Config, EditAnywhere, Category = "Salvo", meta = (ClampMin = "0"))
    float SalvoRange = 3500.f;

    /** m */
    UPROPERTY(Config, EditAnywhere, Category = "Turrets", meta = (ClampMin = "0", ClampMax = "1800"))
    float TurretRange = 900.f;

    /** How many fire at the same time. On the way in most of them see the player, and all together would be too much. */
    UPROPERTY(Config, EditAnywhere, Category = "Turrets", meta = (ClampMin = "0", ClampMax = "6"))
    int32 MostTurretsFiring = 2;

    /** Scatter (deg), even over the whole cone. */
    UPROPERTY(Config, EditAnywhere, Category = "Turrets", meta = (ClampMin = "0", ClampMax = "20"))
    float TurretSpread = 6.f;

    /** How fast they turn (deg/s). Flying past quickly and close outruns them. */
    UPROPERTY(Config, EditAnywhere, Category = "Turrets", meta = (ClampMin = "1"))
    float TurretTurnRate = 35.f;

    UPROPERTY(Config, EditAnywhere, Category = "Turrets", meta = (ClampMin = "1", ClampMax = "30"))
    float TurretBulletsPerSecond = 8.f;

    UPROPERTY(Config, EditAnywhere, Category = "Turrets", meta = (ClampMin = "0"))
    float TurretBurstTime = 0.6f;

    UPROPERTY(Config, EditAnywhere, Category = "Turrets", meta = (ClampMin = "0"))
    float TurretPauseTime = 3.5f;

    /** Seconds from the last engine until the results, to watch it go down. */
    UPROPERTY(Config, EditAnywhere, Category = "End", meta = (ClampMin = "0"))
    float WinDelay = 7.f;
};
