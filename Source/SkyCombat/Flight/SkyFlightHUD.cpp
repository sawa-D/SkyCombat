#include "SkyFlightHUD.h"

#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "RenderUtils.h"
#include "../Sky/SkyCloudscape.h"
#include "SkyFlightMovementComponent.h"
#include "SkyFlightPawn.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    // All sizes are pixels on a 1080-high screen.
    const FLinearColor HudGreen(FColor(51, 245, 140));
    const FLinearColor HudOrange(FColor(255, 160, 40));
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

    DrawAttitude(*Pawn, Scale);

    // cm/s to km/h, and cm to m above world Z = 0.
    DrawReadout(FMath::RoundToInt(Movement->ForwardSpeed * 0.036f), TEXT("KM/H"), CenterX - ReadoutOffsetX * Scale, CenterY, true, Scale);
    DrawReadout(FMath::RoundToInt(Pawn->GetActorLocation().Z * 0.01), TEXT("M"), CenterX + ReadoutOffsetX * Scale, CenterY, false, Scale);

    const FVector2D Radar(CenterX, Canvas->ClipY - RadarFromBottom * Scale);
    DrawRadar(*Pawn, Radar, Scale);
    if (const ASkyFlightPawn* FlightPawn = Cast<ASkyFlightPawn>(Pawn))
    {
        DrawIceGauge(FlightPawn->GetIce(), CenterX - (RadarRadius + 32.f) * Scale, Radar.Y, Scale);
    }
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
    const double HalfFov = FMath::DegreesToRadians(PlayerOwner->PlayerCameraManager->GetFOVAngle() * 0.5);
    const double Focal = ScreenCenter.X / FMath::Tan(HalfFov);
    const FVector2D NosePoint(Nose.Y / Nose.X, Nose.Z / Nose.X); // Image plane at distance 1, Y up.
    const FVector2D Reticle = ScreenCenter + FVector2D(NosePoint.X, -NosePoint.Y) * Focal;

    DrawHudRing(Reticle, ReticleRadius * Scale, 2.f * Scale);
    for (const FVector2D& Direction : { FVector2D(-1.0, 0.0), FVector2D(1.0, 0.0), FVector2D(0.0, -1.0) })
    {
        DrawHudLine(Reticle + Direction * ReticleRadius * Scale, Reticle + Direction * (ReticleRadius + ReticleTick) * Scale, 2.f * Scale);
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
    Item.EnableShadow(FLinearColor(0.f, 0.f, 0.f, 0.5f), FVector2D(FMath::Max(1.f, 1.5f * Scale)));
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
    Draw(HudGreen.CopyWithNewOpacity(Opacity), 0.f);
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
    Draw(HudGreen, 0.f);
}

void ASkyFlightHUD::DrawShape(const TArray<FCanvasUVTri>& Triangles, const FLinearColor& Color)
{
    FCanvasTriangleItem Item(Triangles, GWhiteTexture);
    Item.SetColor(Color);
    Item.BlendMode = SE_BLEND_Translucent;
    Canvas->DrawItem(Item);
}
