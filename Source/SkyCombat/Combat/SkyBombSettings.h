// The player's bomb. Edit under Project Settings > Game > Sky Bomb; saved in Config/DefaultGame.ini.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "SkyBombSettings.generated.h"

UCLASS(BlueprintType, Config = Game, DefaultConfig, meta = (DisplayName = "Sky Bomb"))
class SKYCOMBAT_API USkyBombSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    virtual FName GetCategoryName() const override { return TEXT("Game"); }

    /** Bombs for a whole sortie. */
    UPROPERTY(Config, EditAnywhere, Category = "Bomb", meta = (ClampMin = "0", ClampMax = "50"))
    int32 Count = 4;

    /** Seconds between two bombs. */
    UPROPERTY(Config, EditAnywhere, Category = "Bomb", meta = (ClampMin = "0", ClampMax = "30"))
    float Reload = 1.5f;

    /** m/s, reached soon after the launch. A missile flies at 620. */
    UPROPERTY(Config, EditAnywhere, Category = "Bomb", meta = (ClampMin = "50", ClampMax = "1000"))
    float Speed = 560.f;

    /** How hard it is pulled down (m/s2). More than in reality, where it would hardly show in so short a time. */
    UPROPERTY(Config, EditAnywhere, Category = "Bomb", meta = (ClampMin = "0", ClampMax = "200"))
    float Gravity = 35.f;

    /** Seconds until it goes off by itself. */
    UPROPERTY(Config, EditAnywhere, Category = "Bomb", meta = (ClampMin = "0.2", ClampMax = "10"))
    float Fuse = 3.f;

    /** Everything hostile within this diameter (m) is hit. */
    UPROPERTY(Config, EditAnywhere, Category = "Blast", meta = (ClampMin = "10", ClampMax = "3000"))
    float DamageDiameter = 250.f;

    /** Does as much damage as this many missiles. */
    UPROPERTY(Config, EditAnywhere, Category = "Blast", meta = (ClampMin = "0", ClampMax = "20"))
    float DamageInMissiles = 2.f;

    /** Diameter (m) of the hole it blows into the clouds. */
    UPROPERTY(Config, EditAnywhere, Category = "Blast", meta = (ClampMin = "0", ClampMax = "5000"))
    float CloudDiameter = 1750.f;
};
