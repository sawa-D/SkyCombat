// The course of a sortie and how it is judged. Edit under Project Settings > Game > Sky Sortie; saved in Config/DefaultGame.ini.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "SkySortieSettings.generated.h"

UENUM(BlueprintType)
enum class ESkyStageKind : uint8
{
    /** Nobody about; goes on after some seconds. */
    Wait,
    /** Enemies come, alone or in groups; goes on when all are shot down. */
    Fight,
    /** The boss; goes on when all its engines are broken. Its strength is under Project Settings > Game > Sky Boss. */
    Boss,
};

/** How dangerous the enemies of a stage are, and how hard to hit. */
USTRUCT(BlueprintType)
struct FSkyEnemySkill
{
    GENERATED_BODY()

    /**
     * Bullets bend to the right spot when the nose is within this angle (deg) of it. With 0 they only go where the nose points.
     */
    UPROPERTY(EditAnywhere, Category = "Skill", meta = (ClampMin = "0", ClampMax = "10"))
    float AimAssist = 2.5f;

    /** Fires the gun from this distance on (m). */
    UPROPERTY(EditAnywhere, Category = "Skill", meta = (ClampMin = "0", ClampMax = "3000"))
    float GunRange = 1100.f;

    /** Scatter of the gun (deg). Makes little difference, because a single hit of a burst already breaks something. */
    UPROPERTY(EditAnywhere, Category = "Skill", meta = (ClampMin = "0", ClampMax = "10"))
    float GunSpread = 0.6f;

    /** Fires the gun once its nose is within this angle (deg) of the right spot. */
    UPROPERTY(EditAnywhere, Category = "Skill", meta = (ClampMin = "0.1", ClampMax = "20"))
    float FireAngle = 3.f;

    /** Seconds of each burst of the gun, and of the pause after it. */
    UPROPERTY(EditAnywhere, Category = "Skill", meta = (ClampMin = "0"))
    float BurstTime = 0.7f;

    UPROPERTY(EditAnywhere, Category = "Skill", meta = (ClampMin = "0"))
    float PauseTime = 1.2f;

    /** Seconds it needs to lock on. */
    UPROPERTY(EditAnywhere, Category = "Skill", meta = (ClampMin = "0.1"))
    float LockTime = 1.5f;

    /** Seconds between the missiles of one enemy. */
    UPROPERTY(EditAnywhere, Category = "Skill", meta = (ClampMin = "0"))
    float MissileInterval = 9.f;

    /** Chance of running for a cloud when attacked; otherwise it turns hard. */
    UPROPERTY(EditAnywhere, Category = "Skill", meta = (ClampMin = "0", ClampMax = "1"))
    float CloudChance = 0.45f;

    /** Chance of braking hard when turning, so that a pursuer close behind flies past. */
    UPROPERTY(EditAnywhere, Category = "Skill", meta = (ClampMin = "0", ClampMax = "1"))
    float BrakeChance = 0.35f;
};

USTRUCT(BlueprintType)
struct FSkySortieStage
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, Category = "Stage")
    ESkyStageKind Kind = ESkyStageKind::Wait;

    /** Shown large for a moment when the stage begins. */
    UPROPERTY(EditAnywhere, Category = "Stage")
    FString Message;

    /** Shown small in the corner all through the stage. */
    UPROPERTY(EditAnywhere, Category = "Stage")
    FString Objective;

    /** How long the wait is (s). */
    UPROPERTY(EditAnywhere, Category = "Stage", meta = (ClampMin = "0", EditCondition = "Kind == ESkyStageKind::Wait", EditConditionHides))
    float Seconds = 5.f;

    /** How many have to be shot down. */
    UPROPERTY(EditAnywhere, Category = "Stage", meta = (ClampMin = "1", ClampMax = "50", EditCondition = "Kind == ESkyStageKind::Fight", EditConditionHides))
    int32 Enemies = 1;

    /** How many of them come at the same time. The next group comes when all of the last are down. */
    UPROPERTY(EditAnywhere, Category = "Stage", meta = (ClampMin = "1", ClampMax = "4", EditCondition = "Kind == ESkyStageKind::Fight", EditConditionHides))
    int32 Together = 1;

    /** How far from the player they appear (m). */
    UPROPERTY(EditAnywhere, Category = "Stage", meta = (ClampMin = "500", ClampMax = "10000", EditCondition = "Kind == ESkyStageKind::Fight", EditConditionHides))
    float NearestStart = 2600.f;

    UPROPERTY(EditAnywhere, Category = "Stage", meta = (ClampMin = "500", ClampMax = "10000", EditCondition = "Kind == ESkyStageKind::Fight", EditConditionHides))
    float FarthestStart = 3800.f;

    /** Appears in plain view ahead and flies away from the player, as an invitation to give chase. Otherwise comes from anywhere in front. */
    UPROPERTY(EditAnywhere, Category = "Stage", meta = (EditCondition = "Kind == ESkyStageKind::Fight", EditConditionHides))
    bool bInView = false;

    /** Seconds after appearing during which an enemy does not shoot. */
    UPROPERTY(EditAnywhere, Category = "Stage", meta = (ClampMin = "0", EditCondition = "Kind == ESkyStageKind::Fight", EditConditionHides))
    float PeaceTime = 5.f;

    UPROPERTY(EditAnywhere, Category = "Stage", meta = (EditCondition = "Kind == ESkyStageKind::Fight", EditConditionHides))
    FSkyEnemySkill Skill;
};

UCLASS(BlueprintType, Config = Game, DefaultConfig, meta = (DisplayName = "Sky Sortie"))
class SKYCOMBAT_API USkySortieSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    USkySortieSettings();

    virtual FName GetCategoryName() const override { return TEXT("Game"); }

    /** What happens, from top to bottom. The sortie is won at the end of the last one. Changes count from the next sortie on. */
    UPROPERTY(Config, EditAnywhere, Category = "Course", meta = (TitleProperty = "{Kind}: {Message}"))
    TArray<FSkySortieStage> Stages;

    /** Seconds from shooting down the last of a group until the next group of the same stage appears. */
    UPROPERTY(Config, EditAnywhere, Category = "Course", meta = (ClampMin = "0"))
    float NextEnemyDelay = 4.f;

    /** Seconds from the last kill, or from being destroyed, until the results are shown. */
    UPROPERTY(Config, EditAnywhere, Category = "Course", meta = (ClampMin = "0"))
    float WinDelay = 4.f;

    UPROPERTY(Config, EditAnywhere, Category = "Course", meta = (ClampMin = "0"))
    float LossDelay = 4.f;

    /** How long the large message stays (s). */
    UPROPERTY(Config, EditAnywhere, Category = "Display", meta = (ClampMin = "0"))
    float MessageTime = 3.f;

    /** Seconds after the results appear during which nothing can be chosen, so that a button still held from the fight does no harm. */
    UPROPERTY(Config, EditAnywhere, Category = "Display", meta = (ClampMin = "0"))
    float MenuGuardTime = 0.8f;

    /** Won with at most this many things broken: S. */
    UPROPERTY(Config, EditAnywhere, Category = "Rank", meta = (ClampMin = "0"))
    int32 MostBreaksForS = 1;

    /** Won with at most this many things broken: A. With more it is B, and C when destroyed. */
    UPROPERTY(Config, EditAnywhere, Category = "Rank", meta = (ClampMin = "0"))
    int32 MostBreaksForA = 3;
};
