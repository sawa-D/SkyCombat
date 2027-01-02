// Checks by ear-like measurements that the enemy's engine tells where it is. Also saves what it sounds like to Saved/SoundTest.

#include "SkyCockpitAudio.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Audio.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSkyEnemyEngineSoundTest, "SkyCombat.Sound.EnemyEngine", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FSkyEnemyEngineSoundTest::RunTest(const FString& Parameters)
{
    constexpr int32 Rate = 48000, Block = 1024;
    struct FHeard
    {
        float Left = 0.f, Right = 0.f;
        /** Share of fast changes: higher is brighter. */
        float Bright = 0.f;
        TArray<float> Samples;
    };
    // Renders a second and a half with the enemy standing at an offset (m) from the listener, and measures the last second.
    auto Listen = [&](const FVector& Meters, float Muffle, float Speed, bool bEnemy, float ClosingSpeed = 0.f, const FVector* Second = nullptr)
    {
        USkyCockpitAudio* Audio = NewObject<USkyCockpitAudio>();
        int32 SampleRate = Rate;
        Audio->Init(SampleRate);
        Audio->Speed = Speed;
        Audio->Throttle = Speed;
        if (bEnemy)
        {
            Audio->SetEnemy(FSkyJetCue::Make(Meters * 100.0, -Meters.GetSafeNormal() * ClosingSpeed * 100.0, 0.7f, Muffle));
        }
        if (Second)
        {
            Audio->SetEnemy(FSkyJetCue::Make(*Second * 100.0, FVector::ZeroVector, 0.7f, Muffle), 1);
        }
        FHeard Heard;
        Heard.Samples.SetNumZeroed(Block * 2 * 70);
        for (int32 At = 0; At < Heard.Samples.Num(); At += Block * 2)
        {
            Audio->OnGenerateAudio(Heard.Samples.GetData() + At, Block * 2);
        }
        double L = 0.0, R = 0.0, Change = 0.0;
        const int32 From = Rate, Frames = Heard.Samples.Num() / 2;
        for (int32 Frame = From; Frame < Frames; ++Frame)
        {
            const float A = Heard.Samples[Frame * 2], B = Heard.Samples[Frame * 2 + 1];
            L += A * A;
            R += B * B;
            Change += FMath::Square(A - Heard.Samples[Frame * 2 - 2]) + FMath::Square(B - Heard.Samples[Frame * 2 - 1]);
        }
        Heard.Left = FMath::Sqrt(L / (Frames - From));
        Heard.Right = FMath::Sqrt(R / (Frames - From));
        Heard.Bright = FMath::Sqrt(Change / FMath::Max(L + R, 1e-12));
        return Heard;
    };
    auto Report = [&](const TCHAR* Name, const FHeard& Heard)
    {
        AddInfo(FString::Printf(TEXT("%s: left %.4f right %.4f bright %.3f"), Name, Heard.Left, Heard.Right, Heard.Bright));
    };

    const FHeard Quiet = Listen(FVector::ZeroVector, 0.f, 0.15f, false);
    const FHeard Fast = Listen(FVector::ZeroVector, 0.f, 0.8f, false);
    const FHeard Left = Listen(FVector(0, -600, 0), 0.f, 0.15f, true);
    const FHeard Right = Listen(FVector(0, 600, 0), 0.f, 0.15f, true);
    const FHeard Ahead = Listen(FVector(600, 0, 0), 0.f, 0.15f, true);
    const FHeard Behind = Listen(FVector(-600, 0, 0), 0.f, 0.15f, true);
    const FHeard Far = Listen(FVector(0, 1500, 0), 0.f, 0.15f, true);
    const FHeard Gone = Listen(FVector(0, 4000, 0), 0.f, 0.15f, true);
    const FHeard Cloud = Listen(FVector(0, 600, 0), 1.f, 0.15f, true);
    const FHeard FastRight = Listen(FVector(0, 600, 0), 0.f, 0.8f, true);
    const FVector OtherSide(0, 600, 0);
    const FHeard Both = Listen(FVector(0, -600, 0), 0.f, 0.15f, true, 0.f, &OtherSide);
    Report(TEXT("no enemy, slow"), Quiet);
    Report(TEXT("no enemy, fast"), Fast);
    Report(TEXT("left 600 m"), Left);
    Report(TEXT("right 600 m"), Right);
    Report(TEXT("ahead 600 m"), Ahead);
    Report(TEXT("behind 600 m"), Behind);
    Report(TEXT("right 1500 m"), Far);
    Report(TEXT("right 4000 m"), Gone);
    Report(TEXT("right 600 m in cloud"), Cloud);
    Report(TEXT("right 600 m, fast"), FastRight);

    TestTrue(TEXT("No enemy sounds the same in both ears"), FMath::IsNearlyEqual(Quiet.Left, Quiet.Right, 1e-5f));
    TestTrue(TEXT("Left is heard on the left"), Left.Left > Left.Right * 1.4f);
    TestTrue(TEXT("Right is heard on the right"), Right.Right > Right.Left * 1.4f);
    TestTrue(TEXT("Ahead is in the middle"), FMath::IsNearlyEqual(Ahead.Left, Ahead.Right, Ahead.Left * 0.02f));
    TestTrue(TEXT("Behind is duller than ahead"), Behind.Bright < Ahead.Bright * 0.8f);
    TestTrue(TEXT("One on each side is heard on both"), Both.Left > Left.Right * 1.4f && Both.Right > Right.Left * 1.4f);
    TestTrue(TEXT("Farther is quieter"), Far.Right < Right.Right * 0.85f);
    TestTrue(TEXT("Beyond earshot is silent"), FMath::IsNearlyEqual(Gone.Right, Quiet.Right, Quiet.Right * 0.01f));
    TestTrue(TEXT("Cloud muffles"), Cloud.Right < Right.Right * 0.85f);
    TestTrue(TEXT("Still heard on its side at speed"), FastRight.Right > FastRight.Left * 1.12f);
    TestTrue(TEXT("Closing in raises the pitch"), FSkyJetCue::Make(FVector(1e5, 0, 0), FVector(-3e4, 0, 0), 0.5f, 0.f).Pitch > 1.1f);

    // One slow circle around the listener, from ahead over the right, then a close pass from ahead to behind.
    USkyCockpitAudio* Audio = NewObject<USkyCockpitAudio>();
    int32 SampleRate = Rate;
    Audio->Init(SampleRate);
    Audio->Speed = 0.3f;
    Audio->Throttle = 0.4f;
    TArray<int16> Wave;
    TArray<float> Buffer;
    Buffer.SetNumZeroed(Block * 2);
    for (double Time = 0.0; Time < 20.0; Time += double(Block) / Rate)
    {
        const double Turn = Time / 12.0 * UE_DOUBLE_TWO_PI;
        const bool bPass = Time > 12.0;
        const FVector Offset = bPass ? FVector((16.0 - Time) * 25000.0, 6000.0, 0.0) : FVector(FMath::Cos(Turn), FMath::Sin(Turn), 0.0) * 60000.0;
        Audio->SetEnemy(FSkyJetCue::Make(Offset, bPass ? FVector(-25000.0, 0.0, 0.0) : FVector::ZeroVector, 0.7f, 0.f));
        Audio->OnGenerateAudio(Buffer.GetData(), Buffer.Num());
        for (const float Value : Buffer)
        {
            Wave.Add(int16(FMath::Clamp(Value, -1.f, 1.f) * 32767.f));
        }
    }
    TArray<uint8> File;
    SerializeWaveFile(File, reinterpret_cast<const uint8*>(Wave.GetData()), Wave.Num() * sizeof(int16), 2, Rate);
    const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SoundTest/EnemyEngine.wav"));
    TestTrue(TEXT("Saved a recording"), FFileHelper::SaveArrayToFile(File, *Path));
    return true;
}

#endif
