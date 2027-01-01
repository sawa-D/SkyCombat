// The course of a sortie and how it is judged. Edit under Project Settings > Game > Sky Sortie; saved in Config/DefaultGame.ini.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "SkySortieSettings.generated.h"

UENUM()
enum class ESkyStageKind : uint8
{
    /** Nobody about; goes on after some seconds. */
    Wait,
    /** Enemies come one after another; goes on when all are shot down. */
    Fight,
};

USTRUCT()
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
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Sky Sortie"))
class SKYCOMBAT_API USkySortieSettings : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    USkySortieSettings();

    virtual FName GetCategoryName() const override { return TEXT("Game"); }

    /** What happens, from top to bottom. The sortie is won at the end of the last one. Changes count from the next sortie on. */
    UPROPERTY(Config, EditAnywhere, Category = "Course", meta = (TitleProperty = "{Kind}: {Message}"))
    TArray<FSkySortieStage> Stages;

    /** Seconds from shooting one down until the next of the same stage appears. */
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
