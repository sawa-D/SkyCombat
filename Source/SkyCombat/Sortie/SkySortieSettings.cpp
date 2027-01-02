#include "SkySortieSettings.h"

USkySortieSettings::USkySortieSettings()
{
    auto Wait = [this](const TCHAR* Message, const TCHAR* Objective)
    {
        FSkySortieStage& Stage = Stages.AddDefaulted_GetRef();
        Stage.Message = Message;
        Stage.Objective = Objective;
    };
    auto Fight = [this](const TCHAR* Message, const TCHAR* Objective, int32 Enemies) -> FSkySortieStage&
    {
        FSkySortieStage& Stage = Stages.AddDefaulted_GetRef();
        Stage.Kind = ESkyStageKind::Fight;
        Stage.Message = Message;
        Stage.Objective = Objective;
        Stage.Enemies = Enemies;
        return Stage;
    };

    Wait(TEXT("SORTIE START"), TEXT("敵機を警戒せよ"));
    FSkySortieStage& First = Fight(TEXT("敵機発見"), TEXT("敵機を撃墜せよ"), 1);
    First.NearestStart = 1300.f;
    First.FarthestStart = 1900.f;
    First.bInView = true;
    First.PeaceTime = 9.f;
    Wait(TEXT("敵編隊接近"), TEXT("編隊戦に備えよ"));
    FSkySortieStage& Formation = Fight(TEXT("編隊戦"), TEXT("敵編隊を撃墜せよ"), 2);
    Formation.Together = 2;
    // Two guns at once would be too much, so they aim worse; more missiles instead, which cloud helps against.
    Formation.Skill.AimAssist = 0.f;
    Formation.Skill.MissileInterval = 7.f;
    Wait(TEXT("強敵接近"), TEXT("決戦に備えよ"));
    FSkySortieStage& Boss = Stages.AddDefaulted_GetRef();
    Boss.Kind = ESkyStageKind::Boss;
    Boss.Message = TEXT("巨大兵器 出現");
    Boss.Objective = TEXT("エンジンをすべて破壊せよ");
}
