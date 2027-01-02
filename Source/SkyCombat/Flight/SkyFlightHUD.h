// Flight display floating over the view: reticle, horizon line, speed and altitude.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "SkyFlightHUD.generated.h"

class ASkyFlightPawn;
class ASkyPlayerController;
class ASkySortie;
class UFont;
struct FCanvasUVTri;

UCLASS()
class SKYCOMBAT_API ASkyFlightHUD : public AHUD
{
    GENERATED_BODY()

public:
    ASkyFlightHUD();

    virtual void DrawHUD() override;

    /** The menu item the mouse points at, or INDEX_NONE. */
    int32 GetMenuItemUnderMouse() const;
    /** -1 or 1 when the mouse points at the arrow that turns the music down or up, otherwise 0. */
    int32 GetVolumeArrowUnderMouse() const;

private:
    /** Draws the reticle on the nose direction and the horizon line around it. */
    void DrawAttitude(const APawn& Pawn, float Scale);

    /** Bar of segments that fill up as ice builds; hidden while the aircraft is clean. */
    void DrawIceGauge(float Ice, float RightX, float CenterY, float Scale);

    /** Round display with the nose up: clouds at the aircraft's own height. */
    void DrawRadar(const APawn& Pawn, const FVector2D& Center, float Scale);
    void UpdateRadar(const APawn& Pawn);

    /** Enemy box, lock, gun aim, warnings, ammunition and damage. */
    void DrawCombat(const ASkyFlightPawn& Pawn, const FVector2D& Radar, float Scale);
    void DrawTarget(const ASkyFlightPawn& Pawn, float Scale);
    /** Ring as large as the blast, where a bomb fired now would go off. Bright when an enemy will be inside. */
    void DrawBombSight(const ASkyFlightPawn& Pawn, float Scale);
    void DrawMessages(const ASkyFlightPawn& Pawn, float Scale);

    /** Large message when a stage begins; objective and enemies left, small in the corner. */
    void DrawSortie(const ASkySortie& Sortie, float Scale);

    /** Darkens everything; then the pause menu, or the results with theirs. */
    void DrawMenu(ASkyPlayerController& Player, const ASkySortie* Sortie, float Scale);
    /** What every button does, for the gamepad and for keyboard and mouse. */
    void DrawControls(float Scale);
    void DrawResult(const ASkySortie& Sortie, float Scale);
    /** Name on the left; on the right the percentage between two arrows. */
    void DrawVolumeItem(const FString& Name, const FBox2D& Box, float Scale, const FLinearColor& Color);

    /** Title of the music, slanted, above the right stick. Its letters arrive and leave one by one as the music sets in. */
    void DrawMusicCredit(float Scale);

    /** A mark on the radar; things out of range stay on the rim. */
    void DrawBlip(const APawn& Pawn, const FVector& Location, const FVector2D& Center, float Size, float Scale);

    void DrawCentered(const FString& Text, float PixelHeight, float CenterX, float TopY, float Scale, const FLinearColor& Color);

    /** Draws a number with its unit below, extending left or right from EdgeX. */
    void DrawReadout(int32 Value, const TCHAR* Unit, float EdgeX, float CenterY, bool bAlignRight, float Scale);

    void DrawTextAt(const FString& Text, const FName& Typeface, float PixelHeight, float EdgeX, float TopY, bool bAlignRight, float Scale, const FLinearColor& Color);

    /** Line with a soft dark outline so it stays readable over bright clouds. */
    void DrawHudLine(const FVector2D& Start, const FVector2D& End, float Thickness, float Opacity = 1.f);

    /** Circle in the same style as DrawHudLine. */
    void DrawHudRing(const FVector2D& Center, float Radius, float Thickness);

    /** Canvas lines ignore opacity, so shapes are drawn as triangles. */
    void DrawShape(const TArray<FCanvasUVTri>& Triangles, const FLinearColor& Color);

    UPROPERTY(Transient)
    TObjectPtr<UFont> HudFont;

    /** Cloud thickness on a world-aligned grid around RadarOrigin, refreshed a few times a second. */
    TArray<float> RadarClouds;
    FVector2D RadarOrigin = FVector2D::ZeroVector;
    double NextRadarTime = 0.0;

    /** Colour of lines and rings; green unless something sets it for a while. */
    FLinearColor LineColor;

    /** Where the menu items were drawn last. */
    TArray<FBox2D> MenuBoxes;
    /** The same for the two arrows of the volume; empty when they are not shown. */
    TArray<FBox2D> ArrowBoxes;
    /** Moving the mouse selects, but one lying still does not get in the way of the other controls. */
    FVector2D LastMouse = FVector2D::ZeroVector;
};
