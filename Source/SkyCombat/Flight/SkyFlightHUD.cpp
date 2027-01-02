#include "SkyFlightHUD.h"

#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "CanvasTypes.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "RenderUtils.h"
#include "../Combat/SkyBattlefield.h"
#include "../Combat/SkyBombSettings.h"
#include "../Combat/SkyBoss.h"
#include "../Combat/SkyCombatantComponent.h"
#include "../Sky/SkyCloudscape.h"
#include "../Sortie/SkyPlayerController.h"
#include "../Sortie/SkySortie.h"
#include "SkyCombatGameMode.h"
#include "SkyFlightMovementComponent.h"
#include "SkyFlightPawn.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    // All sizes are pixels on a 1080-high screen.
    const FLinearColor HudGreen(FColor(51, 245, 140));
    const FLinearColor HudOrange(FColor(255, 160, 40));
    const FLinearColor HudRed(FColor(255, 60, 45));
    const FLinearColor RadarBack(0.005f, 0.02f, 0.03f, 0.6f);
    const FLinearColor RadarCloud(0.35f, 0.65f, 0.8f, 0.45f);
    constexpr float RadarRadius = 72.f;
    constexpr float RadarFromBottom = 146.f;
    /** Radar range (cm), samples across it, and seconds between refreshes. */
    constexpr double RadarRange = 400000.0;
    constexpr int32 RadarSamples = 41;
    constexpr double RadarInterval = 0.2;
    constexpr float ReadoutOffsetX = 300.f;
    constexpr float ReticleRadius = 11.f;
    constexpr float ReticleTick = 20.f;
    constexpr float HorizonGap = 75.f;
    constexpr float HorizonLength = 160.f;
    constexpr float HorizonEndTick = 10.f;
    /** The horizon line stops this far from the reticle, so up and down stay readable at steep angles. */
    constexpr float HorizonMaxDistance = 200.f;
    /** Title of the music: when it appears, and how long after that it starts to leave (s). */
    constexpr double CreditStart = 1.5;
    constexpr double CreditEnd = 7.5;
    constexpr float CreditSize = 19.f;
    /** Clear of the right stick. */
    constexpr float CreditFromBottom = 222.f;
    constexpr float CreditSlant = 0.22f;
    constexpr float OutlineWidth = 1.5f;
    constexpr float OutlineOpacity = 0.25f;

    void AddQuad(TArray<FCanvasUVTri>& Triangles, const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
    {
        FCanvasUVTri& First = Triangles.AddDefaulted_GetRef();
        First.V0_Pos = A;
        First.V1_Pos = B;
        First.V2_Pos = C;
        FCanvasUVTri& Second = Triangles.AddDefaulted_GetRef();
        Second.V0_Pos = A;
        Second.V1_Pos = C;
        Second.V2_Pos = D;
    }
}

ASkyFlightHUD::ASkyFlightHUD()
{
    static ConstructorHelpers::FObjectFinder<UFont> Font(TEXT("/Engine/EngineFonts/Roboto.Roboto"));
    HudFont = Font.Object;
    LineColor = HudGreen;
}

void ASkyFlightHUD::DrawHUD()
{
    Super::DrawHUD();

    const APawn* Pawn = GetOwningPawn();
    const USkyFlightMovementComponent* Movement = Pawn ? Cast<USkyFlightMovementComponent>(Pawn->GetMovementComponent()) : nullptr;
    if (!Canvas || !PlayerOwner || !PlayerOwner->PlayerCameraManager || !Movement)
    {
        return;
    }

    const float Scale = Canvas->ClipY / 1080.f;
    const float CenterX = Canvas->ClipX * 0.5f;
    const float CenterY = Canvas->ClipY * 0.5f;

    const ASkyCombatGameMode* Mode = GetWorld()->GetAuthGameMode<ASkyCombatGameMode>();
    const ASkySortie* Sortie = Mode ? Mode->GetSortie() : nullptr;
    ASkyPlayerController* Player = Cast<ASkyPlayerController>(PlayerOwner);
    const ESkyMenu Menu = Player ? Player->GetMenu() : ESkyMenu::None;
    MenuBoxes.Reset();
    ArrowBoxes.Reset();
    if (Menu != ESkyMenu::None)
    {
        // Without the flight display, which would show through.
        DrawMenu(*Player, Sortie, Scale);
        return;
    }

    const ASkyFlightPawn* FlightPawn = Cast<ASkyFlightPawn>(Pawn);
    DrawAttitude(*Pawn, Scale);

    // cm/s to km/h, and cm to m above world Z = 0.
    if (!FlightPawn || FlightPawn->GetCockpitDamage().Shows(ESkyInstrument::Sight))
    {
        DrawReadout(FMath::RoundToInt(Movement->Velocity.Size() * 0.036), TEXT("KM/H"), CenterX - ReadoutOffsetX * Scale, CenterY, true, Scale);
        DrawReadout(FMath::RoundToInt(Pawn->GetActorLocation().Z * 0.01), TEXT("M"), CenterX + ReadoutOffsetX * Scale, CenterY, false, Scale);
    }

    const FVector2D Radar(CenterX, Canvas->ClipY - RadarFromBottom * Scale);
    DrawRadar(*Pawn, Radar, Scale);
    if (FlightPawn)
    {
        DrawIceGauge(FlightPawn->GetIce(), CenterX - (RadarRadius + 32.f) * Scale, Radar.Y, Scale);
        DrawCombat(*FlightPawn, Radar, Scale);
    }
    DrawMusicCredit(Scale);
    if (Sortie)
    {
        DrawSortie(*Sortie, Scale);
    }
}

void ASkyFlightHUD::DrawSortie(const ASkySortie& Sortie, float Scale)
{
    const FSkySortieStage* Stage = Sortie.GetStage();
    if (!Stage)
    {
        return;
    }
    const float Left = 44.f * Scale;
    DrawTextAt(Stage->Objective, TEXT("Regular"), 20.f, Left, 38.f * Scale, false, Scale, HudGreen);
    if (const ASkyBoss* Boss = Sortie.GetBoss())
    {
        DrawTextAt(FString::Printf(TEXT("エンジン 残り %d"), Boss->CountParts(ESkyBossPart::Engine)), TEXT("Regular"), 20.f, Left, 66.f * Scale, false, Scale, HudGreen);
    }
    else if (Sortie.GetEnemiesLeft() > 0)
    {
        DrawTextAt(FString::Printf(TEXT("残り %d 機"), Sortie.GetEnemiesLeft()), TEXT("Regular"), 20.f, Left, 66.f * Scale, false, Scale, HudGreen);
    }

    const float Time = Sortie.GetStageTime();
    const float Stay = GetDefault<USkySortieSettings>()->MessageTime;
    const float Opacity = FMath::Min(FMath::Clamp(Time / 0.25f, 0.f, 1.f), FMath::Clamp((Stay - Time) / 0.5f, 0.f, 1.f));
    if (Opacity > 0.f && !Stage->Message.IsEmpty())
    {
        // Above the warnings and DESTROYED.
        DrawCentered(Stage->Message, 44.f, Canvas->ClipX * 0.5f, Canvas->ClipY * 0.15f, Scale, HudGreen.CopyWithNewOpacity(Opacity));
    }
}

void ASkyFlightHUD::DrawMenu(ASkyPlayerController& Player, const ASkySortie* Sortie, float Scale)
{
    TArray<FCanvasUVTri> Screen;
    AddQuad(Screen, FVector2D(0.0, 0.0), FVector2D(Canvas->ClipX, 0.0), FVector2D(Canvas->ClipX, Canvas->ClipY), FVector2D(0.0, Canvas->ClipY));
    // Darker behind the list of controls, which is a lot to read.
    DrawShape(Screen, FLinearColor(0.f, 0.008f, 0.015f, Player.GetMenu() == ESkyMenu::Controls ? 0.86f : 0.62f));

    const float CenterX = Canvas->ClipX * 0.5f;
    float Top = Canvas->ClipY * 0.44f;
    if (Player.GetMenu() == ESkyMenu::Result && Sortie)
    {
        DrawResult(*Sortie, Scale);
        Top = Canvas->ClipY * 0.76f;
    }
    else if (Player.GetMenu() == ESkyMenu::Controls)
    {
        DrawControls(Scale);
        Top = Canvas->ClipY * 0.5f + 420.f * Scale;
    }
    else
    {
        DrawCentered(TEXT("PAUSE"), 54.f, CenterX, Canvas->ClipY * 0.30f, Scale, HudGreen);
        // The licence of the music asks for the credit to be easy to find.
        const ASkyCombatGameMode* Mode = GetWorld()->GetAuthGameMode<ASkyCombatGameMode>();
        if (const FString Credit = Mode ? Mode->GetMusicCredit() : FString(); !Credit.IsEmpty())
        {
            DrawCentered(TEXT("BGM：") + Credit, 20.f, CenterX, Canvas->ClipY - 60.f * Scale, Scale, FLinearColor(0.75f, 0.8f, 0.8f, 0.7f));
        }
    }

    const TArray<FString> Items = Player.GetMenuItems();
    const FVector2D HalfSize = FVector2D(190.0, 25.0) * Scale;
    for (int32 Index = 0; Index < Items.Num(); ++Index)
    {
        const FVector2D Middle(CenterX, Top + Index * 60.f * Scale + HalfSize.Y);
        MenuBoxes.Add(FBox2D(Middle - HalfSize, Middle + HalfSize));
    }
    double MouseX = 0.0, MouseY = 0.0;
    if (Player.GetMousePosition(MouseX, MouseY) && !LastMouse.Equals(FVector2D(MouseX, MouseY), 1.0))
    {
        LastMouse = FVector2D(MouseX, MouseY);
        if (const int32 Under = GetMenuItemUnderMouse(); Under != INDEX_NONE)
        {
            Player.Select(Under);
        }
    }
    for (int32 Index = 0; Index < Items.Num(); ++Index)
    {
        const FBox2D& Box = MenuBoxes[Index];
        const bool bSelected = Index == Player.GetSelected();
        if (bSelected)
        {
            TArray<FCanvasUVTri> Bar;
            AddQuad(Bar, Box.Min, FVector2D(Box.Max.X, Box.Min.Y), Box.Max, FVector2D(Box.Min.X, Box.Max.Y));
            DrawShape(Bar, HudGreen.CopyWithNewOpacity(0.16f));
            TArray<FCanvasUVTri> Edge;
            const double Right = Box.Min.X + 4.0 * Scale;
            AddQuad(Edge, Box.Min, FVector2D(Right, Box.Min.Y), FVector2D(Right, Box.Max.Y), FVector2D(Box.Min.X, Box.Max.Y));
            DrawShape(Edge, HudGreen);
        }
        const FLinearColor Color = bSelected ? HudGreen : FLinearColor(0.75f, 0.8f, 0.8f, 0.8f);
        if (Player.IsVolumeItem(Index))
        {
            DrawVolumeItem(Items[Index], Box, Scale, Color);
        }
        else
        {
            DrawCentered(Items[Index], 26.f, CenterX, Box.Min.Y + 8.f * Scale, Scale, Color);
        }
    }
}

void ASkyFlightHUD::DrawControls(float Scale)
{
    struct FRow
    {
        const TCHAR* Action;
        const TCHAR* Gamepad;
        const TCHAR* Keyboard;
    };
    // To be kept in step with ASkyFlightPawn::EnsureInputCreated and docs/how-to-play.md.
    // Buttons are named by where they are, because their letters differ between gamepads.
    static const FRow Rows[] = {
        { TEXT("機首を上げる／下げる"), TEXT("左スティック 上／下"), TEXT("W／S") },
        { TEXT("左右に旋回"), TEXT("左スティック 左／右"), TEXT("A／D") },
        { TEXT("機首だけ左右に振る"), TEXT("L／R"), TEXT("－") },
        { TEXT("機体を傾ける"), TEXT("－"), TEXT("Q／E") },
        { TEXT("加速"), TEXT("ZR"), TEXT("左 Shift") },
        { TEXT("ブレーキ"), TEXT("ZL"), TEXT("X") },
        { TEXT("機銃"), TEXT("下のボタン"), TEXT("左クリック／スペース") },
        { TEXT("ミサイル"), TEXT("右のボタン"), TEXT("右クリック") },
        { TEXT("爆弾"), TEXT("右スティック押し込み"), TEXT("G") },
        { TEXT("敵を目で追う（押している間）"), TEXT("上のボタン"), TEXT("F") },
        { TEXT("狙う敵を切り替える"), TEXT("左のボタン"), TEXT("R") },
        { TEXT("見回す"), TEXT("－"), TEXT("マウス移動") },
        { TEXT("視点を正面に戻す"), TEXT("－"), TEXT("C／中クリック") },
        { TEXT("ポーズ"), TEXT("＋"), TEXT("P／Esc") },
    };
    const float CenterX = Canvas->ClipX * 0.5f;
    const float Columns[] = { CenterX - 560.f * Scale, CenterX - 110.f * Scale, CenterX + 270.f * Scale };
    float Top = Canvas->ClipY * 0.5f - 450.f * Scale;
    DrawCentered(TEXT("操作方法"), 46.f, CenterX, Top, Scale, HudGreen);

    Top += 96.f * Scale;
    DrawTextAt(TEXT("コントローラー"), TEXT("Bold"), 24.f, Columns[1], Top, false, Scale, HudGreen);
    DrawTextAt(TEXT("キーボード＆マウス"), TEXT("Bold"), 24.f, Columns[2], Top, false, Scale, HudGreen);
    Top += 42.f * Scale;
    for (const FRow& Row : Rows)
    {
        TArray<FCanvasUVTri> Line;
        const float Right = CenterX + 560.f * Scale, Bottom = Top + FMath::Max(1.f, Scale);
        AddQuad(Line, FVector2D(Columns[0], Top), FVector2D(Right, Top), FVector2D(Right, Bottom), FVector2D(Columns[0], Bottom));
        DrawShape(Line, HudGreen.CopyWithNewOpacity(0.2f));
        const float TextTop = Top + 9.f * Scale;
        DrawTextAt(Row.Action, TEXT("Regular"), 24.f, Columns[0], TextTop, false, Scale, FLinearColor(0.8f, 0.85f, 0.85f));
        DrawTextAt(Row.Gamepad, TEXT("Regular"), 24.f, Columns[1], TextTop, false, Scale, FLinearColor::White);
        DrawTextAt(Row.Keyboard, TEXT("Regular"), 24.f, Columns[2], TextTop, false, Scale, FLinearColor::White);
        Top += 48.f * Scale;
    }
}

void ASkyFlightHUD::DrawVolumeItem(const FString& Name, const FBox2D& Box, float Scale, const FLinearColor& Color)
{
    const ASkyCombatGameMode* Mode = GetWorld()->GetAuthGameMode<ASkyCombatGameMode>();
    const int32 Volume = Mode ? Mode->GetMusicVolume() : 0;
    const float TextTop = Box.Min.Y + 8.f * Scale;
    DrawTextAt(Name, TEXT("Regular"), 26.f, Box.Min.X + 28.f * Scale, TextTop, false, Scale, Color);

    const FVector2D Middle(Box.Max.X - 92.0 * Scale, Box.GetCenter().Y);
    DrawCentered(FString::Printf(TEXT("%d%%"), Volume), 26.f, Middle.X, TextTop, Scale, Color);
    for (const int32 Direction : { -1, 1 })
    {
        const FVector2D Arrow = Middle + FVector2D(Direction * 62.0 * Scale, 0.0);
        // Larger than the arrow, so that it is easy to hit.
        const FVector2D HalfSize(26.0 * Scale, Box.GetExtent().Y);
        ArrowBoxes.Add(FBox2D(Arrow - HalfSize, Arrow + HalfSize));

        const bool bAtEnd = Direction < 0 ? Volume <= 0 : Volume >= 200;
        const FVector2D Tip = Arrow + FVector2D(Direction * 8.0 * Scale, 0.0);
        const FVector2D Back = Arrow - FVector2D(Direction * 6.0 * Scale, 0.0);
        const FVector2D Half(0.0, 9.0 * Scale);
        TArray<FCanvasUVTri> Triangle;
        AddQuad(Triangle, Back - Half, Tip, Back + Half, Back);
        DrawShape(Triangle, bAtEnd ? Color.CopyWithNewOpacity(0.2f) : Color);
    }
}

void ASkyFlightHUD::DrawResult(const ASkySortie& Sortie, float Scale)
{
    const FSkySortieResult& Result = Sortie.GetResult();
    const float CenterX = Canvas->ClipX * 0.5f;
    const float Height = Canvas->ClipY;
    const FLinearColor Color = Result.bWon ? HudGreen : HudRed;
    DrawCentered(Result.bWon ? TEXT("MISSION COMPLETE") : Result.bCrashed ? TEXT("CRASHED") : TEXT("SHOT DOWN"), 54.f, CenterX, Height * 0.12f, Scale, Color);
    DrawCentered(Result.GetRank(*GetDefault<USkySortieSettings>()), 150.f, CenterX, Height * 0.19f, Scale, Color);

    const int32 Seconds = FMath::FloorToInt32(Result.Seconds);
    const TPair<FString, FString> Rows[] = {
        { TEXT("時間"), FString::Printf(TEXT("%d:%02d"), Seconds / 60, Seconds % 60) },
        { TEXT("撃墜"), FString::Printf(TEXT("%d 機"), Result.Kills) },
        { TEXT("残ったモニター"), FString::Printf(TEXT("%d / %d"), Result.WorkingMonitors, FSkyCockpitDamage::AllMonitors) },
        { TEXT("故障"), FString::FromInt(Result.Breaks) },
        { TEXT("機銃の残弾"), FString::FromInt(Result.Bullets) },
        { TEXT("ミサイルの残り"), FString::FromInt(Result.Missiles) },
    };
    float Top = Height * 0.39f;
    for (const TPair<FString, FString>& Row : Rows)
    {
        DrawTextAt(Row.Key, TEXT("Regular"), 26.f, CenterX - 230.f * Scale, Top, false, Scale, FLinearColor(0.8f, 0.85f, 0.85f));
        DrawTextAt(Row.Value, TEXT("Bold"), 28.f, CenterX + 230.f * Scale, Top - 1.f * Scale, true, Scale, FLinearColor::White);
        Top += 56.f * Scale;
    }
}

int32 ASkyFlightHUD::GetMenuItemUnderMouse() const
{
    double X = 0.0, Y = 0.0;
    return PlayerOwner && PlayerOwner->GetMousePosition(X, Y) ? MenuBoxes.IndexOfByPredicate([&](const FBox2D& Box) { return Box.IsInside(FVector2D(X, Y)); }) : INDEX_NONE;
}

int32 ASkyFlightHUD::GetVolumeArrowUnderMouse() const
{
    double X = 0.0, Y = 0.0;
    if (PlayerOwner && ArrowBoxes.Num() == 2 && PlayerOwner->GetMousePosition(X, Y))
    {
        return ArrowBoxes[0].IsInside(FVector2D(X, Y)) ? -1 : ArrowBoxes[1].IsInside(FVector2D(X, Y)) ? 1 : 0;
    }
    return 0;
}

void ASkyFlightHUD::DrawMusicCredit(float Scale)
{
    const double Time = GetWorld()->GetTimeSeconds() - CreditStart;
    const ASkyCombatGameMode* Mode = GetWorld()->GetAuthGameMode<ASkyCombatGameMode>();
    const FString Credit = Mode ? Mode->GetMusicCredit() : FString();
    if (Time < 0.0 || Time > CreditEnd + 3.0 || Credit.IsEmpty())
    {
        return;
    }
    const FString Text = TEXT("\u266A ") + Credit;
    const FSlateFontInfo Font(HudFont, CreditSize * Scale * 0.75f, TEXT("Regular"));
    const TSharedRef<FSlateFontMeasure> Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
    const float Spacing = 3.f * Scale;
    float Width = -Spacing;
    for (int32 Index = 0; Index < Text.Len(); ++Index)
    {
        Width += Measure->Measure(Text.Mid(Index, 1), Font).X + Spacing;
    }
    const float Right = Canvas->ClipX - 56.f * Scale;
    const float Left = Right - Width;
    const float Top = Canvas->ClipY - CreditFromBottom * Scale;
    const float LineY = Top + (CreditSize + 11.f) * Scale;

    // The fonts have no italics for Japanese, so everything is slanted while drawing, around the line below.
    FMatrix Slant = FMatrix::Identity;
    Slant.M[1][0] = -CreditSlant;
    Slant.M[3][0] = CreditSlant * LineY;
    Canvas->Canvas->PushRelativeTransform(Slant);

    // The line runs out from the left, and is drawn in towards the right at the end.
    const float LineIn = FMath::InterpEaseOut(0.f, 1.f, FMath::Clamp(float(Time) / 1.3f, 0.f, 1.f), 3.f);
    const float LineOut = FMath::InterpEaseInOut(0.f, 1.f, FMath::Clamp(float(Time - CreditEnd - 0.4) / 1.1f, 0.f, 1.f), 3.f);
    const float LineLeft = Left + Width * LineOut, LineRight = Left + Width * LineIn;
    if (LineRight - LineLeft > 0.5f)
    {
        const float Thickness = FMath::Max(1.f, 1.2f * Scale);
        TArray<FCanvasUVTri> Line;
        AddQuad(Line, FVector2D(LineLeft, LineY), FVector2D(LineRight, LineY), FVector2D(LineRight, LineY + Thickness), FVector2D(LineLeft, LineY + Thickness));
        DrawShape(Line, FLinearColor(1.f, 1.f, 1.f, 0.6f));
    }

    float X = Left;
    for (int32 Index = 0; Index < Text.Len(); ++Index)
    {
        const FString Letter = Text.Mid(Index, 1);
        // Each floats in from the right a little after the one before, and drifts off upwards.
        const float In = FMath::SmoothStep(0.0, 0.8, Time - 0.35 - 0.09 * Index);
        const float Out = FMath::SmoothStep(0.0, 0.7, Time - CreditEnd - 0.06 * Index);
        const float Opacity = In * (1.f - Out);
        if (Opacity > 0.f)
        {
            DrawTextAt(Letter, TEXT("Regular"), CreditSize, X + 16.f * Scale * (1.f - In), Top - 9.f * Scale * Out, false, Scale, FLinearColor(1.f, 1.f, 1.f, 0.92f * Opacity));
        }
        X += Measure->Measure(Letter, Font).X + Spacing;
    }
    Canvas->Canvas->PopTransform();
}

void ASkyFlightHUD::DrawCombat(const ASkyFlightPawn& Pawn, const FVector2D& Radar, float Scale)
{
    const USkyCombatantComponent* Self = Pawn.GetCombatant();
    const ASkyBattlefield* Battlefield = Pawn.GetBattlefield();
    if (!Self || !Battlefield)
    {
        return;
    }

    // A hit washes the picture red for a moment.
    if (Pawn.GetHitFlash() > 0.f || Self->IsDown())
    {
        const float Amount = Self->IsDown() ? 0.35f : 0.18f * Pawn.GetHitFlash();
        TArray<FCanvasUVTri> Screen;
        AddQuad(Screen, FVector2D(0.0, 0.0), FVector2D(Canvas->ClipX, 0.0), FVector2D(Canvas->ClipX, Canvas->ClipY), FVector2D(0.0, Canvas->ClipY));
        DrawShape(Screen, FLinearColor(0.6f, 0.02f, 0.01f, Amount));
    }

    DrawTarget(Pawn, Scale);
    DrawBombSight(Pawn, Scale);

    // Radar: enemies unless cloud hides them, the one aimed at larger, and missiles on their way here.
    const bool bRadar = Pawn.GetCockpitDamage().Shows(ESkyInstrument::Radar);
    LineColor = HudRed;
    for (const USkyCombatantComponent* Enemy : Battlefield->GetFoes(*Self))
    {
        if (bRadar && !Enemy->IsDown() && !Enemy->IsHidden() && (Enemy->bVital || Enemy == Self->GetTarget()))
        {
            DrawBlip(Pawn, Enemy->GetLocation(), Radar, Enemy == Self->GetTarget() ? 5.5f : 4.f, Scale);
        }
    }
    for (const FSkyMissile& Missile : Battlefield->GetMissiles())
    {
        if (bRadar && Missile.Target.Get() == Self)
        {
            DrawBlip(Pawn, Missile.Location, Radar, 2.5f, Scale);
        }
    }
    LineColor = HudGreen;

    // Ammunition, right of the radar.
    const float Left = Radar.X + (RadarRadius + 32.f) * Scale;
    DrawTextAt(TEXT("GUN"), TEXT("Regular"), 19.f, Left, Radar.Y - 26.f * Scale, false, Scale, HudGreen);
    DrawTextAt(FString::FromInt(Self->GetBullets()), TEXT("Bold"), 24.f, Left + 48.f * Scale, Radar.Y - 29.f * Scale, false, Scale, Self->GetBullets() > 0 ? HudGreen : HudOrange);
    DrawTextAt(TEXT("MSL"), TEXT("Regular"), 19.f, Left, Radar.Y + 4.f * Scale, false, Scale, HudGreen);
    DrawTextAt(FString::FromInt(Self->GetMissiles()), TEXT("Bold"), 24.f, Left + 48.f * Scale, Radar.Y + 1.f * Scale, false, Scale, Self->GetReadyMissiles() > 0 ? HudGreen : HudOrange);
    for (int32 Index = 0; Index < 2; ++Index)
    {
        TArray<FCanvasUVTri> Rail;
        const FVector2D Min(Left + (88.f + Index * 12.f) * Scale, Radar.Y + 6.f * Scale);
        const FVector2D Max = Min + FVector2D(7.0, 18.0) * Scale;
        AddQuad(Rail, Min, FVector2D(Max.X, Min.Y), Max, FVector2D(Min.X, Max.Y));
        DrawShape(Rail, Index < Self->GetReadyMissiles() ? HudGreen : FLinearColor(0.f, 0.f, 0.f, 0.35f));
    }
    DrawTextAt(TEXT("BMB"), TEXT("Regular"), 19.f, Left, Radar.Y + 34.f * Scale, false, Scale, HudGreen);
    DrawTextAt(FString::FromInt(Self->GetBombs()), TEXT("Bold"), 24.f, Left + 48.f * Scale, Radar.Y + 31.f * Scale, false, Scale, Self->IsBombReady() ? HudGreen : HudOrange);

    DrawMessages(Pawn, Scale);
}

void ASkyFlightHUD::DrawTarget(const ASkyFlightPawn& Pawn, float Scale)
{
    const USkyCombatantComponent* Self = Pawn.GetCombatant();
    const USkyCombatantComponent* Enemy = Self->GetTarget();
    const FSkyCockpitDamage& Damage = Pawn.GetCockpitDamage();
    if (!Damage.Shows(ESkyInstrument::Sight))
    {
        return;
    }

    FVector ViewLocation;
    FRotator ViewRotation;
    PlayerOwner->GetPlayerViewPoint(ViewLocation, ViewRotation);
    const FVector2D ScreenCenter(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
    const double Focal = ScreenCenter.X / ASkyFlightPawn::GetTanHalfFov(PlayerOwner);
    // Camera space: X forward, Y right, Z up.
    auto ToView = [&](const FVector& Location) { return ViewRotation.UnrotateVector(Location - ViewLocation); };
    auto ToScreen = [&](const FVector& View) { return ScreenCenter + FVector2D(View.Y, -View.Z) / View.X * Focal; };

    const double Margin = 30.0 * Scale;
    auto IsOnScreen = [&](const FVector& View, const FVector2D& Point)
    {
        return View.X > 1.0 && Point.X > Margin && Point.Y > Margin && Point.X < Canvas->ClipX - Margin && Point.Y < Canvas->ClipY - Margin;
    };
    auto DrawCorners = [&](const FVector2D& Point, double Half, double Arm, float Thickness, float Opacity)
    {
        for (const FVector2D& Way : { FVector2D(-1.0, -1.0), FVector2D(1.0, -1.0), FVector2D(1.0, 1.0), FVector2D(-1.0, 1.0) })
        {
            const FVector2D Corner = Point + Way * Half;
            DrawHudLine(Corner, Corner - FVector2D(Way.X * Arm, 0.0), Thickness, Opacity);
            DrawHudLine(Corner, Corner - FVector2D(0.0, Way.Y * Arm), Thickness, Opacity);
        }
    };

    // The others: a small thin frame, only where they can be seen.
    LineColor = HudRed;
    for (const USkyCombatantComponent* Other : Pawn.GetBattlefield()->GetFoes(*Self))
    {
        const FVector OtherView = ToView(Other->GetLocation());
        // From far away the frames of a boss's parts would cover it up.
        if (Other->IsPart() && OtherView.SizeSquared() > FMath::Square(220000.0))
        {
            continue;
        }
        if (Other == Enemy || Other->IsDown() || !Pawn.Sees(*Other) || OtherView.X <= 1.0 || Pawn.IsBehindDarkMonitor(Other->GetLocation()))
        {
            continue;
        }
        if (const FVector2D Place = ToScreen(OtherView); IsOnScreen(OtherView, Place))
        {
            const double Half = FMath::Max((Other->IsPart() ? 9.0 : 15.0) * Scale, FMath::Max(1500.0, Other->HitRadius) / OtherView.Size() * Focal);
            DrawCorners(Place, Half, FMath::Min(Half * 0.45, 14.0 * Scale), 1.5f * Scale, 0.7f);
        }
    }
    LineColor = HudGreen;
    if (!Enemy || !Self->SeesTarget())
    {
        return;
    }

    const FVector View = ToView(Enemy->GetLocation());
    const double Distance = View.Size();
    const FVector2D Point = View.X > 1.0 ? ToScreen(View) : FVector2D(-1.0, -1.0);
    const bool bOnScreen = IsOnScreen(View, Point);

    // Nothing marks an enemy on a dark monitor; that is what losing one means.
    if (bOnScreen ? Pawn.IsBehindDarkMonitor(Enemy->GetLocation()) : !Pawn.KnowsLocation(*Enemy))
    {
        return;
    }

    LineColor = HudRed;
    if (!bOnScreen)
    {
        // An arrow around the middle shows which way to turn.
        const FVector2D Way = FVector2D(View.Y, -View.Z).GetSafeNormal();
        const FVector2D Across(-Way.Y, Way.X);
        const FVector2D Tip = ScreenCenter + Way * 250.0 * Scale;
        for (const double Side : { -1.0, 1.0 })
        {
            DrawHudLine(Tip, Tip - Way * 22.0 * Scale + Across * Side * 15.0 * Scale, 3.f * Scale);
        }
        LineColor = HudGreen;
        return;
    }

    const bool bLocked = Self->GetLock() >= 1.f;
    const double Half = FMath::Max(24.0 * Scale, FMath::Max(1500.0, Enemy->HitRadius) / Distance * Focal);
    const float Thickness = (bLocked ? 3.f : 2.f) * Scale;
    DrawCorners(Point, Half, FMath::Min(Half * 0.55, 26.0 * Scale), Thickness, 1.f);
    const float TextLeft = Point.X + Half + 10.f * Scale;
    DrawTextAt(FString::Printf(TEXT("%.1f KM"), Distance / 100000.0), TEXT("Bold"), 21.f, TextLeft, Point.Y - 23.f * Scale, false, Scale, HudRed);
    if (Enemy->IsPart())
    {
        DrawTextAt(FString::Printf(TEXT("%s %d%%"), *Enemy->PartName, FMath::CeilToInt32(Enemy->GetHealthFraction() * 100.f)), TEXT("Regular"), 19.f, TextLeft, Point.Y - 48.f * Scale, false, Scale, HudRed);
    }

    // A diamond closes in while the lock builds, and is gone once it holds, so that the target stays clear to see.
    if (Self->GetLock() > 0.f)
    {
        DrawTextAt(bLocked ? TEXT("LOCK") : TEXT("LOCKING"), bLocked ? TEXT("Bold") : TEXT("Regular"), bLocked ? 21.f : 17.f, TextLeft, Point.Y, false, Scale, HudRed);
    }
    if (Self->GetLock() > 0.f && !bLocked)
    {
        const double Size = Half * 1.3 + (1.0 - Self->GetLock()) * 90.0 * Scale;
        const FVector2D Tips[] = { Point + FVector2D(0.0, -Size), Point + FVector2D(Size, 0.0), Point + FVector2D(0.0, Size), Point + FVector2D(-Size, 0.0) };
        for (int32 Index = 0; Index < 4; ++Index)
        {
            DrawHudLine(Tips[Index], Tips[(Index + 1) % 4], Thickness, 0.25f + 0.5f * Self->GetLock());
        }
    }

    // Where to point the nose for the gun.
    LineColor = HudGreen;
    if (Distance < 140000.0)
    {
        const FVector Lead = ToView(Self->GetLeadPoint());
        if (Lead.X > 1.0)
        {
            const FVector2D Spot = ToScreen(Lead);
            DrawHudRing(Spot, 17.f * Scale, 2.f * Scale);
            DrawHudRing(Spot, 2.f * Scale, 3.f * Scale);
        }
    }
}

void ASkyFlightHUD::DrawBombSight(const ASkyFlightPawn& Pawn, float Scale)
{
    const USkyCombatantComponent* Self = Pawn.GetCombatant();
    if (!Self->IsBombReady() || !Pawn.GetCockpitDamage().Shows(ESkyInstrument::Sight))
    {
        return;
    }
    const USkyBombSettings& Settings = *GetDefault<USkyBombSettings>();
    float Time = 0.f;
    const FVector Place = Pawn.GetBattlefield()->PredictBomb(Self->GetBombMuzzle(), Self->GetNose(), Self->GetVelocity().Size(), Time);

    FVector ViewLocation;
    FRotator ViewRotation;
    PlayerOwner->GetPlayerViewPoint(ViewLocation, ViewRotation);
    const FVector View = ViewRotation.UnrotateVector(Place - ViewLocation);
    if (View.X < 1000.0 || Pawn.IsBehindDarkMonitor(Place))
    {
        return;
    }
    const double Radius = Settings.DamageDiameter * 50.0;
    bool bCaught = false;
    for (const USkyCombatantComponent* Enemy : Pawn.GetBattlefield()->GetFoes(*Self))
    {
        // Only what can be seen: the ring must not give away an enemy in the clouds.
        bCaught |= !Enemy->IsDown() && Pawn.Sees(*Enemy) && FVector::DistSquared(Enemy->GetLocation() + Enemy->GetVelocity() * Time, Place) < FMath::Square(Radius);
    }
    const double Focal = Canvas->ClipX * 0.5 / ASkyFlightPawn::GetTanHalfFov(PlayerOwner);
    const FVector2D Point = FVector2D(Canvas->ClipX, Canvas->ClipY) * 0.5 + FVector2D(View.Y, -View.Z) / View.X * Focal;
    LineColor = bCaught ? HudOrange : HudGreen * 0.45f;
    DrawHudRing(Point, Radius / View.X * Focal, (bCaught ? 3.f : 1.5f) * Scale);
    DrawHudRing(Point, 2.f * Scale, 3.f * Scale);
    LineColor = HudGreen;
}

void ASkyFlightHUD::DrawBlip(const APawn& Pawn, const FVector& Location, const FVector2D& Center, float Size, float Scale)
{
    const FVector2D Offset = FVector2D(Location - Pawn.GetActorLocation()).GetRotated(-Pawn.GetActorRotation().Yaw) / RadarRange;
    const FVector2D Local = Offset.Size() > 0.94 ? Offset.GetSafeNormal() * 0.94 : Offset;
    DrawHudRing(Center + FVector2D(Local.Y, -Local.X) * RadarRadius * Scale, Size * 0.5f * Scale, Size * Scale);
}

void ASkyFlightHUD::DrawMessages(const ASkyFlightPawn& Pawn, float Scale)
{
    const USkyCombatantComponent* Self = Pawn.GetCombatant();
    const double Now = GetWorld()->GetTimeSeconds();
    const float CenterX = Canvas->ClipX * 0.5f;
    const float Top = Canvas->ClipY * 0.27f;

    if (Self->IsDown())
    {
        DrawCentered(Pawn.HasCrashed() ? TEXT("CRASHED") : TEXT("SHOT DOWN"), 54.f, CenterX, Top, Scale, HudRed);
        return;
    }
    const FSkyCockpitDamage& Damage = Pawn.GetCockpitDamage();
    const FString Broken = Damage.GetMessage();
    if (!Broken.IsEmpty())
    {
        DrawCentered(Broken, 28.f, CenterX, Canvas->ClipY * 0.66f, Scale, HudOrange);
    }
    else if (Self->GetHealthFraction() * Self->MaxHealth < 1.5f && FMath::Frac(Now) < 0.6)
    {
        DrawCentered(TEXT("ONE MORE HIT"), 24.f, CenterX, Canvas->ClipY * 0.66f, Scale, HudRed);
    }
    const bool bWarnings = Damage.Shows(ESkyInstrument::Warning);
    const FSkyMissile* Threat = Pawn.GetBattlefield()->FindThreat(Self);
    if (!bWarnings)
    {
        // Only the smoke trail tells now.
    }
    else if (Threat)
    {
        if (FMath::Frac(Now * 4.0) < 0.65)
        {
            const double Distance = FVector::Dist(Threat->Location, Pawn.GetActorLocation()) / 100000.0;
            DrawCentered(FString::Printf(TEXT("MISSILE  %.1f km"), Distance), 40.f, CenterX, Top, Scale, HudRed);
        }
    }
    else if (const ASkyBoss* Boss = Pawn.GetBattlefield()->Boss.Get(); Boss && Boss->GetSalvoCharge() > 0.05f)
    {
        // Blinks faster the closer it comes.
        if (FMath::Frac(Now * (2.0 + 4.0 * FMath::Square(Boss->GetSalvoCharge()))) < 0.65 || Boss->GetSalvoCharge() > 0.9f)
        {
            DrawCentered(TEXT("SALVO WARNING"), 36.f, CenterX, Top, Scale, HudOrange);
        }
    }
    else if (Pawn.IsBeingLocked())
    {
        DrawCentered(TEXT("WARNING"), 32.f, CenterX, Top, Scale, HudOrange);
    }
    else if (const USkyFlightMovementComponent* Movement = Cast<USkyFlightMovementComponent>(Pawn.GetMovementComponent()); Movement && Movement->GetLift() < 0.6f)
    {
        DrawCentered(TEXT("STALL"), 32.f, CenterX, Top, Scale, HudOrange);
    }
    const ASkyBoss* Large = Pawn.GetBattlefield()->Boss.Get();
    if (const FString News = Large ? Large->GetNews() : FString(); !News.IsEmpty())
    {
        DrawCentered(News, 32.f, CenterX, Top + 56.f * Scale, Scale, HudGreen);
    }
    const ASkyCombatGameMode* Mode = GetWorld()->GetAuthGameMode<ASkyCombatGameMode>();
    if (Mode && Mode->GetSortie() && Mode->GetSortie()->GetSinceKill() < 3.5f)
    {
        DrawCentered(TEXT("DESTROYED"), 46.f, CenterX, Top + 52.f * Scale, Scale, HudGreen);
    }
}

void ASkyFlightHUD::DrawCentered(const FString& Text, float PixelHeight, float CenterX, float TopY, float Scale, const FLinearColor& Color)
{
    const FSlateFontInfo Font(HudFont, PixelHeight * Scale * 0.75f, TEXT("Bold"));
    const float Width = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font).X;
    DrawTextAt(Text, TEXT("Bold"), PixelHeight, CenterX - Width * 0.5f, TopY, false, Scale, Color);
}

void ASkyFlightHUD::DrawIceGauge(float Ice, float RightX, float CenterY, float Scale)
{
    if (Ice < 0.01f)
    {
        return;
    }
    constexpr int32 Segments = 8;
    constexpr float Width = 10.f, Height = 18.f, Pitch = 14.f;
    const float Left = RightX - Segments * Pitch * Scale;
    for (int32 Index = 0; Index < Segments; ++Index)
    {
        const FVector2D Min(Left + Index * Pitch * Scale, CenterY - Height * 0.5f * Scale);
        const FVector2D Max = Min + FVector2D(Width, Height) * Scale;
        TArray<FCanvasUVTri> Triangles;
        AddQuad(Triangles, Min, FVector2D(Max.X, Min.Y), Max, FVector2D(Min.X, Max.Y));
        const bool bFilled = Ice * Segments > Index;
        DrawShape(Triangles, bFilled ? HudOrange : FLinearColor(0.f, 0.f, 0.f, 0.35f));
    }
    DrawTextAt(TEXT("ICE"), TEXT("Regular"), 21.f, Left - 6.f * Scale, CenterY - 13.f * Scale, true, Scale, HudOrange);
}

void ASkyFlightHUD::UpdateRadar(const APawn& Pawn)
{
    const ASkyFlightPawn* FlightPawn = Cast<ASkyFlightPawn>(&Pawn);
    const ASkyCloudscape* Clouds = FlightPawn ? FlightPawn->GetCloudscape() : nullptr;
    const double Now = GetWorld()->GetTimeSeconds();
    if (!Clouds)
    {
        RadarClouds.Reset();
        return;
    }
    if (Now < NextRadarTime && !RadarClouds.IsEmpty())
    {
        return;
    }
    NextRadarTime = Now + RadarInterval;
    const FVector Location = Pawn.GetActorLocation();
    RadarOrigin = FVector2D(Location);
    RadarClouds.SetNumUninitialized(RadarSamples * RadarSamples);
    for (int32 Index = 0; Index < RadarClouds.Num(); ++Index)
    {
        const FVector2D Offset = (FVector2D(Index % RadarSamples, Index / RadarSamples) / (RadarSamples - 1) * 2.0 - FVector2D(1.0)) * RadarRange;
        RadarClouds[Index] = Clouds->GetCloudDensity(Location + FVector(Offset, 0.0));
    }
}

void ASkyFlightHUD::DrawRadar(const APawn& Pawn, const FVector2D& Center, float Scale)
{
    UpdateRadar(Pawn);
    const ASkyFlightPawn* FlightPawn = Cast<ASkyFlightPawn>(&Pawn);
    const bool bWorks = !FlightPawn || FlightPawn->GetCockpitDamage().Shows(ESkyInstrument::Radar);
    const double Radius = RadarRadius * Scale;
    auto AddDisc = [](TArray<FCanvasUVTri>& Triangles, const FVector2D& Middle, double Size, int32 Segments)
    {
        for (int32 Index = 0; Index < Segments; ++Index)
        {
            FCanvasUVTri& Triangle = Triangles.AddDefaulted_GetRef();
            Triangle.V0_Pos = Middle;
            Triangle.V1_Pos = Middle + FVector2D(Size, 0.0).GetRotated(360.0 * Index / Segments);
            Triangle.V2_Pos = Middle + FVector2D(Size, 0.0).GetRotated(360.0 * (Index + 1) / Segments);
        }
    };
    TArray<FCanvasUVTri> Back;
    AddDisc(Back, Center, Radius, 48);
    DrawShape(Back, RadarBack);
    if (!bWorks)
    {
        // Dead glass with a little static.
        TArray<FCanvasUVTri> Static;
        for (int32 Index = 0; Index < 14; ++Index)
        {
            const FVector2D Point = Center + FMath::RandPointInCircle(Radius * 0.9);
            const FVector2D Size(FMath::FRandRange(2.f, 12.f) * Scale, 1.5f * Scale);
            AddQuad(Static, Point, Point + FVector2D(Size.X, 0.0), Point + Size, Point + FVector2D(0.0, Size.Y));
        }
        DrawShape(Static, FLinearColor(0.35f, 0.4f, 0.42f, 0.3f));
        LineColor = HudGreen * 0.3f;
        DrawHudRing(Center, Radius, 2.f * Scale);
        LineColor = HudGreen;
        return;
    }

    // The samples stay put in the world; the display moves and turns over them.
    const FVector2D Drift = RadarOrigin - FVector2D(Pawn.GetActorLocation());
    const double Heading = Pawn.GetActorRotation().Yaw;
    const double CellSize = Radius * 2.0 / (RadarSamples - 1);
    TArray<FCanvasUVTri> Cells;
    for (int32 Index = 0; Index < RadarClouds.Num(); ++Index)
    {
        if (RadarClouds[Index] < 0.15f)
        {
            continue;
        }
        const FVector2D Offset = (FVector2D(Index % RadarSamples, Index / RadarSamples) / (RadarSamples - 1) * 2.0 - FVector2D(1.0)) * RadarRange + Drift;
        const FVector2D Local = Offset.GetRotated(-Heading) / RadarRange * Radius; // X ahead, Y right.
        if (Local.Size() < Radius - CellSize * 0.5)
        {
            const FVector2D X = FVector2D(CellSize * 0.5, 0.0).GetRotated(-Heading);
            const FVector2D Y(-X.Y, X.X);
            const FVector2D Point = Center + FVector2D(Local.Y, -Local.X);
            AddQuad(Cells, Point - X - Y, Point + X - Y, Point + X + Y, Point - X + Y);
        }
    }
    if (!Cells.IsEmpty())
    {
        DrawShape(Cells, RadarCloud);
    }

    DrawHudRing(Center, Radius, 2.f * Scale);
    DrawHudRing(Center, Radius * 0.55, 1.5f * Scale);
    const FVector2D Nose = Center - FVector2D(0.0, 9.0 * Scale);
    const FVector2D Left = Center + FVector2D(-6.0, 7.0) * Scale;
    const FVector2D Right = Center + FVector2D(6.0, 7.0) * Scale;
    DrawHudLine(Nose, Left, 2.f * Scale);
    DrawHudLine(Left, Right, 2.f * Scale);
    DrawHudLine(Right, Nose, 2.f * Scale);
}

void ASkyFlightHUD::DrawAttitude(const APawn& Pawn, float Scale)
{
    FVector ViewLocation;
    FRotator ViewRotation;
    PlayerOwner->GetPlayerViewPoint(ViewLocation, ViewRotation);

    // Camera space: X forward, Y right, Z up.
    const FVector Nose = ViewRotation.UnrotateVector(Pawn.GetActorForwardVector());
    const FVector Up = ViewRotation.UnrotateVector(FVector::UpVector);

    // The reticle marks the nose, so it leaves the screen when looking away.
    if (Nose.X < 0.1)
    {
        return;
    }

    const FVector2D ScreenCenter(Canvas->ClipX * 0.5f, Canvas->ClipY * 0.5f);
    const double Focal = ScreenCenter.X / ASkyFlightPawn::GetTanHalfFov(PlayerOwner);
    const FVector2D NosePoint(Nose.Y / Nose.X, Nose.Z / Nose.X); // Image plane at distance 1, Y up.
    const FVector2D Reticle = ScreenCenter + FVector2D(NosePoint.X, -NosePoint.Y) * Focal;

    const ASkyFlightPawn* FlightPawn = Cast<ASkyFlightPawn>(&Pawn);
    if (!FlightPawn || FlightPawn->GetCockpitDamage().Shows(ESkyInstrument::Sight))
    {
        DrawHudRing(Reticle, ReticleRadius * Scale, 2.f * Scale);
        for (const FVector2D& Direction : { FVector2D(-1.0, 0.0), FVector2D(1.0, 0.0), FVector2D(0.0, -1.0) })
        {
            DrawHudLine(Reticle + Direction * ReticleRadius * Scale, Reticle + Direction * (ReticleRadius + ReticleTick) * Scale, 2.f * Scale);
        }
    }
    if (FlightPawn && !FlightPawn->GetCockpitDamage().Shows(ESkyInstrument::Horizon))
    {
        return;
    }

    // Points on the horizon satisfy Up.X + P.X * Up.Y + P.Y * Up.Z = 0 on the image plane.
    const FVector2D Normal(Up.Y, Up.Z);
    const double NormalLength = Normal.Size();
    if (NormalLength < 0.01)
    {
        return; // Looking straight up or down: the horizon has no direction.
    }

    const FVector2D SkySide(Normal.X / NormalLength, -Normal.Y / NormalLength); // Screen space, Y down.
    const FVector2D Along(-SkySide.Y, SkySide.X);
    const double Distance = -(Up.X + (NosePoint | Normal)) / NormalLength * Focal;
    const double MaxDistance = HorizonMaxDistance * Scale;
    const FVector2D LineCenter = Reticle + SkySide * FMath::Clamp(Distance, -MaxDistance, MaxDistance);
    // Dimmed while held at the limit, because it is then not on the real horizon.
    const float Opacity = FMath::Abs(Distance) > MaxDistance ? 0.45f : 1.f;

    for (const double Side : { -1.0, 1.0 })
    {
        const FVector2D Inner = LineCenter + Along * Side * HorizonGap * Scale;
        const FVector2D Outer = Inner + Along * Side * HorizonLength * Scale;
        DrawHudLine(Inner, Outer, 2.5f * Scale, Opacity);
        // End ticks point at the ground, which tells upright from inverted.
        DrawHudLine(Outer, Outer - SkySide * HorizonEndTick * Scale, 2.5f * Scale, Opacity);
    }
}

void ASkyFlightHUD::DrawReadout(int32 Value, const TCHAR* Unit, float EdgeX, float CenterY, bool bAlignRight, float Scale)
{
    DrawTextAt(FString::FromInt(Value), TEXT("Bold"), 42.f, EdgeX, CenterY - 60.f * Scale, bAlignRight, Scale, HudGreen);
    DrawTextAt(Unit, TEXT("Regular"), 19.f, EdgeX, CenterY - 14.f * Scale, bAlignRight, Scale, HudGreen);
}

void ASkyFlightHUD::DrawTextAt(const FString& Text, const FName& Typeface, float PixelHeight, float EdgeX, float TopY, bool bAlignRight, float Scale, const FLinearColor& Color)
{
    // Slate font sizes are points at 96 DPI.
    const FSlateFontInfo Font(HudFont, PixelHeight * Scale * 0.75f, Typeface);
    const float Width = bAlignRight ? FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Text, Font).X : 0.f;

    FCanvasTextItem Item(FVector2D(EdgeX - Width, TopY), FText::FromString(Text), Font, Color);
    Item.Font = HudFont; // Without a UFont the canvas silently skips the text.
    Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.5f * Color.A), FVector2D(FMath::Max(1.f, 1.5f * Scale)));
    Canvas->DrawItem(Item);
}

void ASkyFlightHUD::DrawHudLine(const FVector2D& Start, const FVector2D& End, float Thickness, float Opacity)
{
    const FVector2D Direction = (End - Start).GetSafeNormal();
    const FVector2D Side(-Direction.Y, Direction.X);
    auto Draw = [&](const FLinearColor& Color, float Expand)
    {
        const FVector2D Along = Direction * Expand;
        const FVector2D Across = Side * (Thickness * 0.5f + Expand);
        TArray<FCanvasUVTri> Triangles;
        AddQuad(Triangles, Start - Along - Across, End + Along - Across, End + Along + Across, Start - Along + Across);
        DrawShape(Triangles, Color);
    };
    Draw(FLinearColor(0.f, 0.f, 0.f, OutlineOpacity * Opacity), OutlineWidth);
    Draw(LineColor.CopyWithNewOpacity(Opacity), 0.f);
}

void ASkyFlightHUD::DrawHudRing(const FVector2D& Center, float Radius, float Thickness)
{
    auto Draw = [&](const FLinearColor& Color, float Expand)
    {
        const double Inner = Radius - Thickness * 0.5 - Expand;
        const double Outer = Radius + Thickness * 0.5 + Expand;
        constexpr int32 Segments = 32;
        TArray<FCanvasUVTri> Triangles;
        for (int32 Index = 0; Index < Segments; ++Index)
        {
            const FVector2D From = FVector2D(1.0, 0.0).GetRotated(360.0 * Index / Segments);
            const FVector2D To = FVector2D(1.0, 0.0).GetRotated(360.0 * (Index + 1) / Segments);
            AddQuad(Triangles, Center + From * Inner, Center + From * Outer, Center + To * Outer, Center + To * Inner);
        }
        DrawShape(Triangles, Color);
    };
    Draw(FLinearColor(0.f, 0.f, 0.f, OutlineOpacity), OutlineWidth);
    Draw(LineColor, 0.f);
}

void ASkyFlightHUD::DrawShape(const TArray<FCanvasUVTri>& Triangles, const FLinearColor& Color)
{
    FCanvasTriangleItem Item(Triangles, GWhiteTexture);
    Item.SetColor(Color);
    Item.BlendMode = SE_BLEND_Translucent;
    Canvas->DrawItem(Item);
}
