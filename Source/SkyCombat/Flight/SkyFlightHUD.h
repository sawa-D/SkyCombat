// Flight display floating over the view: reticle, horizon line, speed and altitude.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "SkyFlightHUD.generated.h"

class UFont;
struct FCanvasUVTri;

UCLASS()
class SKYCOMBAT_API ASkyFlightHUD : public AHUD
{
    GENERATED_BODY()

public:
    ASkyFlightHUD();

    virtual void DrawHUD() override;

private:
    /** Draws the reticle on the nose direction and the horizon line around it. */
    void DrawAttitude(const APawn& Pawn, float Scale);

    /** Draws a number with its unit below, extending left or right from EdgeX. */
    void DrawReadout(int32 Value, const TCHAR* Unit, float EdgeX, float CenterY, bool bAlignRight, float Scale);

    void DrawTextAt(const FString& Text, const FName& Typeface, float PixelHeight, float EdgeX, float TopY, bool bAlignRight, float Scale);

    /** Line with a soft dark outline so it stays readable over bright clouds. */
    void DrawHudLine(const FVector2D& Start, const FVector2D& End, float Thickness, float Opacity = 1.f);

    /** Circle in the same style as DrawHudLine. */
    void DrawHudRing(const FVector2D& Center, float Radius, float Thickness);

    /** Canvas lines ignore opacity, so shapes are drawn as triangles. */
    void DrawShape(const TArray<FCanvasUVTri>& Triangles, const FLinearColor& Color);

    UPROPERTY(Transient)
    TObjectPtr<UFont> HudFont;
};
